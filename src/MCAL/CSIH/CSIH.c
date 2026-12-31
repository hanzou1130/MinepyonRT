/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "CGC.h"
#include "CSIH.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define CSIH_INPUT_CLOCK_HZ     80000000UL
#define CSIH_MAX_CLOCK_HZ       10000000UL
#define CSIH_CTL0( this )       REG8( ( this )->baseAddress + 0x0000UL )
#define CSIH_STR0( this )       REG32( ( this )->baseAddress + 0x0004UL )
#define CSIH_CTL1( this )       REG32( ( this )->baseAddress + 0x0010UL )
#define CSIH_CTL2( this )       REG16( ( this )->baseAddress + 0x0014UL )
#define CSIH_TX0W( this )       REG32( ( this )->baseAddress + 0x1008UL )
#define CSIH_RX0H( this )       REG16( ( this )->baseAddress + 0x1014UL )
#define CSIH_MCTL0( this )      REG16( ( this )->baseAddress + 0x1040UL )
#define CSIH_CFG( this )        REG32( ( this )->baseAddress + 0x1044UL \
                                      + ( uint32 )( this )->chipSelect * 4UL )
#define CSIH_BRS0( this )       REG16( ( this )->baseAddress + 0x1068UL )

#define CSIH_CTL0_ENABLE        0xE1U
#define CSIH_CTL1_CKR           0x00020000UL
#define CSIH_CTL1_CSRI          0x00000010UL
#define CSIH_CTL1_SIT           0x00000004UL
#define CSIH_CFG_LSB            0x00040000UL
#define CSIH_CFG_DAP            0x00010000UL
#define CSIH_STR_OVERRUN        0x00000001UL
#define CSIH_STR_PARITY         0x00000002UL
#define CSIH_STR_ERRORS         0x0000C00BUL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uintptr baseAddress;
    uint16 interruptChannel;
    uint8 chipSelectCount;
} CSIH_Unit;

static const CSIH_Unit csihUnits[ CSIH_UNIT_COUNT ] =
{
    { 0xFFD80000UL , 29U  , 8U },
    { 0xFFD82000UL , 116U , 6U },
    { 0xFFD84000UL , 132U , 4U },
    { 0xFFD86000UL , 158U , 4U }
};
static CSIH *csihOwners[ CSIH_UNIT_COUNT ];

