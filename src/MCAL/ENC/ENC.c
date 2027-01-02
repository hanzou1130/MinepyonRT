/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "ENC.h"
#include "ICU.h"
#include "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define ENC_BASE                    0xFFE80000UL
#define ENC_CCR0                    REG16( ENC_BASE + 0x00UL )
#define ENC_INTERRUPT_CHANNEL       87U
#define ENC_CNT                     REG16( ENC_BASE + 0x08UL )
#define ENC_TE                      REG8 ( ENC_BASE + 0x14UL )
#define ENC_TS                      REG8 ( ENC_BASE + 0x18UL )
#define ENC_TT                      REG8 ( ENC_BASE + 0x1CUL )
#define ENC_IOC0                    REG8 ( ENC_BASE + 0x20UL )
#define ENC_CTL                     REG16( ENC_BASE + 0x40UL )
#define ENC_IOC1                    REG8 ( ENC_BASE + 0x44UL )
#define ENC_FILTER_CTL              REG8 ( 0xFFC30060UL )
#define ENC_FILTER_ENABLE           REG8 ( 0xFFC30064UL )
#define ENC_FILTER_MASK             0x0CU
#define ENC_QUADRATURE_MODE         0x0003U
#define ENC_COUNTER_RUNNING         0x01U
#define ENC_TRIGGER                 0x01U
#define ENC_PORT_CHANNEL            10U
#define ENC_PORT_E0                 9U
#define ENC_PORT_E1                 10U
#define ENC_PORT_FUNCTION           ALT3

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static ENC * encOwner;

/*-------------------------------------------------------------------------------------------------
    ENC_IsOwner
-------------------------------------------------------------------------------------------------*/
static uint8 ENC_IsOwner( const ENC *this )
{
    return ( uint8 )( ( encOwner == this )
                      && ( this->initialized != 0U ) );
}

/*-------------------------------------------------------------------------------------------------
    ENC_ArmCompare
-------------------------------------------------------------------------------------------------*/
static void ENC_ArmCompare( void )
{
    uint16 count;

    /* INTENCA0I0 fires on the count that leaves CCR0 (either direction), so CCR0 must
       equal the current count. Retry if the counter moved before the write took effect. */
    do
    {
        count = ENC_CNT;
        ENC_CCR0 = count;
    } while ( ENC_CNT != count );
}

/*-------------------------------------------------------------------------------------------------
    ENC_Interrupt
-------------------------------------------------------------------------------------------------*/
static void ENC_Interrupt( void *context )
{
    ENC *this = ( ENC * )context;

    ENC_ArmCompare( );
    Kernel_EventSignalFromISR( &this->changed );
}

