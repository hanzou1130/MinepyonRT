/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MtxQueue.h"

/*-------------------------------------------------------------------------------------------------
    MtxQueue
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    const Mutex *mutex;
    TCB *head;
    TCB *tail;
} MtxQueue;

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static MtxQueue queues[ KERNEL_MAX_THREADS ];

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Find
-------------------------------------------------------------------------------------------------*/
static MtxQueue *MtxQueue_Find( const Mutex *mutex )
{
    uint32 i;

    for ( i = 0U ; i < KERNEL_MAX_THREADS ; i++ )
    {
        if ( queues[ i ].mutex == mutex )
        {
            return &queues[ i ];
        }
    }
    return NULL;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Enqueue
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_Enqueue( const Mutex *mutex, TCB *thread )
{
    MtxQueue *queue = NULL;
    MtxQueue *freeQueue = NULL;
    uint32 i;

    for ( i = 0U ; i < KERNEL_MAX_THREADS ; i++ )
    {
        if ( queues[ i ].mutex == mutex )
        {
            queue = &queues[ i ];
            break;
        }
        if ( ( queues[ i ].mutex == NULL )
             && ( freeQueue == NULL ) )
        {
            freeQueue = &queues[ i ];
        }
    }
    if ( queue == NULL )
    {
        if ( freeQueue == NULL )
        {
            return KERNEL_FULL;
        }
        queue = freeQueue;
        queue->mutex = mutex;
        queue->head = NULL;
        queue->tail = NULL;
    }
    thread->waitNext = NULL;
    if ( queue->tail == NULL )
    {
        queue->head = thread;
    }
    else
    {
        queue->tail->waitNext = thread;
    }
    queue->tail = thread;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Dequeue
-------------------------------------------------------------------------------------------------*/
TCB *MtxQueue_Dequeue( const Mutex *mutex )
{
    TCB * waiter;
    TCB * previous = NULL;
    TCB * best = NULL;
    TCB * bestPrevious = NULL;
    MtxQueue *queue = MtxQueue_Find( mutex );

    if ( queue == NULL )
    {
        return NULL;
    }

    for ( waiter = queue->head ; waiter != NULL ; waiter = waiter->waitNext )
    {
        if ( ( best == NULL )
             || ( waiter->priority < best->priority ) )
        {
            best = waiter;
            bestPrevious = previous;
        }
        previous = waiter;
    }
    if ( best != NULL )
    {
        if ( bestPrevious == NULL )
        {
            queue->head = best->waitNext;
        }
        else
        {
            bestPrevious->waitNext = best->waitNext;
        }
        if ( queue->tail == best )
        {
            queue->tail = bestPrevious;
        }
        best->waitNext = NULL;
        if ( queue->head == NULL )
        {
            queue->mutex = NULL;
        }
    }
    return best;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_HighestPriority
-------------------------------------------------------------------------------------------------*/
uint8 MtxQueue_HighestPriority( const Mutex *mutex, uint8 priority )
{
    TCB *waiter;
    MtxQueue *queue = MtxQueue_Find( mutex );

    if ( queue == NULL )
    {
        return priority;
    }
    for ( waiter = queue->head ; waiter != NULL ; waiter = waiter->waitNext )
    {
        if ( waiter->priority < priority )
        {
            priority = waiter->priority;
        }
    }
    return priority;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_UpdatePriority
-------------------------------------------------------------------------------------------------*/
static void MtxQueue_UpdatePriority( TCB *thread )
{
    uint32 i;
    uint8 priority;

    while ( thread != NULL )
    {
        priority = thread->basePriority;
        /* Only contended mutexes can donate a priority. */
        for ( i = 0U ; i < KERNEL_MAX_THREADS ; i++ )
        {
            if ( ( queues[ i ].mutex != NULL )
                 && ( queues[ i ].mutex->owner == thread ) )
            {
                priority = MtxQueue_HighestPriority( queues[ i ].mutex, priority );
            }
        }
        if ( thread->priority == priority )
        {
            break;
        }
        if ( thread->state == THREAD_READY )
        {
            Kernel_RemoveReadyThread( thread );
            thread->priority = priority;
            Kernel_PushThread( thread );
        }
        else
        {
            thread->priority = priority;
        }
        thread = thread->waitingMutex == NULL ? NULL : thread->waitingMutex->owner;
    }
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Acquire
-------------------------------------------------------------------------------------------------*/
void MtxQueue_Acquire( TCB *thread )
{
    thread->ownedMutexCount++;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Wait
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_Wait( Mutex *mutex, TCB *thread )
{
    uint32 result = MtxQueue_Enqueue( mutex, thread );

    if ( result != KERNEL_OK )
    {
        return result;
    }
    thread->waitingMutex = mutex;
    thread->state = THREAD_WAITING_MUTEX;
    Kernel_RemoveReadyThread( thread );
    MtxQueue_UpdatePriority( mutex->owner );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Release
-------------------------------------------------------------------------------------------------*/
void MtxQueue_Release( Mutex *mutex, TCB *thread )
{
    TCB *next = MtxQueue_Dequeue( mutex );

    thread->ownedMutexCount--;
    mutex->owner = next;
    if ( next != NULL )
    {
        next->waitingMutex = NULL;
        MtxQueue_Acquire( next );
        next->state = THREAD_READY;
        Kernel_PushThread( next );
    }
    MtxQueue_UpdatePriority( thread );
    if ( next != NULL )
    {
        MtxQueue_UpdatePriority( next );
    }
}
