#include <assert.h>
#include <setjmp.h>
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"

#define KERNEL_TIME_SLICE_MS 1U
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Debug.h"
#include "ThreadA.h"
#include "ThreadADC.h"
#include "LCD.h"
#include "MCAL.h"
#include "Mutex.h"
#include "MtxQueue.h"
#include "LED.h"
#include "OSTM.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "TAUJ.h"
#include "ThreadINT.h"
#include "VDI.h"

static uint32 testPsw;
static uint32 unlockedPsw;
static uint32 timerCompare;
static uint32 interruptClears;
static uint32 yieldPsw;
static uint32 yieldTicksBefore;
static uint32 yieldTicksAfterSchedule;
static uint32 yieldClearsBefore;
static uint32 yieldClearsAfterSchedule;
static uint32 yieldFrame;
static uint32 resumedFrame;
static uint32 * scheduledFrame;
static uint32 * selectedFrameOnYield;
static uint8 mockLocked;
static uint8 exitOnUnlock;
static jmp_buf exitJump;
static uint8 mutexYieldMode;
static Kernel_Event * signalEventOnYield;
static Kernel_Event constructorEvent;
static jmp_buf mutexYieldJump;
static uint32 timerResult;
#include "../src/Kernel/Kernel.c"
#include "../src/Kernel/Kernel_Priority.c"
#include "../src/Kernel/Interrupt.c"
#include "../src/Kernel/Profiler/Profiler.c"
#include "../src/Kernel/Mutex/MtxQueue.c"
#include "../src/Kernel/Mutex/Mutex.c"
#include "../src/Kernel/Mutex/MutexKernel.c"
#include "../src/Kernel/DLINK/DLINK.c"
#include "../src/Kernel/Queue/Queue.c"

#define currentThread ExeThread
#define Kernel_RemoveCurrentThread Kernel_RemoveExeThread
#define Kernel_EnqueueThread Kernel_PushThread
#define KernelStart Kernel_Start
#define KernelSchedule Kernel_Schedule
#define KernelSleep Kernel_Wait
#define KernelFail Kernel_Fail

#include "kernel_test_stubs.h"

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Enter
-------------------------------------------------------------------------------------------------*/
uint32 CriticalPort_Enter( void )
{
    return 0x20U;
}

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Leave
-------------------------------------------------------------------------------------------------*/
void CriticalPort_Leave( uint32 psw )
{
    assert( psw == 0x20U );
}

static TCB * selectedOnYield;
static uint32 ledInitializations;
static uint8 taujFailure;
static uint8 exitOnTaujFailure;
static uint8 exitOnSpinFailure;
static jmp_buf spinFailureJump;
static uint32 taujStarts;
static uint32 taujStops;
static uint32 timingCounter;

void Debug_ConfigureApplication( void )
{
}

LCD *Debug_GetDisplay( void )
{
    return NULL;
}

uint32 LCD_Initialize( LCD *device )
{
    ( void )device;
    return RIIC_RESULT_OK;
}

