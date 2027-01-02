/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "CAN.h"
#include "CGC.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define CAN_BASE                  0xFFD00000UL
#define CAN_WAIT_LIMIT            100000UL
#define CAN_RX_INTERRUPT          23U
#define CAN_GCFG                  REG32( CAN_BASE + 0x84UL )
#define CAN_GCTR                  REG32( CAN_BASE + 0x88UL )
#define CAN_GSTS                  REG32( CAN_BASE + 0x8CUL )
#define CAN_GAFLECTR              REG32( CAN_BASE + 0x98UL )
#define CAN_GAFLCFG0              REG32( CAN_BASE + 0x9CUL )
#define CAN_GAFLCFG1              REG32( CAN_BASE + 0xA0UL )
#define CAN_RMNB                  REG32( CAN_BASE + 0xA4UL )
#define CAN_GAFL( c , o )         REG32( CAN_BASE + 0x1000UL + ( c ) * 16UL + ( o ) )
#define CAN_NCFG( c )             REG32( CAN_BASE + ( c ) * 16UL )
#define CAN_CCTR( c )             REG32( CAN_BASE + 4UL + ( c ) * 16UL )
#define CAN_CSTS( c )             REG32( CAN_BASE + 8UL + ( c ) * 16UL )
#define CAN_ERFL( c )             REG32( CAN_BASE + 12UL + ( c ) * 16UL )
#define CAN_DCFG( c )             REG32( CAN_BASE + 0x700UL + ( c ) * 32UL )
#define CAN_FDCFG( c )            REG32( CAN_BASE + 0x704UL + ( c ) * 32UL )
#define CAN_FDSTS( c )            REG32( CAN_BASE + 0x70CUL + ( c ) * 32UL )
#define CAN_RFCC( c )             REG32( CAN_BASE + 0xB8UL + ( c ) * 4UL )
#define CAN_RFSTS( c )            REG32( CAN_BASE + 0xD8UL + ( c ) * 4UL )
#define CAN_RFPCTR( c )           REG32( CAN_BASE + 0xF8UL + ( c ) * 4UL )
#define CAN_RX( c , o )           REG32( CAN_BASE + 0x6000UL + ( c ) * 128UL + ( o ) )
#define CAN_TMC( c )              REG8( CAN_BASE + 0x250UL + ( c ) * 32UL )
#define CAN_TMSTS( c )            REG8( CAN_BASE + 0x350UL + ( c ) * 32UL )
#define CAN_TMIEC( c )            REG32( CAN_BASE + 0x4D0UL + ( c ) * 4UL )
#define CAN_TX( c , o )           REG32( CAN_BASE + 0x8000UL + ( c ) * 4096UL + ( o ) )
#define CAN_CTR_ERROR_ENABLE      0x00080800UL
#define CAN_RFSTS_EMPTY           0x01UL
#define CAN_RFSTS_LOST            0x04UL
#define CAN_ID_EXTENDED           0x80000000UL
#define CAN_ID_REMOTE             0x40000000UL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static const uint16 canErrorInterrupts[ CAN_CHANNEL_COUNT ] =
{
    24U , 113U , 217U , 220U , 272U , 287U
};
static const uint8 canDataLengths[ 16 ] =
{
    0U , 1U , 2U , 3U , 4U , 5U , 6U , 7U ,
    8U , 12U , 16U , 20U , 24U , 32U , 48U , 64U
};
static CAN *canOwners[ CAN_CHANNEL_COUNT ];
static Mutex canModuleMutex = MUTEX_INITIALIZER;
static uint8 canModuleClaimed;
static uint8 canModuleReady;

