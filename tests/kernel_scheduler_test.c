#include <assert.h>
#include <setjmp.h>
#include <stddef.h>
#include "type.h"

#define KERNEL_TIME_SLICE_MS 1U
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MutexQueue.h"
#include "LED17.h"
#include "OSTM.h"
#include "TAUJ.h"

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
static OSTM_Result timerResult;
#include "../src/Kernel/Kernel.c"
#include "../src/Kernel/Mutex/MutexQueue.c"
#include "../src/Kernel/Mutex/Mutex.c"

#define currentThread ExeThread
#define Kernel_RemoveCurrentThread Kernel_RemoveExeThread
#define Kernel_EnqueueThread Kernel_PushThread

static TCB * selectedOnYield;
static LED17_Result ledResult;
static uint32 ledInitializations;
static TAUJ_Result taujResult;
static uint32 taujStarts;
static uint32 taujStops;

/*-------------------------------------------------------------------------------------------------
    MCAL_Constructor
-------------------------------------------------------------------------------------------------*/
void MCAL_Constructor( void )
{
}

/*-------------------------------------------------------------------------------------------------
    LED17_Initialize
-------------------------------------------------------------------------------------------------*/
LED17_Result LED17_Initialize( void )
{
    ledInitializations ++;
    return ledResult;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ * this )
{
    this->initialized = 0U;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Initialize( TAUJ * this, uint64 periodMs )
{
    ( void )this;
    ( void )periodMs;
    return taujResult;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Start( TAUJ * this )
{
    ( void )this;
    taujStarts ++;
    return TAUJ_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Stop( TAUJ * this )
{
    ( void )this;
    taujStops ++;
    return TAUJ_RESULT_OK;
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
    Kernel_ArchLock
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchLock( void )
{
    mockLocked = 1U;
    return testPsw;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchUnlock
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchUnlock( uint32 psw )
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
        Kernel_Mutex * waiting = blocked->waitingMutex;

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
OSTM_Result OSTM0_Start( uint32 compare )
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
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    uint32 frame;
    uint32 * tickFrame;
    uint8 i;
    Kernel_Mutex first = KERNEL_MUTEX_INITIALIZER;
    Kernel_Mutex second = KERNEL_MUTEX_INITIALIZER;

    constructorEvent.waitersHead = &threads[ 0 ];
    constructorEvent.waitersTail = &threads[ 1 ];
    constructorEvent.signaled = 1U;
    Kernel_Constructor( &constructorEvent );
    assert( constructorEvent.waitersHead == NULL );
    assert( constructorEvent.waitersTail == NULL );
    assert( constructorEvent.signaled == 0U );
    assert( Kernel_IsThreadContext( ) == 0U );
    assert( Kernel_Create( TestThread, 4U ) == KERNEL_INVALID );
    assert( Kernel_Create( TestThread, 255U ) == KERNEL_INVALID );
    for ( i = 0U; i < KERNEL_PRIORITY_LEVELS; i ++ )
    {
        assert( Kernel_Create( TestThread, ( uint8 )( 3U - i ) ) == KERNEL_OK );
    }
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( Kernel_IsThreadContext( ) != 0U );
    testPsw = 0x20U;
    assert( Kernel_IsThreadContext( ) == 0U );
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
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    exitOnUnlock = 1U;
    if ( setjmp( exitJump ) == 0 )
    {
        Kernel_ThreadEntry( TestThread );
        assert( 0 );
    }
    exitOnUnlock = 0U;
    assert( threads[ 0 ].state == THREAD_FINISHED );
    assert( RdyQueue[ 1 ].head == &threads[ 1 ] && RdyQueue[ 1 ].tail == &threads[ 1 ] );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 1 ] );
    interruptClears = 0U;

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_GetTicks( ) == 0U );
    assert( Kernel_Create( TestThread, 2U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    testPsw = 0x1234U;
    timerResult = OSTM_RESULT_TIMEOUT;
    assert( KernelStart( ) == KERNEL_TIMER_ERROR );
    assert( timerCompare == 59999UL );
    assert( unlockedPsw == testPsw );
    assert( running == 0U );
    assert( ExeThread == NULL );
    assert( RdyQueue[ 2 ].head == &threads[ 0 ] && RdyQueue[ 2 ].tail == &threads[ 0 ] );
    assert( RdyQueue[ 1 ].head == &threads[ 1 ] && RdyQueue[ 1 ].tail == &threads[ 1 ] );
    testPsw = 0U;
    assert( Kernel_Create( TestThread, 2U ) == KERNEL_OK );
    assert( threads[ 0 ].next == &threads[ 2 ] && threads[ 2 ].next == &threads[ 0 ] );
    timerResult = OSTM_RESULT_OK;
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 1 ] && running == 1U );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 2 ] );

    threads[ 2 ].state = THREAD_SLEEPING;
    threads[ 2 ].wakeTick = 3U;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 0 ] );
    assert( RdyQueue[ 1 ].head == &threads[ 0 ] && RdyQueue[ 1 ].tail == &threads[ 1 ] );
    assert( threads[ 0 ].sliceRemaining == 1U );
    tickFrame = KernelTick( & frame );
    assert( RdyQueue[ 1 ].head == &threads[ 1 ] );
    assert( ExeThread == &threads[ 1 ] );
    assert( tickFrame == threads[ 1 ].frame );
    tickFrame = KernelTick( & frame );
    assert( ExeThread == &threads[ 0 ] );
    assert( tickFrame == threads[ 0 ].frame );
    tickFrame = KernelTick( & frame );
    assert( ExeThread == &threads[ 2 ] );
    assert( tickFrame == threads[ 2 ].frame );
    assert( Kernel_GetTicks( ) == 3U );

    ExeThread = RdyQueue[ 1 ].head;
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    ExeThread = RdyQueue[ 1 ].head;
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
        assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    }
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_FULL );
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
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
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
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( KernelSleep( 1U ) == KERNEL_OK );
    assert( selectedOnYield == &threads[ 1 ] && ExeThread == &threads[ 0 ] );
    assert( RdyQueue[ 1 ].head == &threads[ 0 ] && RdyQueue[ 1 ].tail == &threads[ 1 ] );
    assert( threads[ 0 ].next == &threads[ 1 ] && threads[ 1 ].next == &threads[ 0 ] );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( KernelSleep( 1U ) == KERNEL_OK );
    assert( selectedOnYield == &idleThread );
    assert( ExeThread == &threads[ 0 ] && tickCount == 1U );

    Kernel_Constructor( & constructorEvent );
    {
        Kernel_Event event;

        Kernel_EventInit( &event );
        assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
        assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
        assert( KernelStart( ) == KERNEL_INVALID );
        signalEventOnYield = &event;
        assert( Kernel_EventWait( &event, 10U ) == KERNEL_OK );
        assert( signalEventOnYield == NULL && event.waitersHead == NULL );
        assert( ExeThread == &threads[ 1 ] && threads[ 0 ].state == THREAD_READY );
        assert( Kernel_EventSignalFromISR( &event ) == KERNEL_OK );
        assert( Kernel_EventWait( &event, KERNEL_EVENT_WAIT_FOREVER ) == KERNEL_OK );
        assert( event.signaled == 0U );
        assert( Kernel_EventWait( &event, 1U ) == KERNEL_TIMEOUT );
        assert( event.waitersHead == NULL && event.waitersTail == NULL );
        assert( ExeThread == &threads[ 1 ] );
    }

    Kernel_Constructor( & constructorEvent );
    ledInitializations = 0U;
    taujStarts = 0U;
    taujStops = 0U;
    taujResult = TAUJ_RESULT_ERROR;
    timerCompare = 0U;
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_TIMER_ERROR );
    assert( running == 0U && timerCompare == 0U && ledInitializations == 0U );
    taujResult = TAUJ_RESULT_OK;
    Kernel_Constructor( & constructorEvent );
    ledResult = LED17_RESULT_ERROR;
    timerCompare = 0U;
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_LED_ERROR );
    assert( running == 0U && timerCompare == 0U && ledInitializations == 1U );
    ledResult = LED17_RESULT_OK;
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ledInitializations == 2U && taujStarts == 1U && taujStops == 0U );
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &idleThread );
    KernelTick( &frame );
    assert( taujStarts == 1U && taujStops == 0U && ExeThread == &idleThread );

    Kernel_Constructor( & constructorEvent );
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( MutexLock( &first ) == KERNEL_INVALID );
    assert( Kernel_Create( TestThread, 3U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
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
    assert( threads[ 1 ].state == THREAD_WAITING_MUTEX && second.waitQueue.head == &threads[ 1 ] );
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
    assert( threads[ 2 ].state == THREAD_WAITING_MUTEX && first.waitQueue.head == &threads[ 2 ] );

    mutexYieldMode = 2U;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( ExeThread == &threads[ 1 ] && second.owner == &threads[ 1 ] );
    assert( threads[ 0 ].priority == 3U && threads[ 1 ].priority == 0U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( ExeThread == &threads[ 2 ] && first.owner == &threads[ 2 ] );
    assert( threads[ 1 ].priority == 1U && threads[ 2 ].priority == 0U );
    assert( MutexUnlock( &second ) == KERNEL_INVALID );
    assert( MutexUnlock( &first ) == KERNEL_OK && first.owner == NULL );
    assert( first.waitQueue.head == NULL && first.waitQueue.tail == NULL );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 1 ] );
    assert( MutexUnlock( &second ) == KERNEL_OK && second.owner == NULL );
    assert( threads[ 1 ].ownedMutexes == NULL && threads[ 0 ].ownedMutexes == NULL );

    assert( MutexLock( &first ) == KERNEL_OK );
    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 2 ] );
    mutexYieldMode = 3U;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 2 ] && ExeThread == &threads[ 2 ] );
    assert( MutexUnlock( &first ) == KERNEL_OK );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_Create( TestThread, 3U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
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
    assert( first.waitQueue.head == &threads[ 1 ] && threads[ 0 ].priority == 1U );
    threads[ 2 ].state = THREAD_READY;
    Kernel_EnqueueThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    if ( setjmp( mutexYieldJump ) == 0 )
    {
        MutexLock( &first );
        assert( 0 );
    }
    assert( first.waitQueue.head == &threads[ 1 ] && first.waitQueue.tail == &threads[ 2 ] );
    assert( threads[ 0 ].priority == 0U );
    mutexYieldMode = 2U;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 2 ] && first.waitQueue.head == &threads[ 1 ] );
    assert( ExeThread == &threads[ 2 ] && threads[ 0 ].priority == 3U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &threads[ 1 ] && first.waitQueue.head == NULL && first.waitQueue.tail == NULL );
    threads[ 2 ].state = THREAD_SLEEPING;
    Kernel_RemoveReadyThread( &threads[ 2 ] );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 1 ] );
    assert( MutexUnlock( &first ) == KERNEL_OK && first.owner == NULL );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_Create( TestThread, 3U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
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
