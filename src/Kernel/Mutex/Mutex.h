#ifndef MUTEX_H
#define MUTEX_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "MutexQueue.h"

/*-------------------------------------------------------------------------------------------------
    Mutex
-------------------------------------------------------------------------------------------------*/
struct TCB;
typedef struct Mutex
{
    struct TCB * owner;
    MutexQueue waitQueue;
    struct Mutex * nextOwned;
} Mutex;

/*-------------------------------------------------------------------------------------------------
    Mutex_API
-------------------------------------------------------------------------------------------------*/
/* The mutex pointer must be valid. Initialize before use; do not call from
   interrupts or with thread interrupts disabled.
   Mutexes are non-recursive and require release before thread return or kernel start.
   Priority inheritance is transitive; waiters are selected by priority, then FIFO. */
#define Mutex_INITIALIZER { 0, { 0, 0 }, 0 }

uint32 MutexLock  ( Mutex * mutex );
uint32 MutexUnlock( Mutex * mutex );

#endif
