/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "CGC.h"
#include "CSIG.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define CSIG_INPUT_CLOCK_HZ     80000000UL
#define CSIG_MAX_CLOCK_HZ       10000000UL
#define CSIG_BASE               0xFFD88000UL
#define CSIG_CTL0               REG8( CSIG_BASE )
#define CSIG_STR0               REG32( CSIG_BASE + 0x0004UL )
#define CSIG_CTL1               REG32( CSIG_BASE + 0x0010UL )
#define CSIG_CTL2               REG16( CSIG_BASE + 0x0014UL )
#define CSIG_BCTL0              REG8( CSIG_BASE + 0x1000UL )
#define CSIG_TX0H               REG16( CSIG_BASE + 0x1008UL )
#define CSIG_RX0                REG16( CSIG_BASE + 0x100CUL )
#define CSIG_CFG0               REG32( CSIG_BASE + 0x1010UL )
#define CSIG_INTERRUPT_SELECT   REG16( 0xFFC01000UL )
#define CSIG_CTL0_ENABLE        0xE1U
#define CSIG_CTL1_CKR           0x00020000UL
#define CSIG_CTL1_SIT           0x00000004UL
#define CSIG_CFG_LSB            0x00040000UL
#define CSIG_CFG_DAP            0x00010000UL
#define CSIG_STR_OVERRUN        0x00000001UL
#define CSIG_STR_PARITY         0x00000002UL
#define CSIG_STR_ERRORS         0x0000000BUL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static const uint16 csigInterrupts[ 3 ] = { 27U , 28U , 57U };
static CSIG *csigOwner;

