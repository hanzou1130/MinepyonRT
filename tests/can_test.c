#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "type.h"
#include "CAN.h"
#include "CGC.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "PORT.h"

static union
{
    uint32 words[ 0x10000U / 4U ];
    uint8 bytes[ 0x10000U ];
} hardware;
static uint32 portHardware[ 0x4C40U / 4U ];
static uint32 fifo[ CAN_CHANNEL_COUNT ][ CAN_RECEIVE_DEPTH ][ 19 ];
static uint8 fifoCount[ CAN_CHANNEL_COUNT ];
static uint8 fifoTail[ CAN_CHANNEL_COUNT ];
static uint32 fifoFlags[ CAN_CHANNEL_COUNT ];
static uint32 fifoStatusView[ CAN_CHANNEL_COUNT ];
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
static void *contexts[ ICU_CHANNEL_MAX ];
static uint8 enabled[ ICU_CHANNEL_MAX ];
static Mutex *locks[ 8 ];
static uint8 lockCount;
static uint32 interruptDepth;
static uint32 failCount;
static uint32 ticks;
static uint32 canClock = 3UL;
static uint32 periClock = 1UL;
static uint32 pllClock = 3UL;
static uint8 ramBusy;
static uint8 blockedChannel = 0xFFU;
static uint8 blockedGlobal = 0xFFU;
static uint8 threadContext = 1U;
static uint8 resetFailure;
static uint32 lastGlobalControl = 5UL;
static uint32 globalTransitions;
static CAN *waitingDevice;
static CAN_Frame incoming;
static uint8 scenario;
static uint8 waitCalls;
static uint32 firstWait;
static const CAN_Config fdConfig =
{
    CAN_FD , 1U , { 63U , 16U , 16U } , { 15U , 4U , 4U } , 1U , 15U
};
static const CAN_Config classicConfig =
{
    CAN_CLASSIC , 5U , { 13U , 2U , 2U } , { 0U , 0U , 0U } , 0U , 0U
};
static const CAN_Pins testPins[ CAN_CHANNEL_COUNT ] =
{
    { { 0U , 0U , ALT2 } , { 0U , 1U , ALT2 } } ,
    { { 0U , 3U , ALT2 } , { 0U , 2U , ALT2 } } ,
    { { 0U , 4U , ALT1 } , { 0U , 5U , ALT1 } } ,
    { { 0U , 8U , ALT5 } , { 0U , 7U , ALT5 } } ,
    { { 0U , 10U , ALT5 } , { 0U , 9U , ALT5 } } ,
    { { 0U , 14U , ALT5 } , { 0U , 13U , ALT5 } }
};

enum
{
    WAIT_TX_OK,
    WAIT_TX_TIMEOUT,
    WAIT_BUS_OFF,
    WAIT_TDC_ERROR,
    WAIT_RX_DATA,
    WAIT_RX_SPURIOUS,
    WAIT_KERNEL_ERROR,
    WAIT_TX_SPURIOUS
};

