/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"
#include "Mutex.h"
#include "MutexBackend.h"

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static const MutexBackend *mutexBackend;
static uint8 standaloneOwner;
static uint32 standaloneOwned;

/*-------------------------------------------------------------------------------------------------
    Mutex_Constructor
-------------------------------------------------------------------------------------------------*/
void Mutex_Constructor( Mutex *mutex )
{
    mutex->owner = NULL;
}

/*-------------------------------------------------------------------------------------------------
    Mutex_InstallBackend
-------------------------------------------------------------------------------------------------*/
uint32 Mutex_InstallBackend( const MutexBackend *backend )
{
    uint32 psw = CriticalPort_Enter( );

    if ( mutexBackend == backend )
    {
        CriticalPort_Leave( psw );
        return MUTEX_OK;
    }
    if ( ( mutexBackend != NULL )
         || ( standaloneOwned != 0U ) )
    {
        CriticalPort_Leave( psw );
        return MUTEX_INVALID;
    }
    mutexBackend = backend;
    CriticalPort_Leave( psw );
    return MUTEX_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    uint32 psw = CriticalPort_Enter( );
    const MutexBackend *backend = mutexBackend;

    if ( backend != NULL )
    {
        CriticalPort_Leave( psw );
        return backend->lock( mutex );
    }
    if ( mutex->owner != NULL )
    {
        CriticalPort_Leave( psw );
        return MUTEX_INVALID;
    }
    mutex->owner = &standaloneOwner;
    standaloneOwned++;
    CriticalPort_Leave( psw );
    return MUTEX_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    uint32 psw = CriticalPort_Enter( );
    const MutexBackend *backend = mutexBackend;

    if ( backend != NULL )
    {
        CriticalPort_Leave( psw );
        return backend->unlock( mutex );
    }
    if ( mutex->owner != &standaloneOwner )
    {
        CriticalPort_Leave( psw );
        return MUTEX_INVALID;
    }
    mutex->owner = NULL;
    standaloneOwned--;
    CriticalPort_Leave( psw );
    return MUTEX_OK;
}
