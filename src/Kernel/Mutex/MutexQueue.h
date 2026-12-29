#ifndef MUTEX_QUEUE_H
#define MUTEX_QUEUE_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

struct TCB;

typedef struct
{
    struct TCB * head;
    struct TCB * tail;
} MutexQueue;

void MutexQueue_Enqueue( MutexQueue * queue, struct TCB * thread );
struct TCB * MutexQueue_Dequeue( MutexQueue * queue );
uint8 MutexQueue_HighestPriority( const MutexQueue * queue, uint8 priority );

#endif
