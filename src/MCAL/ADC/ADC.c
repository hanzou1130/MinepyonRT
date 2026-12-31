/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "ADC.h"
#include "CGC.h"
#include "ICU.h"
#include "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define ADC_BASE                0xFFF20000UL
#define ADC_VCR0                REG32( ADC_BASE + 0x000UL )
#define ADC_DIR0                REG32( ADC_BASE + 0x200UL )
#define ADC_ADCR                REG32( ADC_BASE + 0x304UL )
#define ADC_SGSTR               REG32( ADC_BASE + 0x308UL )
#define ADC_SMPCR               REG32( ADC_BASE + 0x380UL )
#define ADC_SGSTCR1             REG32( ADC_BASE + 0x440UL )
#define ADC_SGSTPCR1            REG32( ADC_BASE + 0x444UL )
#define ADC_SGCR1               REG32( ADC_BASE + 0x448UL )
#define ADC_SGCR2               REG32( ADC_BASE + 0x488UL )
#define ADC_SGCR3               REG32( ADC_BASE + 0x4C8UL )
#define ADC_PWDSGCR             REG32( ADC_BASE + 0x508UL )
#define ADC_SGVCSP1             REG32( ADC_BASE + 0x44CUL )
#define ADC_SGVCEP1             REG32( ADC_BASE + 0x450UL )
#define ADC_SGMCYCR1            REG32( ADC_BASE + 0x454UL )
#define ADC_SGSEFCR1            REG32( ADC_BASE + 0x458UL )

#define ADC_INTERRUPT_CHANNEL   18U
#define ADC_CHANNEL_COUNT       36U
#define ADC_10BIT_CHANNEL       16U
#define ADC_RESULT_MASK         0x0FFFUL
#define ADC_10BIT_RESULT_MASK   0x0FFCUL
#define ADC_WRITE_FLAG          0x02000000UL
#define ADC_ACTIVE_MASK         0x00007E00UL
#define ADC_SG1_ACTIVE          0x00000200UL
#define ADC_SG1_COMPLETE        0x00000002UL
#define ADC_SCAN_INTERRUPT      0x00000010UL
#define ADC_HARDWARE_TRIGGER    0x00000001UL
#define ADC_START_TRIGGER       0x00000001UL
#define ADC_STOP_TRIGGER        0x00000001UL
#define ADC_CLEAR_FLAG          0x00000001UL
#define ADC_SAMPLE_CYCLES       0x00000018UL
#define ADC_STOP_DUMMY_READS    7U
#define ADC_WAIT_TICKS          1U
#define ADC_STATE_READY         0U
#define ADC_STATE_STOPPING      1U
#define ADC_STATE_STOPPED       2U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static ADC *adcOwner;

/*-------------------------------------------------------------------------------------------------
    ADC_HardwareBusy
-------------------------------------------------------------------------------------------------*/
static uint8 ADC_HardwareBusy( void )
{
    return ( uint8 )( ( ( ADC_SGSTR & ADC_ACTIVE_MASK ) != 0UL )
                      || ( ( ADC_SGCR1 & ADC_HARDWARE_TRIGGER ) != 0UL )
                      || ( ( ADC_SGCR2 & ADC_HARDWARE_TRIGGER ) != 0UL )
                      || ( ( ADC_SGCR3 & ADC_HARDWARE_TRIGGER ) != 0UL )
                      || ( ( ADC_PWDSGCR & ADC_HARDWARE_TRIGGER ) != 0UL ) );
}

