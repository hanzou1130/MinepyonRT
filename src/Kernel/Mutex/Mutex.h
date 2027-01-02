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
   the same address while owned. Errors are not reported; in standalone mode
   there must be no contention. Only the owner may unlock. FE-level interrupts
   must not access shared mutexes. With the kernel installed, mutex use from
   interrupts is unsupported. */
#define MUTEX_INITIALIZER { 0 }

void   Mutex_Constructor( Mutex *mutex );
void   MutexLock  ( Mutex * mutex );
void   MutexUnlock( Mutex * mutex );

#endif