/*-------------------------------------------------------------------------------------------------
    Synchronize
-------------------------------------------------------------------------------------------------*/
static void Synchronize( void )
{
    uint8 c;
    uint32 control = hardware.words[ 0x88U / 4U ];
    uint32 status;

    if ( control != lastGlobalControl )
    {
        globalTransitions++;
        lastGlobalControl = control;
    }
    if ( ( control & 7UL ) != blockedGlobal )
    {
        hardware.words[ 0x8CU / 4U ] = ( control & 7UL ) | ( ramBusy != 0U ? 8UL : 0UL );
    }
    for ( c = 0U ; c < CAN_CHANNEL_COUNT ; c++ )
    {
        control = hardware.words[ ( 4U + c * 16U ) / 4U ];
        if ( c != blockedChannel )
        {
            hardware.words[ ( 8U + c * 16U ) / 4U ] &= ~7UL;
            hardware.words[ ( 8U + c * 16U ) / 4U ] |= control & 7UL;
            if ( ( control & 1UL ) != 0UL )
            {
                hardware.bytes[ 0x250U + c * 32U ] = 0U;
                hardware.bytes[ 0x350U + c * 32U ] = 0U;
                hardware.words[ ( 8U + c * 16U ) / 4U ] &= ~0x10UL;
                hardware.words[ ( 12U + c * 16U ) / 4U ] = 0UL;
                hardware.words[ ( 0x70CU + c * 32U ) / 4U ] = 0UL;
            }
        }
        status = hardware.words[ ( 0xD8U + c * 4U ) / 4U ];
        if ( status != fifoStatusView[ c ] )
        {
            assert( ( status & ~0xCUL ) == 0UL );
            fifoFlags[ c ] &= status;
        }
        if ( hardware.words[ ( 0xF8U + c * 4U ) / 4U ] == 0xFFUL )
        {
            assert( fifoCount[ c ] != 0U );
            fifoTail[ c ] = ( fifoTail[ c ] + 1U ) % CAN_RECEIVE_DEPTH;
            fifoCount[ c ]--;
            hardware.words[ ( 0xF8U + c * 4U ) / 4U ] = 0UL;
        }
        if ( ( hardware.words[ ( 0xB8U + c * 4U ) / 4U ] & 1UL ) == 0UL )
        {
            fifoCount[ c ] = 0U;
            fifoTail[ c ] = 0U;
        }
        status = fifoFlags[ c ] | ( ( uint32 )fifoCount[ c ] << 8U );
        if ( fifoCount[ c ] == 0U )
        {
            status |= 1UL;
        }
        fifoStatusView[ c ] = status;
        hardware.words[ ( 0xD8U + c * 4U ) / 4U ] = status;
        if ( fifoCount[ c ] != 0U )
        {
            memcpy( &hardware.bytes[ 0x6000U + c * 128U ] ,
                    fifo[ c ][ fifoTail[ c ] ] , sizeof( fifo[ c ][ 0 ] ) );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    Register
-------------------------------------------------------------------------------------------------*/
static volatile uint8 *Register( uintptr address , uint8 width )
{
    uint32 offset;

    assert( ( address % width ) == 0U );
    Synchronize( );
    if ( ( address >= 0xFFC10000UL )
         && ( address + width <= 0xFFC14C40UL ) )
    {
        return ( volatile uint8 * )portHardware + address - 0xFFC10000UL;
    }
    assert( address >= 0xFFD00000UL && address + width <= 0xFFD10000UL );
    offset = ( uint32 )( address - 0xFFD00000UL );
    if ( width == 1U )
    {
        assert( ( ( offset >= 0x250UL ) && ( offset < 0x310UL ) )
                || ( ( offset >= 0x350UL ) && ( offset < 0x410UL ) ) );
        assert( ( offset & 31UL ) == 16UL );
    }
    else
    {
        assert( width == 4U );
    }
    return &hardware.bytes[ offset ];
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( *Register( address , 1U ) )
#define REG16( address ) ( *( volatile uint16 * )Register( address , 2U ) )
#define REG32( address ) ( *( volatile uint32 * )Register( address , 4U ) )
#undef CKSC_ICANS_ACT
#undef CKSC_IPERI2S_ACT
#undef CKSC_PPLLCLKS_ACT
#define CKSC_ICANS_ACT canClock
#define CKSC_IPERI2S_ACT periClock
#define CKSC_PPLLCLKS_ACT pllClock
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/CAN/CAN.c"

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    interruptDepth++;
    return 0UL;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
    assert( interruptDepth != 0UL );
    interruptDepth--;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsThreadContext
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsThreadContext( void )
{
    return ( uint8 )( ( threadContext != 0U ) && ( interruptDepth == 0UL ) );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    return ticks;
}

/*-------------------------------------------------------------------------------------------------
    Mutex_Constructor
-------------------------------------------------------------------------------------------------*/
void Mutex_Constructor( Mutex *mutex )
{
    static const Mutex unlocked = MUTEX_INITIALIZER;

    *mutex = unlocked;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    uint8 i;

    assert( interruptDepth == 0UL );
    for ( i = 0U ; i < lockCount ; i++ )
    {
        if ( locks[ i ] == mutex )
        {
            return KERNEL_INVALID;
        }
    }
    assert( lockCount < 8U );
    locks[ lockCount++ ] = mutex;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( interruptDepth == 0UL && lockCount != 0U );
    assert( locks[ lockCount - 1U ] == mutex );
    lockCount--;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event *event )
{
    memset( event , 0 , sizeof( *event ) );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event *event )
{
    assert( interruptDepth != 0UL );
    event->signaled = 0U;
    return resetFailure != 0U ? KERNEL_INVALID : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event *event )
{
    assert( interruptDepth != 0UL );
    event->signaled = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel , ICU_CCALLBACK callback , void *context )
{
    assert( channel < ICU_CHANNEL_MAX && enabled[ channel ] == 0U );
    callbacks[ channel ] = callback;
    contexts[ channel ] = context;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_IsRegistered
-------------------------------------------------------------------------------------------------*/
uint8 ICU_IsRegistered( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    return ( uint8 )( callbacks[ channel ] != NULL );
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Enable( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX && callbacks[ channel ] != NULL );
    enabled[ channel ] = 1U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    enabled[ channel ] = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Interrupt
-------------------------------------------------------------------------------------------------*/
static void Interrupt( uint16 channel )
{
    assert( enabled[ channel ] != 0U && callbacks[ channel ] != NULL );
    assert( interruptDepth == 0UL );
    callbacks[ channel ]( contexts[ channel ] );
    assert( interruptDepth == 0UL );
    Synchronize( );
}

/*-------------------------------------------------------------------------------------------------
    Inject
-------------------------------------------------------------------------------------------------*/
static void Inject( uint8 channel , const CAN_Frame *frame )
{
    uint32 *words;
    uint8 index;
    uint8 i;

    Synchronize( );
    assert( ( CAN_RFCC( channel ) & 1UL ) != 0UL );
    if ( fifoCount[ channel ] == CAN_RECEIVE_DEPTH )
    {
        fifoFlags[ channel ] |= 4UL;
        return;
    }
    index = ( fifoTail[ channel ] + fifoCount[ channel ] ) % CAN_RECEIVE_DEPTH;
    words = fifo[ channel ][ index ];
    words[ 0 ] = frame->id | ( ( uint32 )frame->extended << 31U )
               | ( ( uint32 )frame->rtr << 30U );
    words[ 1 ] = ( ( uint32 )frame->dlc << 28U ) | frame->timestamp;
    words[ 2 ] = ( ( uint32 )frame->fd << 2U ) | ( ( uint32 )frame->brs << 1U ) | frame->esi;
    for ( i = 0U ; i < 16U ; i++ )
    {
        words[ 3U + i ] = frame->data[ i * 4U ]
                       | ( ( uint32 )frame->data[ i * 4U + 1U ] << 8U )
                       | ( ( uint32 )frame->data[ i * 4U + 2U ] << 16U )
                       | ( ( uint32 )frame->data[ i * 4U + 3U ] << 24U );
    }
    fifoCount[ channel ]++;
    fifoFlags[ channel ] |= 8UL;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event *event , uint32 timeoutTicks )
{
    uint8 channel = waitingDevice->channel;
    CAN_Frame simultaneous;

    assert( interruptDepth == 0UL );
    waitCalls++;
    if ( event->signaled != 0U )
    {
        event->signaled = 0U;
        return KERNEL_OK;
    }
    if ( waitCalls == 1U )
    {
        firstWait = timeoutTicks;
    }
    if ( scenario == WAIT_TX_OK )
    {
        assert( event == &waitingDevice->transmitEvent );
        assert( ( CAN_TMC( channel ) & 1U ) != 0U );
        Inject( channel , &incoming );
        Interrupt( CAN_RX_INTERRUPT );
        assert( CAN_Receive( waitingDevice , &simultaneous , 1UL ) == CAN_RESULT_OK );
        assert( simultaneous.id == incoming.id );
        hardware.bytes[ 0x250U + channel * 32U ] = 0U;
        hardware.bytes[ 0x350U + channel * 32U ] = 4U;
        Interrupt( canErrorInterrupts[ channel ] + 2U );
    }
    else if ( ( scenario == WAIT_BUS_OFF ) || ( scenario == WAIT_TDC_ERROR ) )
    {
        if ( scenario == WAIT_BUS_OFF )
        {
            hardware.words[ ( 8U + channel * 16U ) / 4U ] |= 0x10UL;
            hardware.words[ ( 12U + channel * 16U ) / 4U ] |= 8UL;
        }
        else
        {
            hardware.words[ ( 0x70CU + channel * 32U ) / 4U ] |= 0x80UL;
        }
        Interrupt( canErrorInterrupts[ channel ] );
    }
    else if ( scenario == WAIT_RX_DATA )
    {
        assert( event == &waitingDevice->receiveEvent );
        Inject( channel , &incoming );
        Interrupt( CAN_RX_INTERRUPT );
    }
    else if ( scenario == WAIT_RX_SPURIOUS )
    {
        if ( waitCalls == 1U )
        {
            ticks += 2UL;
            return KERNEL_OK;
        }
        assert( timeoutTicks == firstWait - 2UL );
        ticks += timeoutTicks;
        return KERNEL_TIMEOUT;
    }
    else if ( scenario == WAIT_KERNEL_ERROR )
    {
        return KERNEL_INVALID;
    }
    else if ( scenario == WAIT_TX_SPURIOUS )
    {
        return KERNEL_OK;
    }
    else
    {
        ticks += timeoutTicks;
        return KERNEL_TIMEOUT;
    }
    assert( event->signaled != 0U );
    event->signaled = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    SetWait
-------------------------------------------------------------------------------------------------*/
static void SetWait( CAN *device , uint8 next )
{
    waitingDevice = device;
    scenario = next;
    waitCalls = 0U;
}

/*-------------------------------------------------------------------------------------------------
    TestFrames
-------------------------------------------------------------------------------------------------*/
static void TestFrames( CAN *device )
{
    CAN_Frame frame = { 0 };
    CAN_Frame received;
    CAN_Frame unchanged;
    uint8 dlc;
    uint8 i;
    uint8 size;
    uint32 control;

    frame.id = 0x1ABCDEUL;
    frame.extended = 1U;
    frame.fd = 1U;
    frame.brs = 1U;
    frame.esi = 1U;
    frame.timestamp = 0xFFFEU;
    for ( i = 0U ; i < 64U ; i++ )
    {
        frame.data[ i ] = i ^ 0xA5U;
    }
    for ( dlc = 0U ; dlc < 16U ; dlc++ )
    {
        frame.dlc = dlc;
        incoming = frame;
        SetWait( device , WAIT_TX_OK );
        assert( CAN_Send( device , &frame , 7UL ) == CAN_RESULT_OK );
        assert( CAN_TX( 0U , 0UL ) == 0x801ABCDEUL );
        assert( CAN_TX( 0U , 4UL ) == ( uint32 )dlc << 28U );
        assert( CAN_TX( 0U , 8UL ) == 6UL );
        size = canDataLengths[ dlc ];
        for ( i = 0U ; i < size ; i++ )
        {
            control = CAN_TX( 0U , 12UL + ( i & ~3U ) );
            assert( ( uint8 )( control >> ( ( i & 3U ) * 8U ) ) == frame.data[ i ] );
        }
        SetWait( device , WAIT_RX_DATA );
        memset( &received , 0xCC , sizeof( received ) );
        assert( CAN_Receive( device , &received , 7UL ) == CAN_RESULT_OK );
        assert( received.id == frame.id && received.dlc == dlc );
        assert( received.fd == 1U && received.brs == 1U && received.esi == 1U );
        assert( received.extended == 1U && received.timestamp == 0xFFFEU );
        assert( memcmp( received.data , frame.data , size ) == 0 );
        for ( i = size ; i < 64U ; i++ )
        {
            assert( received.data[ i ] == 0U );
        }
    }
    frame.fd = 0U;
    frame.brs = 0U;
    frame.esi = 0U;
    frame.extended = 0U;
    frame.id = 0x321UL;
    incoming = frame;
    Inject( 0U , &incoming );
    Interrupt( CAN_RX_INTERRUPT );
    assert( CAN_Receive( device , &received , 1UL ) == CAN_RESULT_OK );
    assert( received.fd == 0U && received.dlc == 15U && received.id == 0x321UL );
    assert( memcmp( received.data , frame.data , 8U ) == 0 && received.data[ 8 ] == 0U );
    frame.rtr = 1U;
    incoming = frame;
    SetWait( device , WAIT_TX_OK );
    assert( CAN_Send( device , &frame , 7UL ) == CAN_RESULT_OK );
    assert( CAN_TX( 0U , 0UL ) == 0x40000321UL && CAN_TX( 0U , 8UL ) == 0UL );
    SetWait( device , WAIT_RX_DATA );
    assert( CAN_Receive( device , &received , 7UL ) == CAN_RESULT_OK );
    assert( received.rtr == 1U && received.dlc == 15U );
    for ( i = 0U ; i < 64U ; i++ )
    {
        assert( received.data[ i ] == 0U );
    }
    unchanged = received;
    ticks = 0xFFFFFFFEUL;
    SetWait( device , WAIT_RX_SPURIOUS );
    assert( CAN_Receive( device , &received , 5UL ) == CAN_RESULT_TIMEOUT );
    assert( waitCalls == 2U && ticks == 3UL && device->initialized != 0U );
    assert( memcmp( &received , &unchanged , sizeof( received ) ) == 0 );
}

/*-------------------------------------------------------------------------------------------------
    TestOverflow
-------------------------------------------------------------------------------------------------*/
static void TestOverflow( CAN *device )
{
    CAN_Frame received;
    uint8 i;

    incoming.rtr = 0U;
    incoming.dlc = 1U;
    for ( i = 0U ; i < CAN_RECEIVE_DEPTH + 1U ; i++ )
    {
        incoming.data[ 0 ] = i;
        Inject( 0U , &incoming );
    }
    Interrupt( CAN_RX_INTERRUPT );
    assert( CAN_Receive( device , &received , 1UL ) == CAN_RESULT_OVERRUN );
    for ( i = 0U ; i < CAN_RECEIVE_DEPTH ; i++ )
    {
        assert( CAN_Receive( device , &received , 1UL ) == CAN_RESULT_OK );
        assert( received.data[ 0 ] == i );
    }
    assert( fifoCount[ 0 ] == 0U );
    for ( i = 0U ; i < CAN_RECEIVE_DEPTH + 1U ; i++ )
    {
        incoming.data[ 0 ] = i;
        Inject( 0U , &incoming );
        Interrupt( CAN_RX_INTERRUPT );
    }
    assert( CAN_Receive( device , &received , 1UL ) == CAN_RESULT_OVERRUN );
    for ( i = 0U ; i < CAN_RECEIVE_DEPTH ; i++ )
    {
        assert( CAN_Receive( device , &received , 1UL ) == CAN_RESULT_OK );
        assert( received.data[ 0 ] == i );
    }
    assert( CAN_Initialize( device , &fdConfig ) == CAN_RESULT_OK );
    assert( device->overrun == 0U && device->count == 0U );
}

/*-------------------------------------------------------------------------------------------------
    TestFaults
-------------------------------------------------------------------------------------------------*/
static void TestFaults( CAN *device )
{
    CAN_Frame frame = { 0 };
    CAN_Frame received;
    uint8 cases[ 5 ] =
    {
        WAIT_TX_TIMEOUT , WAIT_BUS_OFF , WAIT_TDC_ERROR , WAIT_KERNEL_ERROR , WAIT_TX_SPURIOUS
    };
    uint32 results[ 5 ] =
    {
        CAN_RESULT_TIMEOUT , CAN_RESULT_BUS_OFF , CAN_RESULT_DATA_ERROR ,
        CAN_RESULT_KERNEL_ERROR , CAN_RESULT_KERNEL_ERROR
    };
    uint8 i;

    for ( i = 0U ; i < 5U ; i++ )
    {
        SetWait( device , cases[ i ] );
        assert( CAN_Send( device , &frame , 3UL ) == results[ i ] );
        assert( device->initialized == 0U && device->transmitting == 0U );
        assert( CAN_Send( device , &frame , 3UL ) == results[ i ] );
        assert( CAN_Receive( device , &received , 3UL ) == results[ i ] );
        Interrupt( canErrorInterrupts[ 0 ] + 2U );
        Interrupt( CAN_RX_INTERRUPT );
        assert( CAN_Initialize( device , &fdConfig ) == CAN_RESULT_OK );
    }
    SetWait( device , WAIT_BUS_OFF );
    assert( CAN_Receive( device , &received , 3UL ) == CAN_RESULT_BUS_OFF );
    assert( CAN_Initialize( device , &fdConfig ) == CAN_RESULT_OK );
    SetWait( device , WAIT_KERNEL_ERROR );
    assert( CAN_Receive( device , &received , 3UL ) == CAN_RESULT_KERNEL_ERROR );
    assert( CAN_Initialize( device , &fdConfig ) == CAN_RESULT_OK );
    resetFailure = 1U;
    assert( CAN_Send( device , &frame , 3UL ) == CAN_RESULT_KERNEL_ERROR );
    resetFailure = 0U;
    assert( CAN_Initialize( device , &fdConfig ) == CAN_RESULT_OK );
    assert( CAN_Initialize( device , &classicConfig ) == CAN_RESULT_OK );
    frame.fd = 1U;
    assert( CAN_Send( device , &frame , 3UL ) == CAN_RESULT_UNSUPPORTED );
    assert( device->initialized != 0U && CAN_FDCFG( 0U ) == 0x40000000UL );
    assert( CAN_NCFG( 0U ) == 0x010C0804UL );
    assert( CAN_Initialize( device , &fdConfig ) == CAN_RESULT_OK );
}

/*-------------------------------------------------------------------------------------------------
    TestOwnership
-------------------------------------------------------------------------------------------------*/
static void TestOwnership( CAN *device )
{
    CAN other;
    CAN_Frame received;
    uint32 transitions = globalTransitions;
    uint8 c;

    CAN_Constructor( &other , 0U , &testPins[ 0 ] );
    assert( CAN_Initialize( &other , &fdConfig ) == CAN_RESULT_BUSY );
    CAN_Destructor( &other );
    for ( c = 1U ; c < CAN_CHANNEL_COUNT ; c++ )
    {
        CAN_Constructor( &other , c , &testPins[ c ] );
        assert( CAN_Initialize( &other , &fdConfig ) == CAN_RESULT_OK );
        incoming.id = c;
        Inject( c , &incoming );
        Interrupt( CAN_RX_INTERRUPT );
        assert( CAN_Receive( &other , &received , 1UL ) == CAN_RESULT_OK );
        assert( received.id == c && device->initialized != 0U );
        SetWait( &other , WAIT_TX_TIMEOUT );
        assert( CAN_Send( &other , &incoming , 1UL ) == CAN_RESULT_TIMEOUT );
        assert( device->initialized != 0U && CAN_CCTR( 0U ) == CAN_CTR_ERROR_ENABLE );
        CAN_Destructor( &other );
        assert( callbacks[ canErrorInterrupts[ c ] ] == NULL );
        assert( callbacks[ canErrorInterrupts[ c ] + 2U ] == NULL );
    }
    assert( globalTransitions == transitions );
    blockedChannel = 1U;
    hardware.words[ ( 8U + 16U ) / 4U ] = 5UL;
    CAN_Constructor( &other , 1U , &testPins[ 1 ] );
    assert( CAN_Initialize( &other , &fdConfig ) == CAN_RESULT_TIMEOUT );
    assert( device->initialized != 0U );
    blockedChannel = 0xFFU;
    CAN_Destructor( &other );
    assert( globalTransitions == transitions );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    CAN device;
    CAN_Frame frame = { 0 };
    uint8 c;

    hardware.words[ 0x88U / 4U ] = 5UL;
    for ( c = 0U ; c < CAN_CHANNEL_COUNT ; c++ )
    {
        hardware.words[ ( 4U + c * 16U ) / 4U ] = 5UL;
    }
    CAN_Constructor( &device , 0U , &testPins[ 0 ] );
    assert( CAN_Send( &device , &frame , 1UL ) == CAN_RESULT_NOT_READY );
    assert( CAN_Receive( &device , &frame , 1UL ) == CAN_RESULT_NOT_READY );
    canClock = 1UL;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_CLOCK_ERROR );
    canClock = 3UL;
    periClock = 0UL;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_CLOCK_ERROR );
    periClock = 1UL;
    callbacks[ 115 ] = CAN_TransmitInterrupt;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_BUSY );
    callbacks[ 115 ] = NULL;
    CAN_GCTR = 0UL;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_BUSY );
    CAN_GCTR = 5UL;
    ramBusy = 1U;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_TIMEOUT );
    ramBusy = 0U;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_OK );
    assert( CAN_NCFG( 0U ) == 0x0F3E7800UL );
    assert( CAN_DCFG( 0U ) == 0x033E0000UL );
    assert( CAN_FDCFG( 0U ) == 0x000F0200UL );
    assert( CAN_GAFLCFG0 == 0x01010101UL && CAN_GAFLCFG1 == 0x01010000UL );
    TestFrames( &device );
    TestOverflow( &device );
    TestFaults( &device );
    TestOwnership( &device );
    threadContext = 0U;
    assert( CAN_Send( &device , &frame , 1UL ) == CAN_RESULT_NOT_READY );
    assert( CAN_Receive( &device , &frame , 1UL ) == CAN_RESULT_NOT_READY );
    threadContext = 1U;
    CAN_Destructor( &device );
    assert( canModuleClaimed == 0U && callbacks[ CAN_RX_INTERRUPT ] == NULL );
    assert( CAN_GCTR == 5UL && lockCount == 0U && interruptDepth == 0UL && failCount == 0UL );
    blockedGlobal = 0U;
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_TIMEOUT );
    blockedGlobal = 0xFFU;
    CAN_Destructor( &device );
    assert( canModuleClaimed == 0U );
    assert( CAN_Initialize( &device , &fdConfig ) == CAN_RESULT_OK );
    CAN_Destructor( &device );
    assert( lockCount == 0U && interruptDepth == 0UL && failCount == 0UL );
    puts( "can_test passed" );
    return 0;
}
