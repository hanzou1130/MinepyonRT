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
#include    "MCAL.h"
#include    "CGC.h"
#include    "STBC.h"
#include    "Kernel.h"
#include    "Kernel_Internal.h"
#include    "LED17.h"
#include    "OSTM.h"
#include    "RIIC.h"
#include    "RLIN3.h"
#include    "TAUJ.h"
#include    "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define STACK_WORDS     512U
#define FRAME_WORDS     36U
#define IDLE_PRIORITY   255U
#define MAX_SLEEP_TICKS 0x7FFFFFFFUL
#define LED_SLICE_COUNT 100ULL
#define TIMER_COMPARE   59999UL


/*-------------------------------------------------------------------------------------------------
    ThreadQueue
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    TCB * head;
    TCB * tail;
} ThreadQueue;

/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static TCB              threads [ KERNEL_MAX_THREADS ];
static TCB              idleThread;
static TCB              bootThread;
static ThreadQueue      RdyQueue[ KERNEL_PRIORITY_LEVELS ];
static uint64           stacks  [ KERNEL_MAX_THREADS + 1U ][ STACK_WORDS / 2U ];
static uint8            threadCount;
static TCB * volatile   ExeThread;
static volatile uint8   running;
static volatile uint32  tickCount;
static TAUJ             ledTimer;
static uint8            ledTimerActive;

/*-------------------------------------------------------------------------------------------------
    Kernel_API
-------------------------------------------------------------------------------------------------*/
static void     Kernel_RemoveExeThread( void );

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalExeThread
-------------------------------------------------------------------------------------------------*/
TCB * Kernel_InternalExeThread( void )
{
    return ExeThread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalIdleThread
-------------------------------------------------------------------------------------------------*/
TCB * Kernel_InternalIdleThread( void )
{
    return &idleThread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalBootThread
-------------------------------------------------------------------------------------------------*/
TCB * Kernel_InternalBootThread( void )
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
    Kernel_IsThreadContext
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsThreadContext( void )
{
    uint32 psw = Kernel_ArchLock( );
    uint8 result = ( uint8 )( running != 0U && ExeThread != NULL &&
                               ExeThread != & idleThread && ( psw & 0x20U ) == 0U );

    Kernel_ArchUnlock( psw );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_StopLedTimer
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_StopLedTimer( void )
{
    uint32 psw;
    TAUJ_Result result;

    if ( Kernel_IsThreadContext( ) == 0U )
    {
        KernelFail( );
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock( );
    if ( ledTimerActive == 0U )
    {
        Kernel_ArchUnlock( psw );
        KernelFail( );
        return KERNEL_INVALID;
    }
    ledTimerActive = 0U;
    result = TAUJ_Stop( & ledTimer );
    Kernel_ArchUnlock( psw );
    if ( result != TAUJ_RESULT_OK )
    {
        KernelFail( );
        return KERNEL_TIMER_ERROR;
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ResumeLedTimer
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ResumeLedTimer( void )
{
    uint32 psw;
    TAUJ_Result result;

    if ( Kernel_IsThreadContext( ) == 0U )
    {
        KernelFail( );
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock( );
    if ( ledTimerActive != 0U )
    {
        Kernel_ArchUnlock( psw );
        KernelFail( );
        return KERNEL_INVALID;
    }
    result = TAUJ_Start( & ledTimer );
    if ( result == TAUJ_RESULT_OK )
    {
        ledTimerActive = 1U;
    }
    Kernel_ArchUnlock( psw );
    if ( result != TAUJ_RESULT_OK )
    {
        KernelFail( );
        return KERNEL_TIMER_ERROR;
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ThreadEntry
-------------------------------------------------------------------------------------------------*/
static void Kernel_ThreadEntry( Kernel_Thread entry )
{
    uint32 psw;

    entry( );
    psw = Kernel_ArchLock( );
    if ( ExeThread->ownedMutexes != NULL )
    {
        KernelFail( );
    }
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveExeThread( );
    Kernel_ArchUnlock( psw );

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
static void Kernel_SetupThread( TCB * thread, uint8 index, Kernel_Thread entry, uint8 priority )
{
    uint32 *frame;
    uint32  i;

    frame = ( uint32 * )( ( uintptr ) & stacks[ index ][ STACK_WORDS / 2U ] &
                         ~ ( uintptr )7U ) - FRAME_WORDS;
    for ( i = 0 ; i < FRAME_WORDS ; i++ )
    {
        frame[ i ] = 0U;
    }
    frame[  4 ] = ( uint32 )( uintptr )entry;
    frame[ 30 ] = ( uint32 )( uintptr )Kernel_ThreadEntry;
    Kernel_ArchInitFrame( frame );
    thread->frame      = frame;
    thread->sliceRemaining = KERNEL_TIME_SLICE_MS;
    thread->basePriority = priority;
    thread->priority   = priority;
    thread->state      = THREAD_READY;
    thread->waitNext = NULL;
    thread->waitingMutex = NULL;
    thread->waitingEvent = NULL;
    thread->waitResult = KERNEL_OK;
    thread->waitTimeoutEnabled = 0U;
    thread->ownedMutexes = NULL;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_PushThread
-------------------------------------------------------------------------------------------------*/
void Kernel_PushThread( TCB * thread )
{
    ThreadQueue *queue = & RdyQueue[ thread->priority ];

    if ( queue->head == NULL )
    {
        queue->head  = thread;
        thread->next = thread;
    }
    else
    {
        thread->next = queue->head;
        queue->tail->next = thread;
    }
    queue->tail = thread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_RemoveReadyThread
-------------------------------------------------------------------------------------------------*/
void Kernel_RemoveReadyThread( TCB * thread )
{
    ThreadQueue * queue = & RdyQueue[ thread->priority ];
    TCB * previous;

    if ( queue->head == queue->tail )
    {
        queue->head = NULL;
        queue->tail = NULL;
    }
    else if ( queue->head == thread )
    {
        queue->head = thread->next;
        queue->tail->next = queue->head;
    }
    else
    {
        previous = queue->head;
        while ( previous->next != thread )
        {
            previous = previous->next;
        }
        previous->next = thread->next;
        if ( queue->tail == thread )
        {
            queue->tail = previous;
        }
    }
    thread->next = NULL;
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
void Kernel_Constructor( Kernel_Event * event )
{
    uint8 priority;

    //  Thread
    threadCount     = 0U;
    ExeThread       = NULL;
    tickCount       = 0U;
    running         = 0U;
    ledTimerActive  = 0U;
    for ( priority = 0U ; priority < KERNEL_PRIORITY_LEVELS ; priority++ )
    {
        RdyQueue[ priority ].head = NULL;
        RdyQueue[ priority ].tail = NULL;
    }
    Kernel_EventInit( event );

    //  MCAL
    MCAL_Constructor( );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_CreateThread
-------------------------------------------------------------------------------------------------*/
static uint32 Kernel_CreateThread( Kernel_Thread entry, uint8 priority, uint8 deferred )
{
    TCB * thread;

    if ( ( priority >= KERNEL_PRIORITY_LEVELS ) || ( running != 0U ) )
    {
        return KERNEL_INVALID;
    }
    if ( threadCount >= KERNEL_MAX_THREADS )
    {
        return KERNEL_FULL;
    }
    thread = &threads[ threadCount ];
    Kernel_SetupThread  ( thread , threadCount , entry , priority );
    if ( deferred != 0U )
    {
        thread->state = THREAD_WAITING_STARTUP;
        thread->next = NULL;
    }
    else
    {
        Kernel_PushThread( thread );
    }
    threadCount++;

    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Create
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Create( Kernel_Thread entry, uint8 priority )
{
    return Kernel_CreateThread( entry, priority, 0U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_CreateDeferred
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_CreateDeferred( Kernel_Thread entry, uint8 priority )
{
    return Kernel_CreateThread( entry, priority, 1U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Dispatcher
-------------------------------------------------------------------------------------------------*/
TCB * Kernel_Dispatcher( void )
{
    uint8 priority;
    TCB * next = & idleThread;

    for ( priority = 0U; priority < KERNEL_PRIORITY_LEVELS; priority ++ )
    {
        if ( RdyQueue[ priority ].head != NULL )
        {
            next = RdyQueue[ priority ].head;
            break;
        }
    }
    return next;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ReleaseDeferred
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ReleaseDeferred( void )
{
    uint32 psw;
    uint8 i;

    psw = Kernel_ArchLock( );
    if ( running == 0U || ExeThread == NULL || ExeThread == & idleThread ||
         ( psw & 0x20U ) != 0U )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_INVALID;
    }
    for ( i = 0U; i < threadCount; i ++ )
    {
        if ( threads[ i ].state == THREAD_WAITING_STARTUP )
        {
            threads[ i ].state = THREAD_READY;
            Kernel_PushThread( & threads[ i ] );
        }
    }
    if ( Kernel_Dispatcher( ) != ExeThread )
    {
        Kernel_Yield( psw );
    }
    else
    {
        Kernel_ArchUnlock( psw );
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_RotateThread
-------------------------------------------------------------------------------------------------*/
static void Kernel_RotateThread( TCB * thread )
{
    ThreadQueue * queue = & RdyQueue[ thread->priority ];

    if ( queue->head != queue->tail )
    {
        queue->tail = queue->head;
        queue->head = queue->head->next;
    }
}

/*-------------------------------------------------------------------------------------------------
    KernelStart
-------------------------------------------------------------------------------------------------*/
uint32 KernelStart( void )
{
    uint32 psw;

    if ( ( threadCount == 0U ) || ( running != 0U ) ||
         ( bootThread.ownedMutexes != NULL ) || ( Kernel_Dispatcher( ) == & idleThread ) )
    {
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock( );
    Kernel_SetupThread( &idleThread, threadCount, Kernel_Idle, IDLE_PRIORITY );
    TAUJ_Constructor( & ledTimer );
    if ( TAUJ_Initialize( & ledTimer, ( uint64 )KERNEL_TIME_SLICE_MS * LED_SLICE_COUNT ) != TAUJ_RESULT_OK )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_TIMER_ERROR;
    }
    if ( LED17_Initialize( ) != LED17_RESULT_OK )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_LED_ERROR;
    }
    STBC_Wakeup( );
    if ( TAUJ_Start( & ledTimer ) != TAUJ_RESULT_OK )
    {
        TAUJ_Stop( & ledTimer );
        Kernel_ArchUnlock( psw );
        return KERNEL_TIMER_ERROR;
    }
    ledTimerActive = 1U;
    if ( OSTM0_Start( TIMER_COMPARE ) != OSTM_RESULT_OK )
    {
        TAUJ_Stop( & ledTimer );
        ledTimerActive = 0U;
        Kernel_ArchUnlock( psw );
        return KERNEL_TIMER_ERROR;
    }
    ExeThread = Kernel_Dispatcher( );
    running = 1U;
    Kernel_ArchStart( ExeThread->frame );
    return KERNEL_INVALID;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks )
{
    uint32  psw;
    TCB * thread;

    if ( ( ticks == 0U ) || ( ticks > MAX_SLEEP_TICKS ) || ( running == 0U ) )
    {
        return KERNEL_INVALID;
    }

    psw = Kernel_ArchLock( );
    if ( ( psw & 0x20U ) != 0U )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_INVALID;
    }

    thread = ExeThread;
    thread->wakeTick = tickCount + ticks;
    thread->state = THREAD_SLEEPING;
    Kernel_RemoveExeThread( );
    Kernel_Yield( psw );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Deepstop
-------------------------------------------------------------------------------------------------*/
void Kernel_Deepstop( struct RLIN3 *serial, struct RIIC *riic )
{
    uint32 psw;

    psw = Kernel_ArchLock( );
    if ( STBC_DeepstopPending( ) != 0U )
    {
        STBC_DisarmDeepstop( );
        Kernel_ArchUnlock( psw );
        return;
    }
    Kernel_ArchUnlock( psw );
    if ( RIIC_Stop( riic ) != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
    if ( RLIN3_Stop( serial ) != VDI_OK )
    {
        KernelFail( );
    }
    if ( RLIN3_PrepareDeepstop( serial ) != VDI_OK )
    {
        KernelFail( );
    }
    if ( Kernel_StopLedTimer( ) != KERNEL_OK )
    {
        KernelFail( );
    }
    psw = Kernel_ArchLock( );
    if ( STBC_DeepstopPending( ) != 0U )
    {
        STBC_DisarmDeepstop( );
        Kernel_ArchUnlock( psw );
        Kernel_Wakeup( serial, riic );
        return;
    }
    if ( OSTM0_Stop( ) != OSTM_RESULT_OK || CGC_PrepareDeepstop( ) == 0U )
    {
        KernelFail( );
    }
    if ( STBC_DeepstopPending( ) != 0U )
    {
        if ( CGC_CancelDeepstop( ) == 0U || OSTM0_Start( TIMER_COMPARE ) != OSTM_RESULT_OK )
        {
            KernelFail( );
        }
        STBC_DisarmDeepstop( );
        Kernel_ArchUnlock( psw );
        Kernel_Wakeup( serial, riic );
        return;
    }
    STBC_Deepstop( );
    KernelFail( );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wakeup
-------------------------------------------------------------------------------------------------*/
void    Kernel_Wakeup   ( struct RLIN3 *serial, struct RIIC *riic )
{
    if ( Kernel_ResumeLedTimer( ) != KERNEL_OK )
    {
        KernelFail( );
    }
    if ( RLIN3_Resume( serial ) != VDI_OK )
    {
        KernelFail( );
    }
    if ( RIIC_Resume( riic ) != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    event->waitersHead = NULL;
    event->waitersTail = NULL;
    event->signaled = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event * event )
{
    uint32 psw;

    psw = Kernel_ArchLock( );
    if ( event->waitersHead != NULL )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_INVALID;
    }
    event->signaled = 0U;
    Kernel_ArchUnlock( psw );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventRemoveWaiter
-------------------------------------------------------------------------------------------------*/
static void Kernel_EventRemoveWaiter( Kernel_Event * event, TCB * thread )
{
    TCB * previous = NULL;
    TCB * current = event->waitersHead;

    while ( current != NULL && current != thread )
    {
        previous = current;
        current = current->waitNext;
    }
    if ( current == NULL )
    {
        KernelFail( );
        return;
    }

    if ( previous == NULL )
    {
        event->waitersHead = current->waitNext;
    }
    else
    {
        previous->waitNext = current->waitNext;
    }
    if ( event->waitersTail == current )
    {
        event->waitersTail = previous;
    }
    current->waitNext = NULL;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeoutTicks )
{
    uint32 psw;
    TCB * thread;

    if ( timeoutTicks > MAX_SLEEP_TICKS || running == 0U )
    {
        return KERNEL_INVALID;
    }

    psw = Kernel_ArchLock( );
    thread = ExeThread;
    if ( ( psw & 0x20U ) != 0U || thread == NULL || thread == & idleThread )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_INVALID;
    }
    if ( event->signaled != 0U )
    {
        event->signaled = 0U;
        Kernel_ArchUnlock( psw );
        return KERNEL_OK;
    }

    thread->waitingEvent = event;
    thread->waitTimeoutEnabled = ( uint8 )( timeoutTicks != KERNEL_EVENT_WAIT_FOREVER );
    thread->wakeTick = tickCount + timeoutTicks;
    thread->waitResult = KERNEL_INVALID;
    thread->waitNext = NULL;
    thread->state = THREAD_WAITING_EVENT;
    if ( event->waitersTail == NULL )
    {
        event->waitersHead = thread;
    }
    else
    {
        event->waitersTail->waitNext = thread;
    }
    event->waitersTail = thread;
    Kernel_RemoveExeThread( );
    Kernel_Yield( psw );
    return thread->waitResult;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    uint32 psw;
    TCB * previous;
    TCB * current;
    TCB * best = NULL;
    TCB * bestPrevious = NULL;

    psw = Kernel_ArchLock( );
    previous = NULL;
    current = event->waitersHead;
    while ( current != NULL )
    {
        if ( best == NULL || current->priority < best->priority )
        {
            best = current;
            bestPrevious = previous;
        }
        previous = current;
        current = current->waitNext;
    }

    if ( best == NULL )
    {
        event->signaled = 1U;
    }
    else
    {
        if ( bestPrevious == NULL )
        {
            event->waitersHead = best->waitNext;
        }
        else
        {
            bestPrevious->waitNext = best->waitNext;
        }
        if ( event->waitersTail == best )
        {
            event->waitersTail = bestPrevious;
        }
        best->waitNext = NULL;
        best->waitingEvent = NULL;
        best->waitTimeoutEnabled = 0U;
        best->waitResult = KERNEL_OK;
        best->state = THREAD_READY;
        Kernel_PushThread( best );
    }
    Kernel_ArchUnlock( psw );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    uint32 psw;
    uint32 ticks;

    psw = Kernel_ArchLock( );
    ticks = tickCount;
    Kernel_ArchUnlock( psw );
    return ticks;
}

/*-------------------------------------------------------------------------------------------------
    KernelSchedule
-------------------------------------------------------------------------------------------------*/
uint32 * KernelSchedule( uint32 * frame )
{
    ExeThread->frame = frame;
    ExeThread->sliceRemaining = KERNEL_TIME_SLICE_MS;
    ExeThread = Kernel_Dispatcher( );
    return ExeThread->frame;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InterruptExit
-------------------------------------------------------------------------------------------------*/
uint32 * Kernel_InterruptExit( uint32 * frame )
{
    TCB * next;

    if ( running == 0U || ExeThread == NULL || frame == NULL )
    {
        return frame;
    }

    ExeThread->frame = frame;
    next = Kernel_Dispatcher( );
    if ( next->priority < ExeThread->priority )
    {
        ExeThread = next;
        return next->frame;
    }
    return frame;
}

/*-------------------------------------------------------------------------------------------------
    KernelTick
-------------------------------------------------------------------------------------------------*/
uint32 * KernelTick( uint32 * frame )
{
    TCB * thread;
    uint8 i;

    OSTM0_ClearInterrupt( );
    ExeThread->frame = frame;
    tickCount++;
    for ( i = 0U; i < threadCount; i ++ )
    {
        thread = & threads[ i ];
        if ( ( thread->state == THREAD_SLEEPING ) &&
            ( ( int32 )( tickCount - thread->wakeTick ) >= 0 ) )
        {
            thread->state = THREAD_READY;
            Kernel_PushThread( thread );
        }
        else if ( thread->state == THREAD_WAITING_EVENT &&
                  thread->waitTimeoutEnabled != 0U &&
                  ( ( int32 )( tickCount - thread->wakeTick ) >= 0 ) )
        {
            Kernel_EventRemoveWaiter( thread->waitingEvent, thread );
            thread->waitingEvent = NULL;
            thread->waitTimeoutEnabled = 0U;
            thread->waitResult = KERNEL_TIMEOUT;
            thread->state = THREAD_READY;
            Kernel_PushThread( thread );
        }
    }
    if ( ( ExeThread != & idleThread ) && ( ExeThread->state == THREAD_READY ) )
    {
        ExeThread->sliceRemaining --;
        if ( ExeThread->sliceRemaining == 0U )
        {
            ExeThread->sliceRemaining = KERNEL_TIME_SLICE_MS;
            Kernel_RotateThread( ExeThread );
        }
    }
    ExeThread = Kernel_Dispatcher( );

    return ExeThread->frame;
}

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void    KernelFail( void )
{
    Kernel_ArchLock( );
    if ( ledTimerActive != 0U )
    {
        ledTimerActive = 0U;
        TAUJ_Stop( & ledTimer );
    }
    while ( 1 ) ;
}

/*-------------------------------------------------------------------------------------------------
    KernelAbort
-------------------------------------------------------------------------------------------------*/
void    KernelAbort( void )
{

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