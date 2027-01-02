#ifndef QUEUE_H
#define QUEUE_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "DLINK.h"

typedef DLINKNode QueueNode;

typedef struct Queue
{
    DLINK base;
} Queue;

/* DLINK's initialization, ownership and synchronization constraints apply.
   CriticalPort_Enter and CriticalPort_Leave can protect a peek and subsequent
   queue operations as one critical section. */
void Queue_Constructor( Queue *queue );
void QueueNode_Constructor( QueueNode *node , void *value );
void Queue_Push( Queue *queue , QueueNode *node );
QueueNode *Queue_Pop( Queue *queue );
void Queue_Remove( Queue *queue , QueueNode *node );
void Queue_Rotate( Queue *queue );
QueueNode *Queue_Head( const Queue *queue );

#endif
