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
void MutexLock( Mutex *mutex )
{
    uint32 psw = CriticalPort_Enter( );
    const MutexBackend *backend = mutexBackend;

    if ( backend != NULL )
    {
        CriticalPort_Leave( psw );
        backend->lock( mutex );
        return;
    }
    if ( mutex->owner == NULL )
    {
        mutex->owner = &standaloneOwner;
        standaloneOwned++;
    }
    CriticalPort_Leave( psw );
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
void MutexUnlock( Mutex *mutex )
{
    uint32 psw = CriticalPort_Enter( );
    const MutexBackend *backend = mutexBackend;

    if ( backend != NULL )
    {
        CriticalPort_Leave( psw );
        backend->unlock( mutex );
        return;
    }
    if ( mutex->owner == &standaloneOwner )
    {
        mutex->owner = NULL;
        standaloneOwned--;
    }
    CriticalPort_Leave( psw );
}
