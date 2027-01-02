/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Queue.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MtxQueue.h"

/*-------------------------------------------------------------------------------------------------
    MtxThreadState
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    TCB *thread;
    Mutex *waitingMutex;
    uint32 ownedCount;
} MtxThreadState;

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static MtxThreadState threadStates[ KERNEL_MAX_THREADS + 1U ];

/*-------------------------------------------------------------------------------------------------
    MtxQueue_FindThread
-------------------------------------------------------------------------------------------------*/
static MtxThreadState *MtxQueue_FindThread( const TCB *thread )
{
    uint32 i;

    for ( i = 0U; i < KERNEL_MAX_THREADS + 1U; i++ )
    {
        if ( threadStates[ i ].thread == thread )
        {
            return &threadStates[ i ];
        }
    }
    return NULL;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_GetThread
-------------------------------------------------------------------------------------------------*/
static MtxThreadState *MtxQueue_GetThread( TCB *thread )
{
    MtxThreadState *freeState = NULL;
    uint32 i;

    for ( i = 0U; i < KERNEL_MAX_THREADS + 1U; i++ )
    {
        if ( threadStates[ i ].thread == thread )
        {
            return &threadStates[ i ];
        }
        if ( ( threadStates[ i ].thread == NULL )
             && ( freeState == NULL ) )
        {
            freeState = &threadStates[ i ];
        }
    }
    if ( freeState != NULL )
    {
        freeState->thread = thread;
        freeState->waitingMutex = NULL;
        freeState->ownedCount = 0U;
    }
    return freeState;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_ReleaseThread
-------------------------------------------------------------------------------------------------*/
static void MtxQueue_ReleaseThread( MtxThreadState *state )
{
    if ( ( state->ownedCount == 0U )
         && ( state->waitingMutex == NULL ) )
    {
        state->thread = NULL;
    }
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_OwnedCount
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_OwnedCount( const TCB *thread )
{
    MtxThreadState *state = MtxQueue_FindThread( thread );

    return state == NULL ? 0U : state->ownedCount;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_WaitingMutex
-------------------------------------------------------------------------------------------------*/
Mutex *MtxQueue_WaitingMutex( const TCB *thread )
{
    MtxThreadState *state = MtxQueue_FindThread( thread );

    return state == NULL ? NULL : state->waitingMutex;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Find
-------------------------------------------------------------------------------------------------*/
static MtxQueueEntry *MtxQueue_Find( const Mutex *mutex )
{
    uint32 i;

    for ( i = 0U ; i < KERNEL_MAX_THREADS ; i++ )
    {
        if ( MtxQueue[ i ].mutex == mutex )
        {
            return &MtxQueue[ i ];
        }
    }
    return NULL;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Enqueue
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_Enqueue( const Mutex *mutex, TCB *thread )
{
    MtxQueueEntry *queue = NULL;
    MtxQueueEntry *freeQueue = NULL;
    uint32 i;

    for ( i = 0U ; i < KERNEL_MAX_THREADS ; i++ )
    {
        if ( MtxQueue[ i ].mutex == mutex )
        {
            queue = &MtxQueue[ i ];
            break;
        }
        if ( ( MtxQueue[ i ].mutex == NULL )
             && ( freeQueue == NULL ) )
        {
            freeQueue = &MtxQueue[ i ];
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
        Queue_Constructor( &queue->waiters );
        for ( i = 0U; i < KERNEL_PRIORITY_LEVELS; i++ )
        {
            queue->priorityCounts[ i ] = 0U;
        }
    }
    QueueNode_Constructor( &thread->waitNode , thread );
    Queue_Push( &queue->waiters , &thread->waitNode );
    queue->priorityCounts[ thread->priority ]++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Dequeue
-------------------------------------------------------------------------------------------------*/
TCB *MtxQueue_Dequeue( const Mutex *mutex )
{
    TCB * waiter;
    TCB * best = NULL;
    QueueNode *node;
    MtxQueueEntry *queue = MtxQueue_Find( mutex );

    if ( queue == NULL )
    {
        return NULL;
    }

    for ( node = Queue_Head( &queue->waiters ); node != NULL; node = node->next )
    {
        waiter = node->value;
        if ( ( best == NULL )
             || ( waiter->priority < best->priority ) )
        {
            best = waiter;
        }
    }
    if ( best != NULL )
    {
        Queue_Remove( &queue->waiters , &best->waitNode );
        queue->priorityCounts[ best->priority ]--;
        if ( Queue_Head( &queue->waiters ) == NULL )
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
    uint8 i;
    MtxQueueEntry *queue = MtxQueue_Find( mutex );

    if ( queue == NULL )
    {
        return priority;
    }
    for ( i = 0U; ( i < KERNEL_PRIORITY_LEVELS )
                    && ( i < priority ); i++ )
    {
        if ( queue->priorityCounts[ i ] != 0U )
        {
            return i;
        }
    }
    return priority;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_UpdateWaiterPriority
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_UpdateWaiterPriority( const Mutex *mutex , uint8 oldPriority , uint8 newPriority )
{
    MtxQueueEntry *queue = MtxQueue_Find( mutex );

    if ( queue == NULL )
    {
        return KERNEL_INVALID;
    }
    queue->priorityCounts[ oldPriority ]--;
    queue->priorityCounts[ newPriority ]++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Acquire
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_Acquire( TCB *thread )
{
    MtxThreadState *state = MtxQueue_GetThread( thread );

    if ( state == NULL )
    {
        return KERNEL_FULL;
    }
    state->ownedCount++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Wait
-------------------------------------------------------------------------------------------------*/
uint32 MtxQueue_Wait( Mutex *mutex, TCB *thread )
{
    MtxThreadState *state = MtxQueue_GetThread( thread );
    uint32 result;

    if ( state == NULL )
    {
        return KERNEL_FULL;
    }
    result = MtxQueue_Enqueue( mutex , thread );
    if ( result != KERNEL_OK )
    {
        MtxQueue_ReleaseThread( state );
        return result;
    }
    state->waitingMutex = mutex;
    thread->state = THREAD_WAITING_MUTEX;
    Kernel_RemoveReadyThread( thread );
    Kernel_UpdatePriority( mutex->owner );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MtxQueue_Release
-------------------------------------------------------------------------------------------------*/
void MtxQueue_Release( Mutex *mutex, TCB *thread )
{
    MtxThreadState *state = MtxQueue_FindThread( thread );
    MtxThreadState *nextState = NULL;
    TCB *next;

    if ( ( state == NULL )
         || ( state->ownedCount == 0U ) )
    {
        Kernel_Fail( );
        return;
    }
    next = MtxQueue_Dequeue( mutex );
    if ( next != NULL )
    {
        nextState = MtxQueue_FindThread( next );
        if ( ( nextState == NULL )
             || ( nextState->waitingMutex != mutex ) )
        {
            Kernel_Fail( );
            return;
        }
    }

    state->ownedCount--;
    MtxQueue_ReleaseThread( state );
    mutex->owner = next;
    if ( next != NULL )
    {
        nextState->waitingMutex = NULL;
        nextState->ownedCount++;
        next->state = THREAD_READY;
        Kernel_PushThread( next );
    }
    Kernel_UpdatePriority( thread );
    if ( next != NULL )
    {
        Kernel_UpdatePriority( next );
    }
}