/*-------------------------------------------------------------------------------------------------
    CAN_Unlock
-------------------------------------------------------------------------------------------------*/
static void CAN_Unlock( Mutex *mutex )
{
    if ( MutexUnlock( mutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    CAN_Signal
-------------------------------------------------------------------------------------------------*/
static void CAN_Signal( Kernel_Event *event )
{
    if ( Kernel_EventSignalFromISR( event ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    CAN_WaitMode
-------------------------------------------------------------------------------------------------*/
static uint32 CAN_WaitMode( uintptr address , uint32 mask , uint32 value )
{
    uint32 wait;

    for ( wait = 0UL ; wait < CAN_WAIT_LIMIT ; wait++ )
    {
        if ( ( REG32( address ) & mask ) == value )
        {
            return CAN_RESULT_OK;
        }
    }
    return CAN_RESULT_TIMEOUT;
}

/*-------------------------------------------------------------------------------------------------
    CAN_WaitChannel
-------------------------------------------------------------------------------------------------*/
static uint32 CAN_WaitChannel( uint8 channel , uint32 mode )
{
    return CAN_WaitMode( CAN_BASE + 8UL + channel * 16UL , 7UL , mode );
}

/*-------------------------------------------------------------------------------------------------
    CAN_Stop
-------------------------------------------------------------------------------------------------*/
static void CAN_Stop( CAN *this , uint32 result )
{
    uint8 channel = this->channel;

    CAN_TMIEC( channel ) = 0UL;
    CAN_RFCC( channel ) &= ~1UL;
    CAN_CCTR( channel ) = 1UL;
    this->initialized = 0U;
    this->fault = result;
    if ( this->transmitting != 0U )
    {
        this->transmitting = 0U;
        this->transmitResult = result;
        CAN_Signal( &this->transmitEvent );
    }
    CAN_Signal( &this->receiveEvent );
}

/*-------------------------------------------------------------------------------------------------
    CAN_CheckError
-------------------------------------------------------------------------------------------------*/
static uint8 CAN_CheckError( CAN *this )
{
    uint8 channel = this->channel;

    if ( ( ( CAN_CSTS( channel ) & 0x10UL ) != 0UL )
         || ( ( CAN_ERFL( channel ) & 8UL ) != 0UL ) )
    {
        CAN_Stop( this , CAN_RESULT_BUS_OFF );
        return 1U;
    }
    if ( ( CAN_FDSTS( channel ) & 0x80UL ) != 0UL )
    {
        CAN_Stop( this , CAN_RESULT_DATA_ERROR );
        return 1U;
    }
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    CAN_ErrorInterrupt
-------------------------------------------------------------------------------------------------*/
static void CAN_ErrorInterrupt( void *context )
{
    CAN *this = ( CAN * )context;

    Kernel_DI( );
    if ( this->initialized != 0U )
    {
        CAN_CheckError( this );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CAN_TransmitInterrupt
-------------------------------------------------------------------------------------------------*/
static void CAN_TransmitInterrupt( void *context )
{
    CAN *this = ( CAN * )context;
    uint8 status;

    Kernel_DI( );
    if ( ( this->initialized != 0U )
         && ( CAN_CheckError( this ) == 0U ) )
    {
        status = CAN_TMSTS( this->channel ) & 6U;
        if ( status != 0U )
        {
            CAN_TMSTS( this->channel ) = 0U;
            if ( this->transmitting != 0U )
            {
                this->transmitResult = ( status & 4U ) != 0U
                                     ? CAN_RESULT_OK : CAN_RESULT_DATA_ERROR;
                this->transmitting = 0U;
                CAN_Signal( &this->transmitEvent );
            }
        }
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    CAN_ReadFrame
-------------------------------------------------------------------------------------------------*/
static void CAN_ReadFrame( uint8 channel , CAN_Frame *frame )
{
    uint32 id = CAN_RX( channel , 0UL );
    uint32 pointer = CAN_RX( channel , 4UL );
    uint32 control = CAN_RX( channel , 8UL );
    uint32 word = 0UL;
    uint8 size;
    uint8 i;

    frame->id = id & 0x1FFFFFFFUL;
    frame->extended = ( uint8 )( id >> 31U );
    frame->rtr = ( uint8 )( ( id >> 30U ) & 1UL );
    frame->dlc = ( uint8 )( pointer >> 28U );
    frame->timestamp = ( uint16 )pointer;
    frame->fd = ( uint8 )( ( control >> 2U ) & 1UL );
    frame->brs = ( uint8 )( ( control >> 1U ) & 1UL );
    frame->esi = ( uint8 )( control & 1UL );
    size = frame->fd != 0U ? canDataLengths[ frame->dlc ]
                          : ( frame->dlc > 8U ? 8U : frame->dlc );
    if ( frame->rtr != 0U )
    {
        size = 0U;
    }
    for ( i = 0U ; i < 64U ; i++ )
    {
        frame->data[ i ] = 0U;
        if ( i < size )
        {
            if ( ( i & 3U ) == 0U )
            {
                word = CAN_RX( channel , 12UL + i );
            }
            frame->data[ i ] = ( uint8 )( word >> ( ( i & 3U ) * 8U ) );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    CAN_ReceiveInterrupt
-------------------------------------------------------------------------------------------------*/
static void CAN_ReceiveInterrupt( void *context )
{
    CAN *this;
    uint8 channel;
    uint8 i;
    uint32 status;

    for ( channel = 0U ; channel < CAN_CHANNEL_COUNT ; channel++ )
    {
        for ( i = 0U ; i < CAN_RECEIVE_DEPTH ; i++ )
        {
            Kernel_DI( );
            this = canOwners[ channel ];
            if ( ( this == NULL )
                 || ( this->initialized == 0U ) )
            {
                Kernel_EI( );
                break;
            }
            status = CAN_RFSTS( channel );
            if ( i == 0U )
            {
                /* W0C: clear RFIF before draining, preserving RFMLT. */
                CAN_RFSTS( channel ) = CAN_RFSTS_LOST;
            }
            if ( ( status & CAN_RFSTS_LOST ) != 0UL )
            {
                this->overrun = 1U;
                CAN_RFSTS( channel ) = 8UL;
                CAN_Signal( &this->receiveEvent );
            }
            if ( ( status & CAN_RFSTS_EMPTY ) != 0UL )
            {
                Kernel_EI( );
                break;
            }
            if ( this->count == CAN_RECEIVE_DEPTH )
            {
                this->overrun = 1U;
            }
            else
            {
                CAN_ReadFrame( channel , &this->receiveQueue[ this->head ] );
                this->head = ( this->head + 1U ) % CAN_RECEIVE_DEPTH;
                this->count++;
            }
            CAN_RFPCTR( channel ) = 0xFFUL;
            CAN_Signal( &this->receiveEvent );
            Kernel_EI( );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    CAN_InitializeModule
-------------------------------------------------------------------------------------------------*/
static uint32 CAN_InitializeModule( void )
{
    uint8 channel;
    uint16 interrupt;
    uint32 result;

    if ( canModuleReady != 0U )
    {
        return CAN_RESULT_OK;
    }
    if ( canModuleClaimed == 0U )
    {
        Kernel_DI( );
        if ( ( ICU_IsRegistered( 22U ) != 0U )
             || ( ICU_IsRegistered( CAN_RX_INTERRUPT ) != 0U )
             || ( CAN_GCTR != 5UL ) )
        {
            Kernel_EI( );
            return CAN_RESULT_BUSY;
        }
        for ( channel = 0U ; channel < CAN_CHANNEL_COUNT ; channel++ )
        {
            interrupt = canErrorInterrupts[ channel ];
            if ( ( ICU_IsRegistered( interrupt ) != 0U )
                 || ( ICU_IsRegistered( interrupt + 1U ) != 0U )
                 || ( ICU_IsRegistered( interrupt + 2U ) != 0U )
                 || ( CAN_CCTR( channel ) != 5UL ) )
            {
                Kernel_EI( );
                return CAN_RESULT_BUSY;
            }
        }
        canModuleClaimed = 1U;
        ICU_Disable( CAN_RX_INTERRUPT );
        ICU_ClrRF( CAN_RX_INTERRUPT );
        ICU_SetCallback( CAN_RX_INTERRUPT , CAN_ReceiveInterrupt , NULL );
        Kernel_EI( );
    }
    result = CAN_WaitMode( CAN_BASE + 0x8CUL , 8UL , 0UL );
    if ( result != CAN_RESULT_OK )
    {
        return result;
    }
    CAN_GCTR = 1UL;
    result = CAN_WaitMode( CAN_BASE + 0x8CUL , 7UL , 1UL );
    if ( result != CAN_RESULT_OK )
    {
        return result;
    }
    for ( channel = 0U ; channel < CAN_CHANNEL_COUNT ; channel++ )
    {
        CAN_CCTR( channel ) = 1UL;
        result = CAN_WaitChannel( channel , 1UL );
        if ( result != CAN_RESULT_OK )
        {
            return result;
        }
    }
    CAN_GCFG = 0UL;
    CAN_RMNB = 0UL;
    CAN_GAFLECTR = 0x100UL;
    CAN_GAFLCFG0 = 0x01010101UL;
    CAN_GAFLCFG1 = 0x01010000UL;
    for ( channel = 0U ; channel < CAN_CHANNEL_COUNT ; channel++ )
    {
        CAN_GAFL( channel , 0UL ) = 0UL;
        CAN_GAFL( channel , 4UL ) = 0UL;
        CAN_GAFL( channel , 8UL ) = 0UL;
        CAN_GAFL( channel , 12UL ) = 1UL << channel;
        CAN_RFCC( channel ) = 0x1272UL;
    }
    CAN_GAFLECTR = 0UL;
    CAN_GCTR = 0UL;
    result = CAN_WaitMode( CAN_BASE + 0x8CUL , 7UL , 0UL );
    if ( result == CAN_RESULT_OK )
    {
        canModuleReady = 1U;
        ICU_ClrRF( CAN_RX_INTERRUPT );
        ICU_Enable( CAN_RX_INTERRUPT );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    CAN_ConfigurePin
-------------------------------------------------------------------------------------------------*/
static void CAN_ConfigurePin( PORT *port , uint8 functionNo , uint8 direction )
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
    CAN_LockLifecycle
-------------------------------------------------------------------------------------------------*/
static uint32 CAN_LockLifecycle( CAN *this )
{
    if ( MutexLock( &canModuleMutex ) != KERNEL_OK )
    {
        return CAN_RESULT_BUSY;
    }
    if ( MutexLock( &this->transmitMutex ) != KERNEL_OK )
    {
        CAN_Unlock( &canModuleMutex );
        return CAN_RESULT_BUSY;
    }
    if ( MutexLock( &this->receiveMutex ) != KERNEL_OK )
    {
        CAN_Unlock( &this->transmitMutex );
        CAN_Unlock( &canModuleMutex );
        return CAN_RESULT_BUSY;
    }
    return CAN_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    CAN_UnlockLifecycle
-------------------------------------------------------------------------------------------------*/
static void CAN_UnlockLifecycle( CAN *this )
{
    CAN_Unlock( &this->receiveMutex );
    CAN_Unlock( &this->transmitMutex );
    CAN_Unlock( &canModuleMutex );
}

/*-------------------------------------------------------------------------------------------------
    CAN_Constructor
-------------------------------------------------------------------------------------------------*/
void CAN_Constructor( CAN *this , uint8 channel , const CAN_Pins *pins )
{
    uint8 i;

    for ( i = 0U ; i < CAN_CHANNEL_COUNT ; i++ )
    {
        if ( canOwners[ i ] == this )
        {
            Kernel_Fail( );
            return;
        }
    }
    this->pins = *pins;
    Mutex_Constructor( &this->transmitMutex );
    Mutex_Constructor( &this->receiveMutex );
    Kernel_EventInit( &this->transmitEvent );
    Kernel_EventInit( &this->receiveEvent );
    this->fault = CAN_RESULT_NOT_READY;
    this->transmitResult = CAN_RESULT_NOT_READY;
    this->channel = channel;
    this->fdEnabled = 0U;
    this->initialized = 0U;
    this->transmitting = 0U;
    this->head = 0U;
    this->tail = 0U;
    this->count = 0U;
    this->overrun = 0U;
    PORT_Constructor( &this->tx , pins->tx.channel , pins->tx.pin , PORT_OUTPUT );
    PORT_Constructor( &this->rx , pins->rx.channel , pins->rx.pin , PORT_INPUT );
}

/*-------------------------------------------------------------------------------------------------
    CAN_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 CAN_Initialize( CAN *this , const CAN_Config *config )
{
    uint8 channel = this->channel;
    uint16 interrupt;
    uint32 result;
    uint32 control;
    uint32 clockSource = CKSC_ICANS_ACT & 3UL;

    if ( channel >= CAN_CHANNEL_COUNT )
    {
        return CAN_RESULT_UNSUPPORTED;
    }
    if ( ( ( clockSource != 2UL ) && ( clockSource != 3UL ) )
         || ( ( CKSC_IPERI2S_ACT & 3UL ) != 1UL )
         || ( ( CKSC_PPLLCLKS_ACT & 3UL ) != 3UL ) )
    {
        return CAN_RESULT_CLOCK_ERROR;
    }
    result = CAN_LockLifecycle( this );
    if ( result != CAN_RESULT_OK )
    {
        return result;
    }
    if ( ( canOwners[ channel ] != NULL )
         && ( canOwners[ channel ] != this ) )
    {
        CAN_UnlockLifecycle( this );
        return CAN_RESULT_BUSY;
    }
    result = CAN_InitializeModule( );
    if ( result != CAN_RESULT_OK )
    {
        CAN_UnlockLifecycle( this );
        return result;
    }
    interrupt = canErrorInterrupts[ channel ];
    Kernel_DI( );
    canOwners[ channel ] = this;
    ICU_Disable( interrupt );
    ICU_Disable( interrupt + 2U );
    CAN_Stop( this , CAN_RESULT_NOT_READY );
    Kernel_EI( );
    result = CAN_WaitChannel( channel , 1UL );
    if ( result == CAN_RESULT_OK )
    {
        CAN_ConfigurePin( &this->tx , this->pins.tx.functionNo , PORT_OUTPUT );
        CAN_ConfigurePin( &this->rx , this->pins.rx.functionNo , PORT_INPUT );
        this->fdEnabled = ( uint8 )( config->mode == CAN_FD );
        control = this->fdEnabled != 0U ? 0UL : 0x40000000UL;
        if ( ( this->fdEnabled != 0U )
             && ( config->tdcEnable != 0U ) )
        {
            control |= 0x200UL | ( ( uint32 )config->tdcOffset << 16U );
        }
        CAN_FDCFG( channel ) = control;
        CAN_NCFG( channel ) = ( ( uint32 )( config->nominal.tseg2 - 1U ) << 24U )
                           | ( ( uint32 )( config->nominal.tseg1 - 1U ) << 16U )
                           | ( ( uint32 )( config->nominal.sjw - 1U ) << 11U )
                           | ( config->prescaler - 1U );
        if ( this->fdEnabled != 0U )
        {
            CAN_DCFG( channel ) = ( ( uint32 )( config->data.sjw - 1U ) << 24U )
                               | ( ( uint32 )( config->data.tseg2 - 1U ) << 20U )
                               | ( ( uint32 )( config->data.tseg1 - 1U ) << 16U )
                               | ( config->prescaler - 1U );
        }
        CAN_ERFL( channel ) = 0UL;
        CAN_RFSTS( channel ) = 0UL;
        CAN_TMIEC( channel ) = 1UL;
        ICU_ClrRF( interrupt );
        ICU_ClrRF( interrupt + 2U );
        PORT_SetMode( &this->tx , PORT_MODE_PERIPHERAL );
        PORT_SetDirection( &this->tx , PORT_OUTPUT );
        PORT_SetMode( &this->rx , PORT_MODE_PERIPHERAL );
        PORT_SetDirection( &this->rx , PORT_INPUT );
        CAN_CCTR( channel ) = CAN_CTR_ERROR_ENABLE;
        result = CAN_WaitChannel( channel , 0UL );
    }
    Kernel_DI( );
    if ( result == CAN_RESULT_OK )
    {
        this->head = 0U;
        this->tail = 0U;
        this->count = 0U;
        this->overrun = 0U;
        this->fault = CAN_RESULT_OK;
        this->initialized = 1U;
        ICU_SetCallback( interrupt , CAN_ErrorInterrupt , this );
        ICU_SetCallback( interrupt + 2U , CAN_TransmitInterrupt , this );
        CAN_RFCC( channel ) |= 1UL;
        ICU_Enable( interrupt );
        ICU_Enable( interrupt + 2U );
    }
    else
    {
        CAN_Stop( this , result );
    }
    Kernel_EI( );
    CAN_UnlockLifecycle( this );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    CAN_Destructor
-------------------------------------------------------------------------------------------------*/
void CAN_Destructor( CAN *this )
{
    uint8 channel = this->channel;
    uint8 i;
    uint16 interrupt;
    uint32 result;

    if ( channel >= CAN_CHANNEL_COUNT )
    {
        return;
    }
    if ( CAN_LockLifecycle( this ) != CAN_RESULT_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( canOwners[ channel ] == this )
    {
        interrupt = canErrorInterrupts[ channel ];
        Kernel_DI( );
        ICU_Disable( interrupt );
        ICU_Disable( interrupt + 2U );
        CAN_Stop( this , CAN_RESULT_NOT_READY );
        ICU_ClrRF( interrupt );
        ICU_ClrRF( interrupt + 2U );
        ICU_SetCallback( interrupt , NULL , NULL );
        ICU_SetCallback( interrupt + 2U , NULL , NULL );
        canOwners[ channel ] = NULL;
        Kernel_EI( );
        result = CAN_WaitChannel( channel , 1UL );
        PORT_SetDirection( &this->tx , PORT_INPUT );
        PORT_SetMode( &this->tx , PORT_MODE_GPIO );
        PORT_SetDirection( &this->rx , PORT_INPUT );
        PORT_SetMode( &this->rx , PORT_MODE_GPIO );
        if ( result != CAN_RESULT_OK )
        {
            Kernel_Fail( );
        }
    }
    for ( i = 0U ; i < CAN_CHANNEL_COUNT ; i++ )
    {
        if ( canOwners[ i ] != NULL )
        {
            break;
        }
    }
    if ( ( i == CAN_CHANNEL_COUNT )
         && ( canModuleClaimed != 0U ) )
    {
        ICU_Disable( CAN_RX_INTERRUPT );
        CAN_GCTR = 1UL;
        result = CAN_WaitMode( CAN_BASE + 0x8CUL , 7UL , 1UL );
        if ( result == CAN_RESULT_OK )
        {
            for ( i = 0U ; i < CAN_CHANNEL_COUNT ; i++ )
            {
                CAN_CCTR( i ) = 5UL;
                result = CAN_WaitChannel( i , 5UL );
                if ( result != CAN_RESULT_OK )
                {
                    break;
                }
            }
        }
        if ( result == CAN_RESULT_OK )
        {
            CAN_GCTR = 5UL;
            result = CAN_WaitMode( CAN_BASE + 0x8CUL , 7UL , 5UL );
        }
        canModuleReady = 0U;
        if ( result == CAN_RESULT_OK )
        {
            ICU_ClrRF( CAN_RX_INTERRUPT );
            ICU_SetCallback( CAN_RX_INTERRUPT , NULL , NULL );
            canModuleClaimed = 0U;
        }
        else
        {
            Kernel_Fail( );
        }
    }
    CAN_UnlockLifecycle( this );
}

/*-------------------------------------------------------------------------------------------------
    CAN_WriteFrame
-------------------------------------------------------------------------------------------------*/
static void CAN_WriteFrame( CAN *this , const CAN_Frame *frame )
{
    uint8 channel = this->channel;
    uint8 i;
    uint8 j;
    uint8 size = frame->fd != 0U ? canDataLengths[ frame->dlc ]
                               : ( frame->dlc > 8U ? 8U : frame->dlc );
    uint32 word;
    uint32 id = frame->id;

    if ( frame->extended != 0U )
    {
        id |= CAN_ID_EXTENDED;
    }
    if ( frame->rtr != 0U )
    {
        id |= CAN_ID_REMOTE;
        size = 0U;
    }
    CAN_TX( channel , 0UL ) = id;
    CAN_TX( channel , 4UL ) = ( uint32 )frame->dlc << 28U;
    CAN_TX( channel , 8UL ) = ( ( uint32 )frame->fd << 2U )
                           | ( ( uint32 )frame->brs << 1U );
    for ( i = 0U ; i < size ; i += 4U )
    {
        word = 0UL;
        for ( j = 0U ; j < 4U ; j++ )
        {
            if ( i + j < size )
            {
                word |= ( uint32 )frame->data[ i + j ] << ( j * 8U );
            }
        }
        CAN_TX( channel , 12UL + i ) = word;
    }
    CAN_TMSTS( channel ) = 0U;
    CAN_TMC( channel ) = 1U;
}

/*-------------------------------------------------------------------------------------------------
    CAN_Send
-------------------------------------------------------------------------------------------------*/
uint32 CAN_Send( CAN *this , const CAN_Frame *frame , uint32 timeoutTicks )
{
    uint32 result;
    uint32 waitResult;

    if ( ( this->channel >= CAN_CHANNEL_COUNT )
         || ( Kernel_IsThreadContext( ) == 0U ) )
    {
        return CAN_RESULT_NOT_READY;
    }
    if ( MutexLock( &this->transmitMutex ) != KERNEL_OK )
    {
        return CAN_RESULT_BUSY;
    }
    Kernel_DI( );
    result = this->fault;
    if ( this->initialized != 0U )
    {
        if ( ( frame->fd != 0U )
             && ( this->fdEnabled == 0U ) )
        {
            result = CAN_RESULT_UNSUPPORTED;
        }
        else if ( Kernel_EventReset( &this->transmitEvent ) != KERNEL_OK )
        {
            CAN_Stop( this , CAN_RESULT_KERNEL_ERROR );
            result = CAN_RESULT_KERNEL_ERROR;
        }
        else if ( CAN_CheckError( this ) != 0U )
        {
            result = this->fault;
        }
        else
        {
            this->transmitting = 1U;
            this->transmitResult = CAN_RESULT_BUSY;
            CAN_WriteFrame( this , frame );
            Kernel_EI( );
            waitResult = Kernel_EventWait( &this->transmitEvent , timeoutTicks );
            Kernel_DI( );
            if ( this->transmitting != 0U )
            {
                CAN_Stop( this , waitResult == KERNEL_TIMEOUT
                                ? CAN_RESULT_TIMEOUT : CAN_RESULT_KERNEL_ERROR );
            }
            result = this->transmitResult;
        }
    }
    Kernel_EI( );
    CAN_Unlock( &this->transmitMutex );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    CAN_Receive
-------------------------------------------------------------------------------------------------*/
uint32 CAN_Receive( CAN *this , CAN_Frame *frame , uint32 timeoutTicks )
{
    uint32 start;
    uint32 elapsed;
    uint32 waitResult;
    uint32 result;

    if ( ( this->channel >= CAN_CHANNEL_COUNT )
         || ( Kernel_IsThreadContext( ) == 0U ) )
    {
        return CAN_RESULT_NOT_READY;
    }
    if ( MutexLock( &this->receiveMutex ) != KERNEL_OK )
    {
        return CAN_RESULT_BUSY;
    }
    start = Kernel_GetTicks( );
    for ( ; ; )
    {
        Kernel_DI( );
        result = this->fault;
        if ( this->initialized == 0U )
        {
            Kernel_EI( );
            break;
        }
        if ( CAN_CheckError( this ) != 0U )
        {
            result = this->fault;
            Kernel_EI( );
            break;
        }
        if ( this->overrun != 0U )
        {
            this->overrun = 0U;
            result = CAN_RESULT_OVERRUN;
            Kernel_EI( );
            break;
        }
        if ( this->count != 0U )
        {
            *frame = this->receiveQueue[ this->tail ];
            this->tail = ( this->tail + 1U ) % CAN_RECEIVE_DEPTH;
            this->count--;
            result = CAN_RESULT_OK;
            Kernel_EI( );
            break;
        }
        elapsed = Kernel_GetTicks( ) - start;
        if ( elapsed >= timeoutTicks )
        {
            result = CAN_RESULT_TIMEOUT;
            Kernel_EI( );
            break;
        }
        result = Kernel_EventReset( &this->receiveEvent );
        Kernel_EI( );
        if ( result != KERNEL_OK )
        {
            Kernel_DI( );
            CAN_Stop( this , CAN_RESULT_KERNEL_ERROR );
            Kernel_EI( );
            result = CAN_RESULT_KERNEL_ERROR;
            break;
        }
        waitResult = Kernel_EventWait( &this->receiveEvent , timeoutTicks - elapsed );
        if ( waitResult == KERNEL_TIMEOUT )
        {
            result = CAN_RESULT_TIMEOUT;
            break;
        }
        if ( waitResult != KERNEL_OK )
        {
            Kernel_DI( );
            CAN_Stop( this , CAN_RESULT_KERNEL_ERROR );
            Kernel_EI( );
            result = CAN_RESULT_KERNEL_ERROR;
            break;
        }
    }
    CAN_Unlock( &this->receiveMutex );
    return result;
}