uint32 LCD_Transmit( LCD *device , const char *text )
{
    ( void )device;
    ( void )text;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Constructor
-------------------------------------------------------------------------------------------------*/
void MCAL_Constructor( void )
{
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Deepstop
-------------------------------------------------------------------------------------------------*/
void MCAL_Deepstop( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Wakeup
-------------------------------------------------------------------------------------------------*/
void MCAL_Wakeup( void )
{
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Constructor
-------------------------------------------------------------------------------------------------*/
void RLIN3_Constructor( RLIN3 *device, uint8 unit )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Debug_Constructor
-------------------------------------------------------------------------------------------------*/
void Debug_Constructor( Debug *device, VDI *vdi )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_DebugConfigure
-------------------------------------------------------------------------------------------------*/
void Kernel_DebugConfigure( Debug *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Constructor
-------------------------------------------------------------------------------------------------*/
void RIIC_Constructor( RIIC *device, uint8 unit )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Constructor
-------------------------------------------------------------------------------------------------*/
void LCD_Constructor( LCD *device, RIIC *bus, uint8 address )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadA_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadA_Configure( void ( *transmit )( const char *text ), LCD *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadADC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadADC_Configure( LCD *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Configure( LCD *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Report
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Report( void ( *transmit )( const char *text ) )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadINT_Configure( LCD *device, void ( *deepstop )( void ) )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    LED_Constructor
-------------------------------------------------------------------------------------------------*/
void LED_Constructor( LED *this, uint8 channel, uint8 pin )
{
    assert( this == &kernelProfiler.led && channel == 8U && pin == 5U );
    ledInitializations ++;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ *this, uint8 unit, uint8 channel )
{
    assert( ( unit == 0U && channel == 3U ) || ( unit == 3U && channel == 0U ) );
    this->base = 0UL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ * this, uint64 periodMs )
{
    ( void )this;
    ( void )periodMs;
    if ( taujFailure != 0U )
    {
        exitOnTaujFailure = 1U;
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ * this )
{
    ( void )this;
    taujStarts ++;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_StartInput
-------------------------------------------------------------------------------------------------*/
void TAUJ_StartInput( TAUJ *this )
{
    assert( this == &kernelProfiler.timingTimer );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetCounter
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetCounter( TAUJ *this )
{
    assert( this == &kernelProfiler.timingTimer );
    return timingCounter;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetReload
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetReload( TAUJ *this, uint32 reload )
{
    assert( this == &kernelProfiler.timingTimer && reload == 0xFFFFFFFFUL );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ * this )
{
    ( void )this;
    taujStops ++;
    if ( exitOnSpinFailure != 0U )
    {
        longjmp( spinFailureJump, 1 );
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchInitFrame
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchInitFrame( uint32 * frame )
{
    ( void )frame;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchStart
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchStart( uint32 * frame )
{
    ( void )frame;
    mockLocked = 0U;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    mockLocked = 1U;
    if ( exitOnTaujFailure != 0U )
    {
        longjmp( exitJump, 1 );
    }
    return testPsw;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    unlockedPsw = psw;
    mockLocked = 0U;
    if ( exitOnUnlock != 0U )
    {
        longjmp( exitJump, 1 );
    }
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchYield
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchYield( uint32 psw )
{
    TCB * sleepingThread = ExeThread;
    uint32 ticksWaited = 0U;

    if ( mutexYieldMode != 0U )
    {
        TCB * blocked = ExeThread;
        Mutex * waiting = MtxQueue_WaitingMutex( blocked );

        assert( mockLocked == 1U );
        KernelSchedule( &yieldFrame );
        mockLocked = 0U;
        if ( mutexYieldMode == 1U )
        {
            longjmp( mutexYieldJump, 1 );
        }
        if ( mutexYieldMode == 3U )
        {
            assert( waiting != NULL && ExeThread == waiting->owner );
            mutexYieldMode = 2U;
            assert( MutexUnlock( waiting ) == KERNEL_OK );
            mutexYieldMode = 3U;
            assert( ExeThread == blocked && waiting->owner == blocked );
        }
        return;
    }
    if ( sleepingThread->state == THREAD_WAITING_EVENT )
    {
        Kernel_Event * waitingEvent = sleepingThread->waitingEvent;

        assert( mockLocked == 1U && waitingEvent != NULL );
        yieldPsw = psw;
        scheduledFrame = KernelSchedule( &yieldFrame );
        selectedOnYield = ExeThread;
        selectedFrameOnYield = selectedOnYield->frame;
        mockLocked = 0U;
        while ( sleepingThread->state == THREAD_WAITING_EVENT && ticksWaited < 4U )
        {
            if ( signalEventOnYield != NULL )
            {
                assert( signalEventOnYield == waitingEvent );
                assert( Kernel_EventSignalFromISR( signalEventOnYield ) == KERNEL_OK );
                signalEventOnYield = NULL;
                Kernel_InterruptExit( &resumedFrame );
            }
            else
            {
                KernelTick( &resumedFrame );
            }
            ticksWaited ++;
        }
        assert( sleepingThread->state == THREAD_READY );
        assert( ExeThread == sleepingThread );
        unlockedPsw = psw;
        return;
    }
    assert( mockLocked == 1U && sleepingThread->state == THREAD_SLEEPING );
    yieldPsw = psw;
    yieldTicksBefore = tickCount;
    yieldClearsBefore = interruptClears;
    scheduledFrame = KernelSchedule( &yieldFrame );
    selectedOnYield = ExeThread;
    selectedFrameOnYield = selectedOnYield->frame;
    yieldTicksAfterSchedule = tickCount;
    yieldClearsAfterSchedule = interruptClears;
    mockLocked = 0U;
    while ( sleepingThread->state == THREAD_SLEEPING && ticksWaited < 4U )
    {
        KernelTick( &resumedFrame );
        ticksWaited ++;
    }
    assert( sleepingThread->state == THREAD_READY );
    assert( ExeThread == sleepingThread );
    unlockedPsw = psw;
}
/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
uint32 OSTM0_Start( uint32 compare )
{
    timerCompare = compare;
    return timerResult;
}
/*-------------------------------------------------------------------------------------------------
    OSTM0_ClearInterrupt
-------------------------------------------------------------------------------------------------*/
void OSTM0_ClearInterrupt( void )
{
    interruptClears ++;
}

/*-------------------------------------------------------------------------------------------------
    TestThread
-------------------------------------------------------------------------------------------------*/
static void TestThread( void )
{
}

/*-------------------------------------------------------------------------------------------------
    TestSpinFailure
-------------------------------------------------------------------------------------------------*/
static void TestSpinFailure( uint32 us )
{
    exitOnSpinFailure = 1U;
    if ( setjmp( spinFailureJump ) == 0 )
    {
        Kernel_Spinlock( us );
        assert( 0 );
    }
    exitOnSpinFailure = 0U;
    mockLocked = 0U;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    uint32 frame;
    uint32 * tickFrame;
    uint8 i;
    const char *threadName = "TestThread";
    Mutex first = MUTEX_INITIALIZER;
    Mutex second = MUTEX_INITIALIZER;

    constructorEvent.waiters.base.head = &threads[ 0 ].waitNode;
    constructorEvent.waiters.base.tail = &threads[ 1 ].waitNode;
    constructorEvent.signaled = 1U;
    Kernel_Constructor( &constructorEvent );
    TestSpinFailure( 0U );
    TestSpinFailure( 101U );
    TestSpinFailure( 10U );
    assert( spinWaitCalls == 0U && spinMutex.owner == &bootThread );
    assert( MutexUnlock( &spinMutex ) == MUTEX_OK );
    kernelProfiler.timerActive = 1U;
    Kernel_Spinlock( 1U );
    assert( spinWaitArgument == 1U && spinMutex.owner == NULL );
    Kernel_Spinlock( 100U );
    assert( spinWaitArgument == 100U && spinMutex.owner == NULL );
    spinWaitResult = 0U;
    TestSpinFailure( 10U );
    assert( spinWaitCalls == 3U && spinMutex.owner == &bootThread );
    assert( MutexUnlock( &spinMutex ) == MUTEX_OK );
    assert( interruptDepth == 0U && mockLocked == 0U );
    assert( MutexLock( &spinMutex ) == MUTEX_OK );
    TestSpinFailure( 10U );
    assert( spinWaitCalls == 3U );
    assert( MutexUnlock( &spinMutex ) == MUTEX_OK );
    spinWaitResult = 1U;
    kernelProfiler.timerActive = 1U;
    kernelProfiler.timingPrevious = 20U;
    timingCounter = 8U;
    Profiler_Account( &kernelProfiler, 0U );
    timingCounter = 0xFFFFFFFCUL;
    Profiler_Account( &kernelProfiler, 1U );
    assert( kernelProfiler.elapsed[ 0 ] == 12U );
    assert( kernelProfiler.elapsed[ 1 ] == 12U );
    kernelProfiler.timerActive = 0U;
    kernelProfiler.elapsed[ 0 ] = 0U;
    kernelProfiler.elapsed[ 1 ] = 0U;
    assert( constructorEvent.waiters.base.head == NULL );
    assert( constructorEvent.waiters.base.tail == NULL );
    assert( constructorEvent.signaled == 0U );
    assert( Kernel_IsThreadContext( ) == 0U );
    assert( Kernel_CreateThread( TestThread, 4U, "TestThread" ) == KERNEL_INVALID );
    assert( Kernel_CreateThread( TestThread, 255U, "TestThread" ) == KERNEL_INVALID );
    for ( i = 0U; i < KERNEL_PRIORITY_LEVELS; i ++ )
    {
        assert( Kernel_CreateThread( TestThread, ( uint8 )( 3U - i ), threadName ) == KERNEL_OK );
    }
    assert( threads[ 0 ].name == threadName );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( Kernel_IsThreadContext( ) != 0U );
    testPsw = 0x20U;
    assert( Kernel_IsThreadContext( ) == 0U );
    TestSpinFailure( 10U );
    assert( spinMutex.owner == NULL && spinWaitCalls == 3U );
    testPsw = 0U;
    for ( i = 0U; i < KERNEL_PRIORITY_LEVELS; i ++ )
    {
        assert( ExeThread == &threads[ 3U - i ] );
        ExeThread->state = THREAD_FINISHED;
        Kernel_RemoveCurrentThread( );
        KernelTick( &frame );
    }
    assert( ExeThread == &idleThread );
    assert( Kernel_IsThreadContext( ) == 0U );
    interruptClears = 0U;

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    exitOnUnlock = 1U;
    if ( setjmp( exitJump ) == 0 )
    {
        Kernel_ThreadEntry( TestThread );
        assert( 0 );
    }
    exitOnUnlock = 0U;
    assert( threads[ 0 ].state == THREAD_FINISHED );
    assert( RdyQueue[ 1 ].base.head == &threads[ 1 ].readyNode && RdyQueue[ 1 ].base.tail == &threads[ 1 ].readyNode );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 1 ] );
    interruptClears = 0U;

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_GetTicks( ) == 0U );
    assert( Kernel_CreateThread( TestThread, 2U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    testPsw = 0x1234U;
    timerResult = OSTM_RESULT_TIMEOUT;
    assert( KernelStart( ) == KERNEL_TIMER_ERROR );
    assert( timerCompare == 59999UL );
    assert( unlockedPsw == testPsw );
    assert( running == 0U );
    assert( ExeThread == NULL );
    assert( RdyQueue[ 2 ].base.head == &threads[ 0 ].readyNode && RdyQueue[ 2 ].base.tail == &threads[ 0 ].readyNode );
    assert( RdyQueue[ 1 ].base.head == &threads[ 1 ].readyNode && RdyQueue[ 1 ].base.tail == &threads[ 1 ].readyNode );
    testPsw = 0U;
    assert( Kernel_CreateThread( TestThread, 2U, "TestThread" ) == KERNEL_OK );
    assert( threads[ 0 ].readyNode.next == &threads[ 2 ].readyNode && threads[ 2 ].readyNode.next == NULL );
    timerResult = OSTM_RESULT_OK;
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 1 ] && running == 1U );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 2 ] );

    threads[ 2 ].state = THREAD_SLEEPING;
    threads[ 2 ].wakeTick = 3U;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 0 ] );
    assert( RdyQueue[ 1 ].base.head == &threads[ 0 ].readyNode && RdyQueue[ 1 ].base.tail == &threads[ 1 ].readyNode );
    assert( threads[ 0 ].sliceRemaining == 1U );
    tickFrame = KernelTick( & frame );
    assert( RdyQueue[ 1 ].base.head == &threads[ 1 ].readyNode );
    assert( ExeThread == &threads[ 1 ] );
    assert( tickFrame == threads[ 1 ].frame );
    tickFrame = KernelTick( & frame );
    assert( ExeThread == &threads[ 0 ] );
    assert( tickFrame == threads[ 0 ].frame );
    tickFrame = KernelTick( & frame );
    assert( ExeThread == &threads[ 2 ] );
    assert( tickFrame == threads[ 2 ].frame );
    assert( Kernel_GetTicks( ) == 3U );

    ExeThread = RdyQueue[ 1 ].base.head->value;
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    ExeThread = RdyQueue[ 1 ].base.head->value;
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    ExeThread = &threads[ 2 ];
    threads[ 2 ].state = THREAD_SLEEPING;
    tickCount = 0xFFFFFFFEUL;
    threads[ 2 ].wakeTick = 1U;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &idleThread );
    KernelTick( & frame );
    assert( ExeThread == &idleThread );
    testPsw = 0x20U;
    unlockedPsw = 0U;
    assert( Kernel_GetTicks( ) == 0xFFFFFFFFUL );
    assert( unlockedPsw == testPsw );
    testPsw = 0U;
    KernelTick( & frame );
    assert( ExeThread == &idleThread );
    assert( Kernel_GetTicks( ) == 0U );
    KernelTick( & frame );
    assert( ExeThread == &threads[ 2 ] );
    assert( interruptClears == 6U );

    assert( KernelSleep( 0U ) == KERNEL_INVALID );
    assert( KernelSleep( 0x80000000UL ) == KERNEL_INVALID );
    running = 1U;
    testPsw = 0x20U;
    assert( KernelSleep( 1U ) == KERNEL_INVALID );
    assert( threads[ 2 ].state == THREAD_READY );

    testPsw = 0U;
    Kernel_Constructor( & constructorEvent );
    for ( i = 0U; i < KERNEL_MAX_THREADS; i ++ )
    {
        assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    }
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_FULL );
    assert( threadCount == KERNEL_MAX_THREADS );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 0 ] );
    for ( i = 1U; i < KERNEL_MAX_THREADS; i ++ )
    {
        KernelTick( &frame );
        assert( ExeThread == &threads[ i ] );
    }
    KernelTick( &frame );
    assert( ExeThread == &threads[ 0 ] );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    timerResult = OSTM_RESULT_OK;
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 2 ] );
    testPsw = 0x100U;
    assert( KernelSleep( 1U ) == KERNEL_OK );
    assert( yieldPsw == 0x100U && unlockedPsw == 0x100U );
    assert( selectedOnYield == &threads[ 0 ] );
    assert( scheduledFrame == selectedFrameOnYield && threads[ 2 ].frame == &yieldFrame );
    assert( yieldTicksBefore == 0U && yieldTicksAfterSchedule == 0U && tickCount == 1U );
    assert( yieldClearsBefore == yieldClearsAfterSchedule );
    assert( ExeThread == &threads[ 2 ] );
    for ( i = 0U; i < 5U; i ++ )
    {
        assert( KernelSleep( 1U ) == KERNEL_OK );
        assert( selectedOnYield == ( ( i % 2U ) == 0U ? &threads[ 1 ] : &threads[ 0 ] ) );
        assert( ExeThread == &threads[ 2 ] );
    }
    assert( KernelSleep( 2U ) == KERNEL_OK );
    assert( selectedOnYield != &threads[ 2 ] && selectedOnYield != &idleThread );
    assert( tickCount == 8U && ExeThread == &threads[ 2 ] );
    tickCount = 0xFFFFFFFFUL;
    assert( KernelSleep( 2U ) == KERNEL_OK );
    assert( tickCount == 1U && ExeThread == &threads[ 2 ] );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( KernelSleep( 1U ) == KERNEL_OK );
    assert( selectedOnYield == &threads[ 1 ] && ExeThread == &threads[ 0 ] );
    assert( RdyQueue[ 1 ].base.head == &threads[ 0 ].readyNode && RdyQueue[ 1 ].base.tail == &threads[ 1 ].readyNode );
    assert( threads[ 0 ].readyNode.next == &threads[ 1 ].readyNode && threads[ 1 ].readyNode.next == NULL );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( KernelSleep( 1U ) == KERNEL_OK );
    assert( selectedOnYield == &idleThread );
    assert( ExeThread == &threads[ 0 ] && tickCount == 1U );

    Kernel_Constructor( & constructorEvent );
    {
        Kernel_Event event;

        Kernel_EventInit( &event );
        assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
        assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
        assert( KernelStart( ) == KERNEL_INVALID );
        signalEventOnYield = &event;
        assert( Kernel_EventWait( &event, 10U ) == KERNEL_OK );
        assert( signalEventOnYield == NULL && event.waiters.base.head == NULL );
        assert( ExeThread == &threads[ 1 ] && threads[ 0 ].state == THREAD_READY );
        assert( Kernel_EventSignalFromISR( &event ) == KERNEL_OK );
        assert( Kernel_EventWait( &event, KERNEL_EVENT_WAIT_FOREVER ) == KERNEL_OK );
        assert( event.signaled == 0U );
        assert( Kernel_EventWait( &event, 1U ) == KERNEL_TIMEOUT );
        assert( event.waiters.base.head == NULL && event.waiters.base.tail == NULL );
        assert( ExeThread == &threads[ 1 ] );
    }

    Kernel_Constructor( & constructorEvent );
    ledInitializations = 0U;
    taujStarts = 0U;
    taujStops = 0U;
    taujFailure = 1U;
    timerCompare = 0U;
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    if ( setjmp( exitJump ) == 0 )
    {
        KernelStart( );
        assert( 0 );
    }
    assert( running == 0U && timerCompare == 0U && ledInitializations == 0U );
    taujFailure = 0U;
    exitOnTaujFailure = 0U;
    Kernel_Constructor( & constructorEvent );
    timerCompare = 0U;
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ledInitializations == 1U && taujStarts == 1U && taujStops == 0U );
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &idleThread );
    KernelTick( &frame );
    assert( taujStarts == 1U && taujStops == 0U && ExeThread == &idleThread );

    Kernel_Constructor( & constructorEvent );
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( MutexLock( &first ) == KERNEL_INVALID );
    assert( Kernel_CreateThread( TestThread, 3U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID && running == 0U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    threads[ 1 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 1 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 0 ] );
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( MutexLock( &second ) == KERNEL_INVALID );
    testPsw = 0x20U;
    assert( MutexLock( &first ) == KERNEL_INVALID );
    assert( MutexUnlock( &second ) == KERNEL_INVALID );
    testPsw = 0U;

    threads[ 1 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 1 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 1 ] );
    assert( MutexUnlock( &second ) == KERNEL_INVALID );
    assert( MutexLock( &first ) == KERNEL_OK );
    mutexYieldMode = 1U;
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &second );
        assert( 0 );
    }
    assert( ExeThread == &threads[ 0 ] && threads[ 0 ].priority == 1U );
    assert( threads[ 1 ].state == THREAD_WAITING_MUTEX && MtxQueue_Find( &second ) != NULL &&
            MtxQueue_Find( &second )->waiters.base.head == &threads[ 1 ].waitNode );
    assert( MutexLock( &first ) == KERNEL_INVALID );

    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 2 ] );
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &first );
        assert( 0 );
    }
    assert( ExeThread == &threads[ 0 ] );
    assert( threads[ 0 ].priority == 0U && threads[ 1 ].priority == 0U );
    assert( threads[ 2 ].state == THREAD_WAITING_MUTEX && MtxQueue_Find( &first ) != NULL &&
            MtxQueue_Find( &first )->waiters.base.head == &threads[ 2 ].waitNode );

    mutexYieldMode = 2U;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( ExeThread == &threads[ 1 ] && second.owner == &threads[ 1 ] );
    assert( threads[ 0 ].priority == 3U && threads[ 1 ].priority == 0U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( ExeThread == &threads[ 2 ] && first.owner == &threads[ 2 ] );
    assert( threads[ 1 ].priority == 1U && threads[ 2 ].priority == 0U );
    assert( MutexUnlock( &second ) == KERNEL_INVALID );
    assert( MutexUnlock( &first ) == KERNEL_OK && first.owner == NULL );
    assert( MtxQueue_Find( &first ) == NULL );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 1 ] );
    assert( MutexUnlock( &second ) == KERNEL_OK && second.owner == NULL );
    assert( MtxQueue_OwnedCount( &threads[ 1 ] ) == 0U && MtxQueue_OwnedCount( &threads[ 0 ] ) == 0U );

    assert( MutexLock( &first ) == KERNEL_OK );
    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 2 ] );
    mutexYieldMode = 3U;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 2 ] && ExeThread == &threads[ 2 ] );
    assert( MutexUnlock( &first ) == KERNEL_OK );

    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 1 ] );
    assert( MutexLock( &spinMutex ) == MUTEX_OK );
    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 2 ] );
    Kernel_Spinlock( 10U );
    assert( ExeThread == &threads[ 2 ] && spinMutex.owner == NULL );
    assert( spinWaitArgument == 10U && MtxQueue_Find( &spinMutex ) == NULL );
    mutexYieldMode = 0U;

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 3U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    threads[ 1 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 1 ] );
    KernelSchedule( &frame );
    assert( MutexLock( &first ) == KERNEL_OK );
    threads[ 1 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 1 ] );
    KernelSchedule( &frame );
    mutexYieldMode = 1U;
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &first );
        assert( 0 );
    }
    assert( MtxQueue_Find( &first ) != NULL && MtxQueue_Find( &first )->waiters.base.head == &threads[ 1 ].waitNode &&
            threads[ 0 ].priority == 1U );
    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &first );
        assert( 0 );
    }
    assert( MtxQueue_Find( &first ) != NULL && MtxQueue_Find( &first )->waiters.base.head == &threads[ 1 ].waitNode &&
            MtxQueue_Find( &first )->waiters.base.tail == &threads[ 2 ].waitNode );
    assert( threads[ 0 ].priority == 0U );
    mutexYieldMode = 2U;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 2 ] && MtxQueue_Find( &first ) != NULL &&
            MtxQueue_Find( &first )->waiters.base.head == &threads[ 1 ].waitNode );
    assert( ExeThread == &threads[ 2 ] && threads[ 0 ].priority == 3U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 1 ] && MtxQueue_Find( &first ) == NULL );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 1 ] );
    assert( MutexUnlock( &first ) == KERNEL_OK && first.owner == NULL );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 3U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    threads[ 1 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 1 ] );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( MutexLock( &first ) == KERNEL_OK );
    threads[ 1 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 1 ] );
    KernelSchedule( &frame );
    mutexYieldMode = 1U;
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &first );
        assert( 0 );
    }
    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    Kernel_RotateThread( &threads[ 0 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 2 ] );
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &first );
        assert( 0 );
    }
    mutexYieldMode = 2U;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( ExeThread == &threads[ 1 ] && first.owner == &threads[ 1 ] );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 2 ] );
    threads[ 1 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 1 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 2 ] );
    assert( MutexUnlock( &first ) == KERNEL_OK && first.owner == NULL );
    mutexYieldMode = 0U;
    return 0;
}
