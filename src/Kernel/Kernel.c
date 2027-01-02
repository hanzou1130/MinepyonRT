/*-------------------------------------------------------------------------------------------------
    LAYER   :   KERNEL
    FILE    :   Kernel.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Realtime Kernel
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "Queue.h"
#include    "MCAL.h"
#include    "CGC.h"
#include    "STBC.h"
#include    "Kernel.h"
#include    "Kernel_Internal.h"
#include    "MtxQueue.h"
#include    "Mutex.h"
#include    "Debug.h"
#include    "LCD.h"
#include    "ThreadA.h"
#include    "ThreadADC.h"
#include    "ThreadINT.h"
#include    "ThreadENC.h"
#include    "Profiler.h"
#include    "OSTM.h"
#include    "RIIC.h"
#include    "RLIN3.h"
#include    "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define STACK_SIZE      256
#define FRAME_WORDS     36U
#define IDLE_PRIORITY   255U
#define MAX_SLEEP_TICKS 0x7FFFFFFFUL
#define TIMER_COMPARE   59999UL


/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static TCB              threads [ KERNEL_MAX_THREADS ];
TCB                     idleThread;
static TCB              bootThread;
static Queue            RdyQueue[ KERNEL_PRIORITY_LEVELS ];
MtxQueueEntry           MtxQueue[ KERNEL_MAX_THREADS ];
static uint64           stacks  [ KERNEL_MAX_THREADS + 1U ][ STACK_SIZE ];
static uint8            threadCount;
TCB *volatile ExeThread;
static volatile uint8   running;
static volatile uint32  tickCount;
static Profiler     kernelProfiler;
static Mutex        spinMutex;
static RLIN3 *kernelSerial;
static RIIC *kernelLcdBus;

/*-------------------------------------------------------------------------------------------------
    Kernel_API
-------------------------------------------------------------------------------------------------*/
static void     Kernel_RemoveExeThread( void );

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalBootThread
-------------------------------------------------------------------------------------------------*/
TCB *Kernel_InternalBootThread( void )
{
    return &bootThread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalRunning
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_InternalRunning( void )
{
    return running;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsRunning
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsRunning( void )
{
    return running;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsThreadContext
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsThreadContext( void )
{
    uint32 psw = Kernel_DI( );
    uint8 result = ( uint8 )( ( running != 0U )
                              && ( ExeThread != NULL )
                              && ( ExeThread != &idleThread )
                              && ( Kernel_WereInterruptsDisabled( psw ) == 0U ) );

    Kernel_EI( );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ThreadEntry
-------------------------------------------------------------------------------------------------*/
static void Kernel_ThreadEntry( Thread entry )
{
    entry( );
    Kernel_DI( );
    if ( MtxQueue_OwnedCount( ExeThread ) != 0U )
    {
        Kernel_Fail( );
    }
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveExeThread( );
    Kernel_EI( );

    while ( 1 )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Idle
-------------------------------------------------------------------------------------------------*/
static void Kernel_Idle( void )
{
    while ( 1 )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_SetupThread
-------------------------------------------------------------------------------------------------*/
static void Kernel_SetupThread( TCB *thread, uint8 index, Thread entry, uint8 priority )
{
    uint32 *frame;
    uint32  i;

    frame = ( uint32 * )( ( uintptr ) &stacks[ index ][ STACK_SIZE ] &
                         ~ ( uintptr )7U ) - FRAME_WORDS;
    for ( i = 0 ; i < FRAME_WORDS ; i++ )
    {
        frame[ i ] = 0U;
    }
    frame[  4 ] = ( uint32 )( uintptr )entry;
    frame[ 30 ] = ( uint32 )( uintptr )Kernel_ThreadEntry;
    Kernel_ArchInitFrame( frame );
    thread->frame           = frame;
    thread->sliceRemaining  = KERNEL_TIME_SLICE_MS;
    thread->basePriority    = priority;
    thread->priority        = priority;
    thread->state           = THREAD_READY;
    QueueNode_Constructor( &thread->readyNode , thread );
    QueueNode_Constructor( &thread->waitNode , thread );
    thread->waitingEvent    = NULL;
    thread->waitResult      = KERNEL_OK;
    thread->waitTimeoutEnabled = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_PushThread
-------------------------------------------------------------------------------------------------*/
void    Kernel_PushThread( TCB *thread )
{
    Queue_Push( &RdyQueue[ thread->priority ] , &thread->readyNode );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_RemoveReadyThread
-------------------------------------------------------------------------------------------------*/
void Kernel_RemoveReadyThread( TCB *thread )
{
    Queue_Remove( &RdyQueue[ thread->priority ] , &thread->readyNode );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_RemoveExeThread
-------------------------------------------------------------------------------------------------*/
static void Kernel_RemoveExeThread( void )
{
    Kernel_RemoveReadyThread( ExeThread );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Constructor
-------------------------------------------------------------------------------------------------*/
void Kernel_Constructor( Kernel_Event *event )
{
    uint8 priority;

    //  Thread
    threadCount     = 0U;
    ExeThread       = NULL;
    tickCount       = 0U;
    running         = 0U;
    Kernel_InterruptReset( );
    if ( MutexKernel_Install( ) != MUTEX_OK )
    {
        Kernel_Fail( );
        return;
    }
    Profiler_Constructor( &kernelProfiler );
    Mutex_Constructor( &spinMutex );
    for ( priority = 0U ; priority < KERNEL_PRIORITY_LEVELS ; priority++ )
    {
        Queue_Constructor( &RdyQueue[ priority ] );
    }
    Kernel_EventInit( event );

    //  MCAL
    MCAL_Constructor( );
    Debug_ConfigureApplication( );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Constructor
-------------------------------------------------------------------------------------------------*/
void Kernel_Destructor  ( void )
{
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Configure
-------------------------------------------------------------------------------------------------*/
void Kernel_Configure( RLIN3 *serial, Debug *debug, RIIC *lcdBus, LCD *lcd,
                       void ( *transmit )( const char *text ), Thread deepstop )
{
    kernelSerial = serial;
    kernelLcdBus = lcdBus;
    RLIN3_Constructor( serial, UNIT0 );
    Debug_Constructor( debug, &serial->vdi );
    Kernel_DebugConfigure( debug );
    RIIC_Constructor( lcdBus, UNIT1 );
    LCD_Constructor( lcd, lcdBus, LCD_ADDRESS );
    MCAL_Wakeup( );
    if ( LCD_Initialize( lcd ) != RIIC_RESULT_OK )
    {
        Kernel_Fail( );
    }
    ThreadA_Configure( transmit, lcd );
    ThreadADC_Configure( lcd );
    ThreadENC_Configure( lcd );
    ThreadINT_Configure( lcd, deepstop );
    Profiler_Configure( &kernelProfiler , transmit , ThreadENC_Report );
    if ( Kernel_CreateThread( Kernel_Debug, 1U, "Kernel_Debug" ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
    if ( Kernel_CreateThread( Profiler_Run, 1U, "Profiler_Run" ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_CreateThread
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_CreateThread( Thread entry, uint8 priority, const char *name )
{
    TCB *thread;

    if ( ( priority >= KERNEL_PRIORITY_LEVELS )
         || ( running != 0U ) )
    {
        return KERNEL_INVALID;
    }
    if ( threadCount >= KERNEL_MAX_THREADS )
    {
        return KERNEL_FULL;
    }
    thread = &threads[ threadCount ];
    Kernel_SetupThread  ( thread , threadCount , entry , priority );
    thread->name = name;
    Kernel_PushThread( thread );
    threadCount++;

    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Dispatcher
-------------------------------------------------------------------------------------------------*/
TCB *Kernel_Dispatcher( void )
{
    uint8 priority;
    TCB *next = &idleThread;
    QueueNode *node;

    for ( priority = 0U ; priority < KERNEL_PRIORITY_LEVELS ; priority ++ )
    {
        node = Queue_Head( &RdyQueue[ priority ] );
        if ( node != NULL )
        {
            next = node->value;
            break;
        }
    }
    return next;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_RotateThread
-------------------------------------------------------------------------------------------------*/
static void Kernel_RotateThread( TCB *thread )
{
    Queue_Rotate( &RdyQueue[ thread->priority ] );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Start
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Start( void )
{
    uint32 result;

    if ( ( threadCount == 0U )
         || ( running != 0U )
         || ( MtxQueue_OwnedCount( &bootThread ) != 0U )
         || ( Kernel_Dispatcher( ) == &idleThread ) )
    {
        return KERNEL_INVALID;
    }
    LCD_Cprintf ( Debug_GetDisplay( ) , 0  , 0 , "MinepyonRT" );

    Kernel_DI( );
    //  IdleThread
    Kernel_SetupThread( &idleThread, threadCount, Kernel_Idle, IDLE_PRIORITY );
    result = Profiler_Initialize( &kernelProfiler, threads, threadCount );
    if ( result != KERNEL_OK )
    {
        Kernel_EI( );
        return result;
    }

    //  Kerenl Profiler Start
    Profiler_Start( &kernelProfiler );
    if ( OSTM0_Start( TIMER_COMPARE ) != OSTM_RESULT_OK )
    {
        Profiler_Destructor( &kernelProfiler );
        Kernel_EI( );
        return KERNEL_TIMER_ERROR;
    }

    ExeThread = Kernel_Dispatcher( );
    running = 1U;
    Kernel_InterruptPrepareSwitch( );
    Kernel_ArchStart( ExeThread->frame );
    return KERNEL_INVALID;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Spinlock
-------------------------------------------------------------------------------------------------*/
void Kernel_Spinlock( uint32 us )
{
    if ( ( us == 0U )
         || ( us > KERNEL_SPIN_MAX_US ) )
    {
        Kernel_Fail( );
    }
    if ( MutexLock( &spinMutex ) != MUTEX_OK )
    {
        Kernel_Fail( );
    }
    if ( Profiler_WaitUs( &kernelProfiler, us ) == 0U )
    {
        Kernel_Fail( );
    }
    if ( MutexUnlock( &spinMutex ) != MUTEX_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks )
{
    uint32  psw;
    TCB *thread;

    if ( ( ticks == 0U )
         || ( ticks > MAX_SLEEP_TICKS )
         || ( running == 0U ) )
    {
        return KERNEL_INVALID;
    }

    psw = Kernel_DI( );
    //  割込み禁止区間でのWaitを禁止する処理
    if ( Kernel_WereInterruptsDisabled( psw ) != 0U )
    {
        Kernel_EI( );
        return KERNEL_INVALID;
    }

    thread = ExeThread;
    thread->wakeTick = tickCount + ticks;
    thread->state = THREAD_SLEEPING;
    Kernel_RemoveExeThread( );
    Kernel_Yield( );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Yield
-------------------------------------------------------------------------------------------------*/
void Kernel_Yield( void )
{
    uint32 psw = Kernel_InterruptPrepareSwitch( );

    Kernel_ArchYield( psw );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Deepstop
-------------------------------------------------------------------------------------------------*/
void Kernel_Deepstop( void )
{
    Kernel_DI( );
    if ( STBC_DeepstopPending( ) != 0U )
    {
        STBC_DisarmDeepstop( );
        Kernel_EI( );
        return;
    }
    Kernel_EI( );
    RIIC_Stop( kernelLcdBus );
    RLIN3_Stop( kernelSerial );
    if ( RLIN3_PrepareDeepstop( kernelSerial ) != VDI_OK )
    {
        Kernel_Fail( );
    }
    Profiler_Stop( &kernelProfiler );
    Kernel_DI( );
    if ( STBC_DeepstopPending( ) != 0U )
    {
        STBC_DisarmDeepstop( );
        Kernel_EI( );
        Kernel_Wakeup( );
        return;
    }
    if ( ( OSTM0_Stop( ) != OSTM_RESULT_OK )
         || ( CGC_PrepareDeepstop( ) == 0U ) )
    {
        Kernel_Fail( );
    }
    if ( STBC_DeepstopPending( ) != 0U )
    {
        if ( ( CGC_CancelDeepstop( ) == 0U )
             || ( OSTM0_Start( TIMER_COMPARE ) != OSTM_RESULT_OK ) )
        {
            Kernel_Fail( );
        }
        STBC_DisarmDeepstop( );
        Kernel_EI( );
        Kernel_Wakeup( );
        return;
    }
    MCAL_Deepstop( );
    Kernel_Fail( );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wakeup
-------------------------------------------------------------------------------------------------*/
void    Kernel_Wakeup   ( void )
{
    Profiler_Wakeup ( &kernelProfiler );
    RLIN3_Wakeup    ( kernelSerial );
    RIIC_Wakeup     ( kernelLcdBus );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void    Kernel_EventInit( Kernel_Event *event )
{
    Queue_Constructor( &event->waiters );
    event->signaled     = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event *event )
{
    Kernel_DI( );
    if ( Queue_Head( &event->waiters ) != NULL )
    {
        Kernel_EI( );
        return KERNEL_INVALID;
    }
    event->signaled = 0U;
    Kernel_EI( );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventRemoveWaiter
-------------------------------------------------------------------------------------------------*/
static void Kernel_EventRemoveWaiter( Kernel_Event *event, TCB *thread )
{
    QueueNode *current = Queue_Head( &event->waiters );

    while ( ( current != NULL )
         && ( current != &thread->waitNode ) )
    {
        current = current->next;
    }
    if ( current == NULL )
    {
        Kernel_Fail( );
        return;
    }

    Queue_Remove( &event->waiters , current );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event *event, uint32 timeoutTicks )
{
    uint32 psw;
    TCB *thread;

    if ( ( timeoutTicks > MAX_SLEEP_TICKS )
         || ( running == 0U ) )
    {
        return KERNEL_INVALID;
    }

    psw = Kernel_DI( );
    thread = ExeThread;
    if ( ( Kernel_WereInterruptsDisabled( psw ) != 0U )
         || ( thread == NULL )
         || ( thread == &idleThread ) )
    {
        Kernel_EI( );
        return KERNEL_INVALID;
    }
    if ( event->signaled != 0U )
    {
        event->signaled = 0U;
        Kernel_EI( );
        return KERNEL_OK;
    }

    thread->waitingEvent = event;
    thread->waitTimeoutEnabled = ( uint8 )( timeoutTicks != KERNEL_EVENT_WAIT_FOREVER );
    thread->wakeTick = tickCount + timeoutTicks;
    thread->waitResult = KERNEL_INVALID;
    thread->state = THREAD_WAITING_EVENT;
    Queue_Push( &event->waiters , &thread->waitNode );
    Kernel_RemoveExeThread( );
    Kernel_Yield( );
    return thread->waitResult;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event *event )
{
    TCB *current;
    TCB *best = NULL;
    QueueNode *node;

    Kernel_DI( );
    node = Queue_Head( &event->waiters );
    while ( node != NULL )
    {
        current = node->value;
        if ( ( best == NULL )
             || ( current->priority < best->priority ) )
        {
            best = current;
        }
        node = node->next;
    }

    if ( best == NULL )
    {
        event->signaled = 1U;
    }
    else
    {
        Queue_Remove( &event->waiters , &best->waitNode );
        best->waitingEvent = NULL;
        best->waitTimeoutEnabled = 0U;
        best->waitResult = KERNEL_OK;
        best->state = THREAD_READY;
        Kernel_PushThread( best );
    }
    Kernel_EI( );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    uint32 ticks;

    Kernel_DI( );
    ticks = tickCount;
    Kernel_EI( );
    return ticks;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Schedule
-------------------------------------------------------------------------------------------------*/
uint32 *Kernel_Schedule( uint32 *frame )
{
    Profiler_Account( &kernelProfiler, ExeThread == &idleThread ? PROFILER_IDLE_INDEX :
                      ( uint8 )( ExeThread - threads ) );
    ExeThread->frame = frame;
    ExeThread->sliceRemaining = KERNEL_TIME_SLICE_MS;
    ExeThread = Kernel_Dispatcher( );
    return ExeThread->frame;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InterruptExit
-------------------------------------------------------------------------------------------------*/
uint32 *Kernel_InterruptExit( uint32 *frame )
{
    TCB *next;

    if ( ( running == 0U )
         || ( ExeThread == NULL )
         || ( frame == NULL ) )
    {
        return frame;
    }

    ExeThread->frame = frame;
    next = Kernel_Dispatcher( );
    if ( next->priority < ExeThread->priority )
    {
        Profiler_Account( &kernelProfiler, ExeThread == &idleThread ? PROFILER_IDLE_INDEX :
                          ( uint8 )( ExeThread - threads ) );
        ExeThread = next;
        return next->frame;
    }
    return frame;
}

/*-------------------------------------------------------------------------------------------------
    KernelTick
-------------------------------------------------------------------------------------------------*/
uint32 *KernelTick( uint32 *frame )
{
    TCB *thread;
    uint8 i;

    OSTM0_ClearInterrupt( );
    ExeThread->frame = frame;
    tickCount++;
    for ( i = 0U ; i < threadCount ; i ++ )
    {
        thread = &threads[ i ];
        if ( ( thread->state == THREAD_SLEEPING )
             && ( ( int32 )( tickCount - thread->wakeTick ) >= 0 ) )
        {
            thread->state = THREAD_READY;
            Kernel_PushThread( thread );
        }
        else if ( ( thread->state == THREAD_WAITING_EVENT )
                  && ( thread->waitTimeoutEnabled != 0U )
                  && ( ( int32 )( tickCount - thread->wakeTick ) >= 0 ) )
        {
            Kernel_EventRemoveWaiter( thread->waitingEvent, thread );
            thread->waitingEvent = NULL;
            thread->waitTimeoutEnabled = 0U;
            thread->waitResult = KERNEL_TIMEOUT;
            thread->state = THREAD_READY;
            Kernel_PushThread( thread );
        }
    }
    if ( ( ExeThread != &idleThread )
         && ( ExeThread->state == THREAD_READY ) )
    {
        ExeThread->sliceRemaining --;
        if ( ExeThread->sliceRemaining == 0U )
        {
            ExeThread->sliceRemaining = KERNEL_TIME_SLICE_MS;
            Kernel_RotateThread( ExeThread );
        }
    }
    Profiler_Account( &kernelProfiler, ExeThread == &idleThread ? PROFILER_IDLE_INDEX :
                      ( uint8 )( ExeThread - threads ) );
    ExeThread = Kernel_Dispatcher( );

    return ExeThread->frame;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void    Kernel_Fail( void )
{
    Kernel_ArchDisable( );
    Profiler_Destructor( &kernelProfiler );
    while ( 1 ) ;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Abort
-------------------------------------------------------------------------------------------------*/
void    Kernel_Abort( void )
{
    while ( 1 ) ;
}

/*-------------------------------------------------------------------------------------------------
    TrapHandler
-------------------------------------------------------------------------------------------------*/
void TrapHandler( void )
{
    for ( ; ; )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    TrapHandler_EI
-------------------------------------------------------------------------------------------------*/
void TrapHandler_EI( void )
{
    for ( ; ; )
    {
    }
}