#ifndef MUTEX_BACKEND_H
#define MUTEX_BACKEND_H

#include "type.h"
#include "Mutex.h"

typedef struct
{
    uint32 ( *lock )( Mutex *mutex );
    uint32 ( *unlock )( Mutex *mutex );
} MutexBackend;

uint32 Mutex_InstallBackend( const MutexBackend *backend );

#endif
