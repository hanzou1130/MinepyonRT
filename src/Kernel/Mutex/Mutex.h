#ifndef MUTEX_H
#define MUTEX_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    Mutex
-------------------------------------------------------------------------------------------------*/
typedef struct Mutex
{
    void *owner;
} Mutex;

enum
{
    MUTEX_OK ,
    MUTEX_INVALID ,
    MUTEX_FULL
};

/*-------------------------------------------------------------------------------------------------
    Mutex_API
-------------------------------------------------------------------------------------------------*/
/* Initialize with MUTEX_INITIALIZER or Mutex_Constructor before use; do not
   reconstruct an owned mutex. Mutexes are non-recursive and must remain at
   the same address while owned. In standalone mode MutexLock returns
   MUTEX_INVALID when busy; the caller must handle contention. Only the owner
   may unlock. FE-level interrupts must not access shared mutexes. With the
   kernel installed, mutex use from interrupts is unsupported. */
#define MUTEX_INITIALIZER { 0 }

void   Mutex_Constructor( Mutex *mutex );
uint32 MutexLock  ( Mutex * mutex );
uint32 MutexUnlock( Mutex * mutex );

#endif