/*-------------------------------------------------------------------------------------------------
    CSIG_Unlock
-------------------------------------------------------------------------------------------------*/
static void CSIG_Unlock( CSIG *this )
{
    if ( MutexUnlock( &this->mutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIG_MaskInterrupts
-------------------------------------------------------------------------------------------------*/
static void CSIG_MaskInterrupts( void )
{
    uint8 i;

    for ( i = 0U ; i < 3U ; i++ )
    {
        ICU_Disable( csigInterrupts[ i ] );
        ICU_ClrRF( csigInterrupts[ i ] );
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIG_SetupPin
-------------------------------------------------------------------------------------------------*/
static void CSIG_SetupPin( PORT *port , uint8 input )
{
    PORT_SetDirection( port , PORT_INPUT );
    PORT_SetMode( port , PORT_MODE_GPIO );
    PORT_SetOpenDrain( port , 0U );
    PORT_SetBidirection( port , 0U );
    PORT_SetPullup( port , 0U );
    PORT_SetInputBuffer( port , input );
    PORT_SetPeripheralInput( port , 0U );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_ReleasePin
-------------------------------------------------------------------------------------------------*/
static void CSIG_ReleasePin( PORT *port )
{
    PORT_SetDirection( port , PORT_INPUT );
    PORT_SetMode( port , PORT_MODE_GPIO );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_CalculateClock
-------------------------------------------------------------------------------------------------*/
static uint32 CSIG_CalculateClock( uint32 clockHz , uint16 *prescaler , uint16 *divider )
{
    uint16 shift;
    uint32 source;
    uint32 divisor;

    if ( ( clockHz == 0UL )
         || ( clockHz > CSIG_MAX_CLOCK_HZ ) )
    {
        return CSIG_RESULT_INVALID;
    }
    for ( shift = 0U ; shift <= 6U ; shift++ )
    {
        source = CSIG_INPUT_CLOCK_HZ >> ( shift + 1U );
        divisor = source / clockHz;
        if ( ( source % clockHz ) != 0UL )
        {
            divisor++;
        }
        if ( divisor <= 4095UL )
        {
            *prescaler = shift;
            *divider = ( uint16 )divisor;
            return CSIG_RESULT_OK;
        }
    }
    return CSIG_RESULT_INVALID;
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Finish
-------------------------------------------------------------------------------------------------*/
static void CSIG_Finish( CSIG *this , uint32 result )
{
    CSIG_MaskInterrupts( );
    if ( result != CSIG_RESULT_OK )
    {
        CSIG_CTL0 = 0U;
        this->initialized = 0U;
    }
    PORT_Write( &this->cs , PORT_LEVEL_HIGH );
    this->transmit = NULL;
    this->receive = NULL;
    this->result = result;
    this->active = 0U;
    if ( Kernel_EventSignalFromISR( &this->event ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIG_WriteFrame
-------------------------------------------------------------------------------------------------*/
static void CSIG_WriteFrame( CSIG *this )
{
    uint16 data = this->dataMask;

    if ( this->transmit != NULL )
    {
        data = this->transmit[ this->index ] & this->dataMask;
    }
    this->received = 0U;
    this->transmitted = 0U;
    CSIG_TX0H = data;
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Advance
-------------------------------------------------------------------------------------------------*/
static void CSIG_Advance( CSIG *this )
{
    if ( ( this->received != 0U )
         && ( this->transmitted != 0U ) )
    {
        this->index++;
        if ( this->index == this->size )
        {
            CSIG_Finish( this , CSIG_RESULT_OK );
        }
        else
        {
            CSIG_WriteFrame( this );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Error
-------------------------------------------------------------------------------------------------*/
static uint8 CSIG_Error( CSIG *this )
{
    uint32 status = CSIG_STR0;
    uint32 result;

    if ( ( status & CSIG_STR_ERRORS ) == 0UL )
    {
        return 0U;
    }
    if ( ( status & CSIG_STR_OVERRUN ) != 0UL )
    {
        result = CSIG_RESULT_OVERRUN;
    }
    else if ( ( status & CSIG_STR_PARITY ) != 0UL )
    {
        result = CSIG_RESULT_PARITY_ERROR;
    }
    else
    {
        result = CSIG_RESULT_DATA_ERROR;
    }
    CSIG_Finish( this , result );
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    CSIG_TransmitInterrupt
-------------------------------------------------------------------------------------------------*/
static void CSIG_TransmitInterrupt( void *context )
{
    CSIG *this = ( CSIG * )context;

    Kernel_DI( );
    if ( ( this->active != 0U )
         && ( CSIG_Error( this ) == 0U ) )
    {
        this->transmitted = 1U;
        CSIG_Advance( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_ReceiveInterrupt
-------------------------------------------------------------------------------------------------*/
static void CSIG_ReceiveInterrupt( void *context )
{
    CSIG *this = ( CSIG * )context;
    uint16 data;

    Kernel_DI( );
    if ( ( this->active != 0U )
         && ( CSIG_Error( this ) == 0U ) )
    {
        data = CSIG_RX0 & this->dataMask;
        if ( this->receive != NULL )
        {
            this->receive[ this->index ] = data;
        }
        this->received = 1U;
        CSIG_Advance( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_ErrorInterrupt
-------------------------------------------------------------------------------------------------*/
static void CSIG_ErrorInterrupt( void *context )
{
    CSIG *this = ( CSIG * )context;

    Kernel_DI( );
    if ( this->active != 0U )
    {
        CSIG_Error( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Constructor
-------------------------------------------------------------------------------------------------*/
void CSIG_Constructor( CSIG *this , const CSIG_Pins *pins )
{
    if ( csigOwner == this )
    {
        Kernel_Fail( );
        return;
    }
    this->pins = *pins;
    Mutex_Constructor( &this->mutex );
    Kernel_EventInit( &this->event );
    this->transmit = NULL;
    this->receive = NULL;
    this->clockHz = 0UL;
    this->dataMask = 0U;
    this->size = 0U;
    this->index = 0U;
    this->result = CSIG_RESULT_INVALID;
    this->initialized = 0U;
    this->active = 0U;
    this->received = 0U;
    this->transmitted = 0U;
    PORT_Constructor( &this->sck , pins->sck.channel , pins->sck.pin , PORT_OUTPUT );
    PORT_Constructor( &this->so , pins->so.channel , pins->so.pin , PORT_OUTPUT );
    PORT_Constructor( &this->si , pins->si.channel , pins->si.pin , PORT_INPUT );
    PORT_Constructor( &this->cs , pins->csChannel , pins->csPin , PORT_OUTPUT );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 CSIG_Initialize( CSIG *this , const CSIG_Config *config )
{
    uint16 prescaler;
    uint16 divider;
    uint32 control = CSIG_CTL1_SIT;
    uint32 protocol;
    uint32 result;
    uint32 clockSource = CKSC_ICSIS_ACT & 7UL;

    if ( ( ( clockSource != 1UL ) && ( clockSource != 2UL ) )
         || ( ( CKSC_PPLLCLKS_ACT & 3UL ) != 3UL ) )
    {
        return CSIG_RESULT_CLOCK_ERROR;
    }
    if ( ( CSIG_INTERRUPT_SELECT & 0xCU ) != 0U )
    {
        return CSIG_RESULT_ROUTING_ERROR;
    }
    result = CSIG_CalculateClock( config->clockHz , &prescaler , &divider );
    if ( result != CSIG_RESULT_OK )
    {
        return result;
    }
    if ( MutexLock( &this->mutex ) != KERNEL_OK )
    {
        return CSIG_RESULT_BUSY;
    }
    Kernel_DI( );
    if ( ( csigOwner != this )
         && ( ( csigOwner != NULL )
              || ( ICU_IsRegistered( 27U ) != 0U )
              || ( ICU_IsRegistered( 28U ) != 0U )
              || ( ICU_IsRegistered( 57U ) != 0U )
              || ( CSIG_CTL0 != 0U ) ) )
    {
        Kernel_EI( );
        CSIG_Unlock( this );
        return CSIG_RESULT_BUSY;
    }
    csigOwner = this;
    CSIG_MaskInterrupts( );
    CSIG_CTL0 = 0U;
    this->initialized = 0U;
    Kernel_EI( );

    CSIG_SetupPin( &this->cs , 0U );
    PORT_Write( &this->cs , PORT_LEVEL_HIGH );
    PORT_SetDirection( &this->cs , PORT_OUTPUT );
    CSIG_SetupPin( &this->sck , 0U );
    CSIG_SetupPin( &this->so , 0U );
    CSIG_SetupPin( &this->si , 1U );
    PORT_SetFunction( &this->sck , this->pins.sck.functionNo );
    PORT_SetFunction( &this->so , this->pins.so.functionNo );
    PORT_SetFunction( &this->si , this->pins.si.functionNo );
    PORT_SetDrive( this->sck.channel , this->sck.pin , PORT_DRIVE_HIGH );
    PORT_SetDrive( this->so.channel , this->so.pin , PORT_DRIVE_HIGH );

    /* CKR selects idle polarity; DAP is the inverse of SPI CPHA. */
    if ( config->mode < CSIG_MODE2 )
    {
        control |= CSIG_CTL1_CKR;
    }
    protocol = ( uint32 )( config->dataBits & 0x0FU ) << 24U;
    if ( ( ( uint8 )config->mode & 1U ) == 0U )
    {
        protocol |= CSIG_CFG_DAP;
    }
    if ( config->bitOrder == CSIG_LSB_FIRST )
    {
        protocol |= CSIG_CFG_LSB;
    }
    CSIG_BCTL0 = 0U;
    CSIG_CTL1 = control;
    CSIG_CTL2 = ( uint16 )( ( prescaler << 13U ) | divider );
    CSIG_CFG0 = protocol;
    this->clockHz = CSIG_INPUT_CLOCK_HZ / ( ( 2UL << prescaler ) * divider );
    this->dataMask = ( uint16 )( ( 1UL << config->dataBits ) - 1UL );

    Kernel_DI( );
    ICU_SetCallback( 27U , CSIG_TransmitInterrupt , this );
    ICU_SetCallback( 28U , CSIG_ReceiveInterrupt , this );
    ICU_SetCallback( 57U , CSIG_ErrorInterrupt , this );
    CSIG_CTL0 = CSIG_CTL0_ENABLE;
    Kernel_EI( );
    /* CS is inactive while the peripheral's configured idle levels reach the pins. */
    PORT_SetMode( &this->so , PORT_MODE_PERIPHERAL );
    PORT_SetDirection( &this->so , PORT_OUTPUT );
    PORT_SetMode( &this->si , PORT_MODE_PERIPHERAL );
    PORT_SetDirection( &this->si , PORT_INPUT );
    PORT_SetMode( &this->sck , PORT_MODE_PERIPHERAL );
    PORT_SetDirection( &this->sck , PORT_OUTPUT );
    this->initialized = 1U;
    CSIG_Unlock( this );
    return CSIG_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Destructor
-------------------------------------------------------------------------------------------------*/
void CSIG_Destructor( CSIG *this )
{
    uint8 i;

    if ( MutexLock( &this->mutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( csigOwner == this )
    {
        Kernel_DI( );
        CSIG_MaskInterrupts( );
        CSIG_CTL0 = 0U;
        PORT_Write( &this->cs , PORT_LEVEL_HIGH );
        this->initialized = 0U;
        for ( i = 0U ; i < 3U ; i++ )
        {
            ICU_SetCallback( csigInterrupts[ i ] , NULL , NULL );
        }
        Kernel_EI( );
        CSIG_ReleasePin( &this->sck );
        CSIG_ReleasePin( &this->so );
        CSIG_ReleasePin( &this->si );
        CSIG_ReleasePin( &this->cs );
        Kernel_DI( );
        csigOwner = NULL;
        Kernel_EI( );
    }
    CSIG_Unlock( this );
}

/*-------------------------------------------------------------------------------------------------
    CSIG_Transfer
-------------------------------------------------------------------------------------------------*/
uint32 CSIG_Transfer( CSIG *this , const uint16 *transmit , uint16 *receive ,
                      uint16 size , uint32 timeoutTicks )
{
    uint8 i;
    uint32 result;
    uint32 waitResult;

    if ( Kernel_IsThreadContext( ) == 0U )
    {
        return CSIG_RESULT_INVALID;
    }
    if ( MutexLock( &this->mutex ) != KERNEL_OK )
    {
        return CSIG_RESULT_BUSY;
    }
    if ( ( csigOwner != this )
         || ( this->initialized == 0U ) )
    {
        CSIG_Unlock( this );
        return CSIG_RESULT_INVALID;
    }
    if ( size == 0U )
    {
        CSIG_Unlock( this );
        return CSIG_RESULT_OK;
    }
    if ( Kernel_EventReset( &this->event ) != KERNEL_OK )
    {
        CSIG_CTL0 = 0U;
        this->initialized = 0U;
        CSIG_Unlock( this );
        return CSIG_RESULT_KERNEL_ERROR;
    }
    Kernel_DI( );
    this->transmit = transmit;
    this->receive = receive;
    this->size = size;
    this->index = 0U;
    this->result = CSIG_RESULT_BUSY;
    this->active = 1U;
    for ( i = 0U ; i < 3U ; i++ )
    {
        ICU_ClrRF( csigInterrupts[ i ] );
        ICU_Enable( csigInterrupts[ i ] );
    }
    PORT_Write( &this->cs , PORT_LEVEL_LOW );
    CSIG_WriteFrame( this );
    Kernel_EI( );

    waitResult = Kernel_EventWait( &this->event , timeoutTicks );
    Kernel_DI( );
    if ( this->active != 0U )
    {
        CSIG_Finish( this , waitResult == KERNEL_TIMEOUT
                           ? CSIG_RESULT_TIMEOUT : CSIG_RESULT_KERNEL_ERROR );
    }
    result = this->result;
    Kernel_EI( );
    CSIG_Unlock( this );
    return result;
}
