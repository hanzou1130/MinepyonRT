#ifndef MUTEX_H
#define MUTEX_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    Mutex
-------------------------------------------------------------------------------------------------*/
struct _TCB;
typedef struct Mutex
{
    struct _TCB * owner;
} Mutex;

/*-------------------------------------------------------------------------------------------------
    Mutex_API
-------------------------------------------------------------------------------------------------*/
/* The mutex pointer must be valid. Initialize before use; do not call from
   interrupts or with thread interrupts disabled.
   Mutexes are non-recursive and require release before thread return or kernel start.
   A mutex must remain at the same address while owned or while waiters exist.
   MtxQueue manages waiters, ownership accounting and priority inheritance.
   Contention can return KERNEL_FULL if its shared static queue pool is full. */
#define MUTEX_INITIALIZER { 0 }

uint32 MutexLock  ( Mutex * mutex );
uint32 MutexUnlock( Mutex * mutex );

#endif
