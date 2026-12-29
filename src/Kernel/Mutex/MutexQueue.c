/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel_Internal.h"
#include "MutexQueue.h"

/*-------------------------------------------------------------------------------------------------
    MutexQueue_Enqueue
-------------------------------------------------------------------------------------------------*/
void MutexQueue_Enqueue( MutexQueue * queue, TCB * thread )
{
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
}

/*-------------------------------------------------------------------------------------------------
    MutexQueue_Dequeue
-------------------------------------------------------------------------------------------------*/
TCB * MutexQueue_Dequeue( MutexQueue * queue )
{
    TCB * waiter;
    TCB * previous = NULL;
    TCB * best = NULL;
    TCB * bestPrevious = NULL;

    for ( waiter = queue->head; waiter != NULL; waiter = waiter->waitNext )
    {
        if ( best == NULL || waiter->priority < best->priority )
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
    }
    return best;
}

/*-------------------------------------------------------------------------------------------------
    MutexQueue_HighestPriority
-------------------------------------------------------------------------------------------------*/
uint8 MutexQueue_HighestPriority( const MutexQueue * queue, uint8 priority )
{
    TCB    *waiter;

    for ( waiter = queue->head ; waiter != NULL ; waiter = waiter->waitNext )
    {
        if ( waiter->priority < priority )
        {
            priority = waiter->priority;
        }
    }

    return priority;
}
