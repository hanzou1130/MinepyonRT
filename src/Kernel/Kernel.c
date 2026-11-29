/*-------------------------------------------------------------------------------------------------
    LAYER   :   KERNEL
    FILE    :   Kernel.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview: 
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "Kernel.h"
#include    "OSTM.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define STACK_WORDS     512U
#define FRAME_WORDS     36U
#define IDLE_PRIORITY   255U
#define MAX_SLEEP_TICKS 0x7FFFFFFFUL

#define TIMER_COMPARE   59999UL

#if KERNEL_MAX_THREADS != 4U
#error "The static thread storage requires KERNEL_MAX_THREADS to be 4"
#endif

/*-------------------------------------------------------------------------------------------------
    ThreadState
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    THREAD_READY    ,
    THREAD_SLEEPING ,
    THREAD_FINISHED
} ThreadState;

/*-------------------------------------------------------------------------------------------------
    ThreadControl
-------------------------------------------------------------------------------------------------*/
typedef struct ThreadControl
{
    uint32 * frame;
    uint32   wakeTick;
    uint8    priority;
    volatile ThreadState state;
    struct ThreadControl * next;
} ThreadControl;

/*-------------------------------------------------------------------------------------------------
    ThreadQueue
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    ThreadControl * head;
    ThreadControl * tail;
} ThreadQueue;

/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static ThreadControl    thread0;
static ThreadControl    thread1;
static ThreadControl    thread2;
static ThreadControl    thread3;
static ThreadControl    idleThread;
static ThreadControl *  freeThreads;
static ThreadQueue      threadQueue;
static uint64           stacks  [ KERNEL_MAX_THREADS + 1U ][ STACK_WORDS / 2U ];
static uint8            threadCount;
static ThreadControl * volatile currentThread;
static volatile uint8   running;
static uint32           tickCount;

/*-------------------------------------------------------------------------------------------------
    extern
-------------------------------------------------------------------------------------------------*/
extern void     Kernel_ArchInitFrame( uint32 * frame );
extern void     Kernel_ArchStart    ( uint32 * frame );
extern uint32   Kernel_ArchLock     ( void );
extern void     Kernel_ArchUnlock   ( uint32 psw );

/*-------------------------------------------------------------------------------------------------
    Kernel_ThreadEntry
-------------------------------------------------------------------------------------------------*/
static void Kernel_ThreadEntry( Kernel_Thread entry )
{
    uint32 psw;

    entry( );
    psw = Kernel_ArchLock( );
    currentThread->state = THREAD_FINISHED;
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
static void Kernel_SetupThread( ThreadControl * thread, uint8 index, Kernel_Thread entry, uint8 priority )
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
    thread->priority   = priority;
    thread->state      = THREAD_READY;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EnqueueThread
-------------------------------------------------------------------------------------------------*/
static void Kernel_EnqueueThread( ThreadControl * thread )
{
    if ( threadQueue.head == NULL )
    {
        threadQueue.head = thread;
        thread->next = thread;
    }
    else
    {
        thread->next = threadQueue.head;
        threadQueue.tail->next = thread;
    }
    threadQueue.tail = thread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Init
-------------------------------------------------------------------------------------------------*/
void Kernel_Init( void )
{
    threadCount     = 0U;
    currentThread   = NULL;
    tickCount       = 0U;
    running         = 0U;
    threadQueue.head = NULL;
    threadQueue.tail = NULL;
    thread0.next = &thread1;
    thread1.next = &thread2;
    thread2.next = &thread3;
    thread3.next = NULL;
    freeThreads = &thread0;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Create
-------------------------------------------------------------------------------------------------*/
Kernel_Result Kernel_Create( Kernel_Thread entry, uint8 priority )
{
    ThreadControl * thread;

    if ( ( entry == NULL ) || ( priority == IDLE_PRIORITY ) || ( running != 0U ) )
    {
        return KERNEL_INVALID;
    }
    if ( threadCount >= KERNEL_MAX_THREADS )
    {
        return KERNEL_FULL;
    }
    thread = freeThreads;
    freeThreads = thread->next;
    Kernel_SetupThread( thread, threadCount, entry, priority );
    Kernel_EnqueueThread( thread );
    threadCount++;

    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    KernelDispatcher
-------------------------------------------------------------------------------------------------*/
static ThreadControl * KernelDispatcher( void )
{
    ThreadControl * best = &idleThread;
    ThreadControl * thread = threadQueue.head;

    do
    {
        if ( ( thread->state == THREAD_READY )
        &&   ( thread->priority < best->priority ) )
        {
            best = thread;
        }
        thread = thread->next;
    } while ( thread != threadQueue.head );

    threadQueue.tail = best;
    threadQueue.head = best->next;

    return best;
}

/*-------------------------------------------------------------------------------------------------
    KernelStart
-------------------------------------------------------------------------------------------------*/
Kernel_Result KernelStart( void )
{
    uint32 psw;
    ThreadControl * previousHead;
    ThreadControl * previousTail;

    if ( ( threadCount == 0U ) || ( running != 0U ) )
    {
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock( );
    previousHead = threadQueue.head;
    previousTail = threadQueue.tail;
    Kernel_SetupThread( &idleThread, threadCount, Kernel_Idle, IDLE_PRIORITY );
    Kernel_EnqueueThread( &idleThread );
    currentThread = KernelDispatcher( );
    if ( OSTM0_Start( TIMER_COMPARE ) != OSTM_RESULT_OK )
    {
        previousTail->next = previousHead;
        threadQueue.head = previousHead;
        threadQueue.tail = previousTail;
        currentThread = NULL;
        Kernel_ArchUnlock( psw );
        return KERNEL_TIMER_ERROR;
    }
    running = 1U;
    Kernel_ArchStart( currentThread->frame );
    return KERNEL_INVALID;
}

/*-------------------------------------------------------------------------------------------------
    KernelSleep
-------------------------------------------------------------------------------------------------*/
Kernel_Result KernelSleep( uint32 ticks )
{
    uint32  psw;
    ThreadControl * thread;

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

    thread = currentThread;
    thread->wakeTick = tickCount + ticks;
    thread->state = THREAD_SLEEPING;
    Kernel_ArchUnlock( psw );
    while ( thread->state == THREAD_SLEEPING )
    {
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    KernelTick
-------------------------------------------------------------------------------------------------*/
uint32 * KernelTick( uint32 * frame )
{
    ThreadControl * thread;

    OSTM0_ClearInterrupt( );
    currentThread->frame = frame;
    tickCount++;
    thread = threadQueue.head;
    do
    {
        if ( ( thread->state == THREAD_SLEEPING ) &&
            ( ( int32 )( tickCount - thread->wakeTick ) >= 0 ) )
        {
            thread->state = THREAD_READY;
        }
        thread = thread->next;
    } while ( thread != threadQueue.head );
    currentThread = KernelDispatcher( );

    return currentThread->frame;
}

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void    KernelFail( void )
{
    while ( 1 ) ;
}