/*-------------------------------------------------------------------------------------------------
    ADC_ConfigureRegisters
-------------------------------------------------------------------------------------------------*/
static void ADC_ConfigureRegisters( ADC *this )
{
    ADC_ADCR = 0UL;
    ADC_SMPCR = ADC_SAMPLE_CYCLES;
    ADC_VCR0 = this->channel;
    ADC_SGCR1 = ADC_SCAN_INTERRUPT;
    ADC_SGVCSP1 = 0UL;
    ADC_SGVCEP1 = 0UL;
    ADC_SGMCYCR1 = 0UL;
    ADC_SGSEFCR1 = ADC_CLEAR_FLAG;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Interrupt
-------------------------------------------------------------------------------------------------*/
static void ADC_Interrupt( void *context )
{
    ADC *this = context;
    uint32 data = ADC_DIR0;
    uint32 mask = this->channel < ADC_10BIT_CHANNEL ? ADC_RESULT_MASK : ADC_10BIT_RESULT_MASK;

    if ( ( this->busy == 0U )
         || ( ( data & ADC_WRITE_FLAG ) == 0UL ) )
    {
        Kernel_Fail( );
        return;
    }
    this->busy = 0U;
    this->callback( ( uint16 )( data & mask ) , this->context );
}

/*-------------------------------------------------------------------------------------------------
    ADC_Constructor
-------------------------------------------------------------------------------------------------*/
void ADC_Constructor( ADC *this , uint8 channel )
{
    this->channel = channel;
    this->busy = 0U;
    this->state = ADC_STATE_READY;
    this->callback = NULL;
    this->context = NULL;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Initialize( ADC *this , ADC_Callback callback , void *context )
{
    if ( ( this->channel >= ADC_CHANNEL_COUNT )
         || ( callback == NULL ) )
    {
        return ADC_RESULT_INVALID;
    }
    Kernel_DI( );
    if ( ( adcOwner != NULL )
         || ( ICU_IsRegistered( ADC_INTERRUPT_CHANNEL ) != 0U )
         || ( ADC_HardwareBusy( ) != 0U ) )
    {
        Kernel_EI( );
        return ADC_RESULT_BUSY;
    }
    if ( CGC_ConfigureADCClock( ) == 0U )
    {
        Kernel_EI( );
        return ADC_RESULT_CLOCK_ERROR;
    }
    if ( ICU_Disable( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
    {
        Kernel_EI( );
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    if ( ICU_ClrRF( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
    {
        Kernel_EI( );
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    this->callback = callback;
    this->context = context;
    this->busy = 0U;
    ADC_ConfigureRegisters( this );
    if ( ICU_SetCallback( ADC_INTERRUPT_CHANNEL , ADC_Interrupt , this ) != ICU_RESULT_OK )
    {
        this->callback = NULL;
        this->context = NULL;
        Kernel_EI( );
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    this->state = ADC_STATE_READY;
    adcOwner = this;
    Kernel_EI( );
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Start
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Start( ADC *this )
{
    Kernel_DI( );
    if ( adcOwner != this )
    {
        Kernel_EI( );
        return ADC_RESULT_INVALID;
    }
    if ( ( this->state != ADC_STATE_READY )
         || ( this->busy != 0U )
         || ( ( ADC_SGSTR & ADC_ACTIVE_MASK ) != 0UL ) )
    {
        Kernel_EI( );
        return ADC_RESULT_BUSY;
    }
    ADC_SGSEFCR1 = ADC_CLEAR_FLAG;
    if ( ( ICU_ClrRF( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
         || ( ICU_Enable( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK ) )
    {
        Kernel_EI( );
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    this->busy = 1U;
    ADC_SGSTCR1 = ADC_START_TRIGGER;
    Kernel_EI( );
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Destructor
-------------------------------------------------------------------------------------------------*/
void ADC_Destructor( ADC *this )
{
    uint32 result;
    uint32 status;
    uint8 stopRequested = 0U;
    uint8 i;

    Kernel_DI( );
    if ( adcOwner != this )
    {
        Kernel_EI( );
        return;
    }
    if ( this->state == ADC_STATE_STOPPING )
    {
        Kernel_EI( );
        Kernel_Fail( );
        return;
    }
    if ( ICU_Disable( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
    {
        Kernel_EI( );
        Kernel_Fail( );
        return;
    }
    this->state = ADC_STATE_STOPPING;
    ADC_SGCR1 &= ~ADC_SCAN_INTERRUPT;
    for ( ; ; )
    {
        status = ADC_SGSTR;
        if ( ( status & ADC_SG1_ACTIVE ) != 0UL )
        {
            if ( stopRequested == 0U )
            {
                ADC_SGSTPCR1 = ADC_STOP_TRIGGER;
                stopRequested = 1U;
            }
        }
        else if ( ( stopRequested != 0U )
                  || ( this->busy == 0U )
                  || ( ( status & ADC_SG1_COMPLETE ) != 0UL ) )
        {
            break;
        }
        Kernel_EI( );
        result = Kernel_Wait( ADC_WAIT_TICKS );
        Kernel_DI( );
        if ( result != KERNEL_OK )
        {
            Kernel_EI( );
            Kernel_Fail( );
            return;
        }
    }
    if ( stopRequested != 0U )
    {
        /* Wait at least 14 bus clocks before reconfiguring the stopped scan group. */
        for ( i = 0U; i < ADC_STOP_DUMMY_READS; i++ )
        {
            (void)ADC_SGSTR;
        }
    }
    ADC_SGSEFCR1 = ADC_CLEAR_FLAG;
    if ( ( ICU_ClrRF( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
         || ( ICU_SetCallback( ADC_INTERRUPT_CHANNEL , NULL , NULL ) != ICU_RESULT_OK ) )
    {
        Kernel_EI( );
        Kernel_Fail( );
        return;
    }
    adcOwner = NULL;
    this->busy = 0U;
    this->state = ADC_STATE_STOPPED;
    this->callback = NULL;
    this->context = NULL;
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    ADC_Deepstop
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Deepstop( ADC *this )
{
    uint32 result;

    Kernel_DI( );
    if ( adcOwner != this )
    {
        Kernel_EI( );
        return ADC_RESULT_INVALID;
    }
    if ( this->state != ADC_STATE_READY )
    {
        Kernel_EI( );
        return ADC_RESULT_BUSY;
    }
    this->state = ADC_STATE_STOPPING;
    while ( ( this->busy != 0U )
            || ( ( ADC_SGSTR & ADC_ACTIVE_MASK ) != 0UL ) )
    {
        Kernel_EI( );
        result = Kernel_Wait( ADC_WAIT_TICKS );
        Kernel_DI( );
        if ( result != KERNEL_OK )
        {
            this->state = ADC_STATE_READY;
            Kernel_EI( );
            return ADC_RESULT_INVALID;
        }
    }
    if ( ( ICU_Disable( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
         || ( ICU_ClrRF( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK ) )
    {
        this->state = ADC_STATE_READY;
        Kernel_EI( );
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    this->state = ADC_STATE_STOPPED;
    Kernel_EI( );
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Wakeup
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Wakeup( ADC *this )
{
    Kernel_DI( );
    if ( ( adcOwner != this )
         || ( this->state != ADC_STATE_STOPPED ) )
    {
        Kernel_EI( );
        return ADC_RESULT_INVALID;
    }
    if ( ADC_HardwareBusy( ) != 0U )
    {
        Kernel_EI( );
        return ADC_RESULT_BUSY;
    }
    if ( CGC_ConfigureADCClock( ) == 0U )
    {
        Kernel_EI( );
        return ADC_RESULT_CLOCK_ERROR;
    }
    if ( ICU_ClrRF( ADC_INTERRUPT_CHANNEL ) != ICU_RESULT_OK )
    {
        Kernel_EI( );
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    ADC_ConfigureRegisters( this );
    this->state = ADC_STATE_READY;
    Kernel_EI( );
    return ADC_RESULT_OK;
}