/*-------------------------------------------------------------------------------------------------
    ENC_ConfigurePin
-------------------------------------------------------------------------------------------------*/
static uint32 ENC_ConfigurePin( PORT *pin )
{
    if ( ( PORT_SetInputBuffer( pin, 1U ) != PORT_RESULT_OK )
         || ( PORT_SetBidirection( pin, 0U ) != PORT_RESULT_OK )
         || ( PORT_SetDirection( pin, PORT_INPUT ) != PORT_RESULT_OK )
         || ( PORT_SetMode( pin, PORT_MODE_GPIO ) != PORT_RESULT_OK )
         || ( PORT_SetFunction( pin, ENC_PORT_FUNCTION ) != PORT_RESULT_OK )
         || ( PORT_SetMode( pin, PORT_MODE_PERIPHERAL ) != PORT_RESULT_OK ) )
    {
        return ENC_RESULT_PORT_ERROR;
    }
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_RestorePins
-------------------------------------------------------------------------------------------------*/
static void ENC_RestorePins( ENC *this )
{
    if ( PORT_SetMode( &this->e0, PORT_MODE_GPIO ) != PORT_RESULT_OK )
    {
        Kernel_Fail( );
    }
    if ( PORT_SetMode( &this->e1, PORT_MODE_GPIO ) != PORT_RESULT_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    ENC_RestoreFilter
-------------------------------------------------------------------------------------------------*/
static void ENC_RestoreFilter( ENC *this )
{
    ENC_FILTER_ENABLE = ( uint8 )( ( ENC_FILTER_ENABLE & ( uint8 )~ENC_FILTER_MASK )
                                   | this->filterEnable );
    ENC_FILTER_CTL = this->filterControl;
}

/*-------------------------------------------------------------------------------------------------
    ENC_Constructor
-------------------------------------------------------------------------------------------------*/
void ENC_Constructor( ENC *this )
{
    if ( encOwner == this )
    {
        Kernel_Fail( );
        return;
    }
    this->initialized = 0U;
    this->filterControl = 0U;
    this->filterEnable = 0U;
    PORT_Constructor( &this->e0, ENC_PORT_CHANNEL, ENC_PORT_E0, PORT_INPUT );
    PORT_Constructor( &this->e1, ENC_PORT_CHANNEL, ENC_PORT_E1, PORT_INPUT );
}

/*-------------------------------------------------------------------------------------------------
    ENC_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 ENC_Initialize( ENC *this, uint16 initialCount )
{
    Kernel_DI( );
    if ( ( encOwner != NULL )
         || ( ( ENC_TE & ENC_COUNTER_RUNNING ) != 0U ) )
    {
        Kernel_EI( );
        return ENC_RESULT_BUSY;
    }
    encOwner = this;
    Kernel_EI( );

    this->filterControl = ENC_FILTER_CTL;
    this->filterEnable = ( uint8 )( ENC_FILTER_ENABLE & ENC_FILTER_MASK );
    ENC_FILTER_CTL = 0U;
    ENC_FILTER_ENABLE |= ENC_FILTER_MASK;

    if ( ( ENC_ConfigurePin( &this->e0 ) != ENC_RESULT_OK )
         || ( ENC_ConfigurePin( &this->e1 ) != ENC_RESULT_OK ) )
    {
        ENC_RestorePins( this );
        ENC_RestoreFilter( this );
        Kernel_DI( );
        encOwner = NULL;
        Kernel_EI( );
        return ENC_RESULT_PORT_ERROR;
    }

    ENC_IOC0 = 0U;
    ENC_CTL = ENC_QUADRATURE_MODE;
    ENC_IOC1 = 0U;
    ENC_CNT = initialCount;
    Kernel_EventInit( &this->changed );
    ICU_SetCallback( ENC_INTERRUPT_CHANNEL, ENC_Interrupt, this );
    ICU_ClrRF( ENC_INTERRUPT_CHANNEL );
    ICU_Enable( ENC_INTERRUPT_CHANNEL );
    this->initialized = 1U;
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_Destructor
-------------------------------------------------------------------------------------------------*/
void ENC_Destructor( ENC *this )
{
    if ( ENC_IsOwner( this ) == 0U )
    {
        Kernel_Fail( );
        return;
    }
    if ( ( ENC_TE & ENC_COUNTER_RUNNING ) != 0U )
    {
        ENC_TT = ENC_TRIGGER;
    }
    ICU_Disable( ENC_INTERRUPT_CHANNEL );
    ICU_SetCallback( ENC_INTERRUPT_CHANNEL, NULL, NULL );
    ICU_ClrRF( ENC_INTERRUPT_CHANNEL );
    ENC_RestorePins( this );
    ENC_RestoreFilter( this );
    this->initialized = 0U;
    Kernel_DI( );
    encOwner = NULL;
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    ENC_Start
-------------------------------------------------------------------------------------------------*/
uint32 ENC_Start( ENC *this )
{
    if ( ENC_IsOwner( this ) == 0U )
    {
        return ENC_RESULT_INVALID;
    }
    if ( ( ENC_TE & ENC_COUNTER_RUNNING ) != 0U )
    {
        return ENC_RESULT_BUSY;
    }
    ENC_ArmCompare( );
    ENC_TS = ENC_TRIGGER;
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_Stop
-------------------------------------------------------------------------------------------------*/
uint32 ENC_Stop( ENC *this )
{
    if ( ENC_IsOwner( this ) == 0U )
    {
        return ENC_RESULT_INVALID;
    }
    if ( ( ENC_TE & ENC_COUNTER_RUNNING ) != 0U )
    {
        ENC_TT = ENC_TRIGGER;
    }
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_SetCount
-------------------------------------------------------------------------------------------------*/
uint32 ENC_SetCount( ENC *this, uint16 count )
{
    if ( ENC_IsOwner( this ) == 0U )
    {
        return ENC_RESULT_INVALID;
    }
    if ( ( ENC_TE & ENC_COUNTER_RUNNING ) != 0U )
    {
        return ENC_RESULT_BUSY;
    }
    ENC_CNT = count;
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_GetCount
-------------------------------------------------------------------------------------------------*/
uint32 ENC_GetCount( ENC *this, uint16 *count )
{
    if ( ENC_IsOwner( this ) == 0U )
    {
        return ENC_RESULT_INVALID;
    }
    *count = ENC_CNT;
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_IsRunning
-------------------------------------------------------------------------------------------------*/
uint32 ENC_IsRunning( ENC *this, uint8 *running )
{
    if ( ENC_IsOwner( this ) == 0U )
    {
        return ENC_RESULT_INVALID;
    }
    *running = ( uint8 )( ( ENC_TE & ENC_COUNTER_RUNNING ) != 0U );
    return ENC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ENC_WaitChange
-------------------------------------------------------------------------------------------------*/
uint32 ENC_WaitChange( ENC *this )
{
    if ( ( ENC_IsOwner( this ) == 0U )
         || ( Kernel_EventWait( &this->changed, KERNEL_EVENT_WAIT_FOREVER ) != KERNEL_OK ) )
    {
        return ENC_RESULT_INVALID;
    }
    return ENC_RESULT_OK;
}