/*-------------------------------------------------------------------------------------------------
    CSIH_Unlock
-------------------------------------------------------------------------------------------------*/
static void CSIH_Unlock( CSIH *this )
{
    if ( MutexUnlock( &this->mutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIH_MaskInterrupts
-------------------------------------------------------------------------------------------------*/
static void CSIH_MaskInterrupts( CSIH *this )
{
    uint16 channel = csihUnits[ this->unit ].interruptChannel;
    uint16 i;

    for ( i = 0U ; i < 3U ; i++ )
    {
        ICU_Disable( channel + i );
        ICU_ClrRF( channel + i );
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIH_SetupPin
-------------------------------------------------------------------------------------------------*/
static void CSIH_SetupPin( PORT *port , uint8 functionNo , uint8 direction )
{
    PORT_SetDirection( port , PORT_INPUT );
    PORT_SetMode( port , PORT_MODE_GPIO );
    PORT_SetFunction( port , functionNo );
    PORT_SetOpenDrain( port , 0U );
    PORT_SetBidirection( port , 0U );
    PORT_SetPullup( port , 0U );
    PORT_SetInputBuffer( port , direction == PORT_INPUT ? 1U : 0U );
    PORT_SetPeripheralInput( port , 0U );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_EnablePin
-------------------------------------------------------------------------------------------------*/
static void CSIH_EnablePin( PORT *port , uint8 direction )
{
    PORT_SetMode( port , PORT_MODE_PERIPHERAL );
    PORT_SetDirection( port , direction );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_ReleasePin
-------------------------------------------------------------------------------------------------*/
static void CSIH_ReleasePin( PORT *port )
{
    PORT_SetDirection( port , PORT_INPUT );
    PORT_SetMode( port , PORT_MODE_GPIO );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_CalculateClock
-------------------------------------------------------------------------------------------------*/
static uint32 CSIH_CalculateClock( uint32 clockHz , uint16 *prescaler , uint16 *divider )
{
    uint16 shift;
    uint32 source;
    uint32 divisor;

    if ( ( clockHz == 0UL )
         || ( clockHz > CSIH_MAX_CLOCK_HZ ) )
    {
        return CSIH_RESULT_INVALID;
    }
    for ( shift = 0U ; shift <= 6U ; shift++ )
    {
        source = CSIH_INPUT_CLOCK_HZ >> ( shift + 1U );
        divisor = source / clockHz;
        if ( ( source % clockHz ) != 0UL )
        {
            divisor++;
        }
        if ( divisor <= 4095UL )
        {
            *prescaler = shift;
            *divider = ( uint16 )divisor;
            return CSIH_RESULT_OK;
        }
    }
    return CSIH_RESULT_INVALID;
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Finish
-------------------------------------------------------------------------------------------------*/
static void CSIH_Finish( CSIH *this , uint32 result )
{
    CSIH_MaskInterrupts( this );
    if ( result != CSIH_RESULT_OK )
    {
        CSIH_CTL0( this ) = 0U;
        this->initialized = 0U;
    }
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
    CSIH_WriteFrame
-------------------------------------------------------------------------------------------------*/
static void CSIH_WriteFrame( CSIH *this )
{
    uint16 data = this->dataMask;
    uint32 selection = 0xFFUL ^ ( 1UL << this->chipSelect );

    if ( this->transmit != NULL )
    {
        data = this->transmit[ this->index ] & this->dataMask;
    }
    this->received = 0U;
    this->transmitted = 0U;
    CSIH_TX0W( this ) = ( selection << 16U ) | data;
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Advance
-------------------------------------------------------------------------------------------------*/
static void CSIH_Advance( CSIH *this )
{
    if ( ( this->received != 0U )
         && ( this->transmitted != 0U ) )
    {
        this->index++;
        if ( this->index == this->size )
        {
            CSIH_Finish( this , CSIH_RESULT_OK );
        }
        else
        {
            CSIH_WriteFrame( this );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Error
-------------------------------------------------------------------------------------------------*/
static uint8 CSIH_Error( CSIH *this )
{
    uint32 status = CSIH_STR0( this );
    uint32 result;

    if ( ( status & CSIH_STR_ERRORS ) == 0UL )
    {
        return 0U;
    }
    if ( ( status & CSIH_STR_OVERRUN ) != 0UL )
    {
        result = CSIH_RESULT_OVERRUN;
    }
    else if ( ( status & CSIH_STR_PARITY ) != 0UL )
    {
        result = CSIH_RESULT_PARITY_ERROR;
    }
    else
    {
        result = CSIH_RESULT_DATA_ERROR;
    }
    CSIH_Finish( this , result );
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    CSIH_TransmitInterrupt
-------------------------------------------------------------------------------------------------*/
static void CSIH_TransmitInterrupt( void *context )
{
    CSIH *this = ( CSIH * )context;

    Kernel_DI( );
    if ( ( this->active != 0U )
         && ( CSIH_Error( this ) == 0U ) )
    {
        this->transmitted = 1U;
        CSIH_Advance( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_ReceiveInterrupt
-------------------------------------------------------------------------------------------------*/
static void CSIH_ReceiveInterrupt( void *context )
{
    CSIH *this = ( CSIH * )context;
    uint16 data;

    Kernel_DI( );
    if ( ( this->active != 0U )
         && ( CSIH_Error( this ) == 0U ) )
    {
        data = CSIH_RX0H( this ) & this->dataMask;
        if ( this->receive != NULL )
        {
            this->receive[ this->index ] = data;
        }
        this->received = 1U;
        CSIH_Advance( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_ErrorInterrupt
-------------------------------------------------------------------------------------------------*/
static void CSIH_ErrorInterrupt( void *context )
{
    CSIH *this = ( CSIH * )context;

    Kernel_DI( );
    if ( this->active != 0U )
    {
        CSIH_Error( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Constructor
-------------------------------------------------------------------------------------------------*/
void CSIH_Constructor( CSIH *this , uint8 unit , const CSIH_Pins *pins , uint8 chipSelect )
{
    uint8 i;

    for ( i = 0U ; i < CSIH_UNIT_COUNT ; i++ )
    {
        if ( csihOwners[ i ] == this )
        {
            Kernel_Fail( );
            return;
        }
    }
    this->baseAddress = 0UL;
    this->pins = *pins;
    this->mutex.owner = NULL;
    Kernel_EventInit( &this->event );
    this->transmit = NULL;
    this->receive = NULL;
    this->clockHz = 0UL;
    this->dataMask = 0U;
    this->size = 0U;
    this->index = 0U;
    this->unit = unit;
    this->chipSelect = chipSelect;
    this->initialized = 0U;
    this->active = 0U;
    this->received = 0U;
    this->transmitted = 0U;
    this->result = CSIH_RESULT_INVALID;
    PORT_Constructor( &this->sck , pins->sck.channel , pins->sck.pin , PORT_OUTPUT );
    PORT_Constructor( &this->so , pins->so.channel , pins->so.pin , PORT_OUTPUT );
    PORT_Constructor( &this->si , pins->si.channel , pins->si.pin , PORT_INPUT );
    PORT_Constructor( &this->cs , pins->cs.channel , pins->cs.pin , PORT_OUTPUT );
    if ( ( unit < CSIH_UNIT_COUNT )
         && ( chipSelect < csihUnits[ unit ].chipSelectCount ) )
    {
        this->baseAddress = csihUnits[ unit ].baseAddress;
    }
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 CSIH_Initialize( CSIH *this , const CSIH_Config *config )
{
    uint16 prescaler;
    uint16 divider;
    uint16 channel;
    uint32 control = CSIH_CTL1_CSRI | CSIH_CTL1_SIT;
    uint32 protocol;
    uint32 result;
    uint32 clockSource;

    if ( this->baseAddress == 0UL )
    {
        return CSIH_RESULT_INVALID;
    }
    clockSource = CKSC_ICSIS_ACT & 7UL;
    if ( ( clockSource != 1UL )
         && ( clockSource != 2UL ) )
    {
        return CSIH_RESULT_CLOCK_ERROR;
    }
    result = CSIH_CalculateClock( config->clockHz , &prescaler , &divider );
    if ( result != CSIH_RESULT_OK )
    {
        return result;
    }
    if ( MutexLock( &this->mutex ) != KERNEL_OK )
    {
        return CSIH_RESULT_BUSY;
    }
    channel = csihUnits[ this->unit ].interruptChannel;
    Kernel_DI( );
    if ( ( csihOwners[ this->unit ] != this )
         && ( ( csihOwners[ this->unit ] != NULL )
              || ( ICU_IsRegistered( channel ) != 0U )
              || ( ICU_IsRegistered( channel + 1U ) != 0U )
              || ( ICU_IsRegistered( channel + 2U ) != 0U )
              || ( CSIH_CTL0( this ) != 0U ) ) )
    {
        Kernel_EI( );
        CSIH_Unlock( this );
        return CSIH_RESULT_BUSY;
    }
    csihOwners[ this->unit ] = this;
    CSIH_MaskInterrupts( this );
    CSIH_CTL0( this ) = 0U;
    this->initialized = 0U;
    Kernel_EI( );

    CSIH_SetupPin( &this->sck , this->pins.sck.functionNo , PORT_OUTPUT );
    CSIH_SetupPin( &this->so , this->pins.so.functionNo , PORT_OUTPUT );
    CSIH_SetupPin( &this->si , this->pins.si.functionNo , PORT_INPUT );
    CSIH_SetupPin( &this->cs , this->pins.cs.functionNo , PORT_OUTPUT );

    /* CKR selects idle polarity; with CKP=0, DAP is the inverse of SPI CPHA. */
    if ( config->mode < CSIH_MODE2 )
    {
        control |= CSIH_CTL1_CKR;
    }
    protocol = ( uint32 )( config->dataBits & 0x0FU ) << 24U;
    if ( ( ( uint8 )config->mode & 1U ) == 0U )
    {
        protocol |= CSIH_CFG_DAP;
    }
    if ( config->bitOrder == CSIH_LSB_FIRST )
    {
        protocol |= CSIH_CFG_LSB;
    }
    CSIH_MCTL0( this ) = 0U;
    CSIH_CTL1( this ) = control;
    CSIH_CTL2( this ) = ( uint16 )( prescaler << 13U );
    CSIH_CFG( this ) = protocol;
    CSIH_BRS0( this ) = divider;
    this->clockHz = CSIH_INPUT_CLOCK_HZ / ( ( 2UL << prescaler ) * divider );
    this->dataMask = ( uint16 )( ( 1UL << config->dataBits ) - 1UL );

    Kernel_DI( );
    ICU_SetCallback( channel , CSIH_TransmitInterrupt , this );
    ICU_SetCallback( channel + 1U , CSIH_ReceiveInterrupt , this );
    ICU_SetCallback( channel + 2U , CSIH_ErrorInterrupt , this );
    CSIH_CTL0( this ) = CSIH_CTL0_ENABLE;
    Kernel_EI( );
    /* Route outputs only after the peripheral drives its configured idle levels. */
    CSIH_EnablePin( &this->cs , PORT_OUTPUT );
    CSIH_EnablePin( &this->so , PORT_OUTPUT );
    CSIH_EnablePin( &this->si , PORT_INPUT );
    CSIH_EnablePin( &this->sck , PORT_OUTPUT );
    this->initialized = 1U;
    CSIH_Unlock( this );
    return CSIH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Destructor
-------------------------------------------------------------------------------------------------*/
void CSIH_Destructor( CSIH *this )
{
    uint16 channel;
    uint16 i;

    if ( this->baseAddress == 0UL )
    {
        return;
    }
    if ( MutexLock( &this->mutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( csihOwners[ this->unit ] == this )
    {
        channel = csihUnits[ this->unit ].interruptChannel;
        Kernel_DI( );
        CSIH_MaskInterrupts( this );
        CSIH_CTL0( this ) = 0U;
        this->initialized = 0U;
        for ( i = 0U ; i < 3U ; i++ )
        {
            ICU_SetCallback( channel + i , NULL , NULL );
        }
        Kernel_EI( );
        CSIH_ReleasePin( &this->sck );
        CSIH_ReleasePin( &this->so );
        CSIH_ReleasePin( &this->si );
        CSIH_ReleasePin( &this->cs );
        Kernel_DI( );
        csihOwners[ this->unit ] = NULL;
        Kernel_EI( );
    }
    CSIH_Unlock( this );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Transfer
-------------------------------------------------------------------------------------------------*/
uint32 CSIH_Transfer( CSIH *this , const uint16 *transmit , uint16 *receive ,
                      uint16 size , uint32 timeoutTicks )
{
    uint16 channel;
    uint16 i;
    uint32 waitResult;
    uint32 result;

    if ( ( this->baseAddress == 0UL )
         || ( Kernel_IsThreadContext( ) == 0U ) )
    {
        return CSIH_RESULT_INVALID;
    }
    if ( MutexLock( &this->mutex ) != KERNEL_OK )
    {
        return CSIH_RESULT_BUSY;
    }
    if ( ( csihOwners[ this->unit ] != this )
         || ( this->initialized == 0U ) )
    {
        CSIH_Unlock( this );
        return CSIH_RESULT_INVALID;
    }
    if ( size == 0U )
    {
        CSIH_Unlock( this );
        return CSIH_RESULT_OK;
    }
    if ( Kernel_EventReset( &this->event ) != KERNEL_OK )
    {
        CSIH_CTL0( this ) = 0U;
        this->initialized = 0U;
        CSIH_Unlock( this );
        return CSIH_RESULT_KERNEL_ERROR;
    }
    channel = csihUnits[ this->unit ].interruptChannel;
    Kernel_DI( );
    this->transmit = transmit;
    this->receive = receive;
    this->size = size;
    this->index = 0U;
    this->result = CSIH_RESULT_BUSY;
    this->active = 1U;
    for ( i = 0U ; i < 3U ; i++ )
    {
        ICU_ClrRF( channel + i );
        ICU_Enable( channel + i );
    }
    CSIH_WriteFrame( this );
    Kernel_EI( );

    waitResult = Kernel_EventWait( &this->event , timeoutTicks );
    Kernel_DI( );
    if ( this->active != 0U )
    {
        CSIH_MaskInterrupts( this );
        CSIH_CTL0( this ) = 0U;
        this->initialized = 0U;
        this->transmit = NULL;
        this->receive = NULL;
        this->result = waitResult == KERNEL_TIMEOUT
                     ? CSIH_RESULT_TIMEOUT : CSIH_RESULT_KERNEL_ERROR;
        this->active = 0U;
    }
    result = this->result;
    Kernel_EI( );
    CSIH_Unlock( this );
    return result;
}
