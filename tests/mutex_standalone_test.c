#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"
#include "Mutex.h"
#include "MutexBackend.h"

static uint32 mockPsw;
static Mutex *interruptMutex;
static uint8 interruptRan;
static uint32 backendPsw;
static uint32 backendCalls;

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Enter
-------------------------------------------------------------------------------------------------*/
uint32 CriticalPort_Enter( void )
{
    uint32 previous = mockPsw;

    if ( ( previous == 0U )
         && ( interruptMutex != NULL ) )
    {
        Mutex *mutex = interruptMutex;

        interruptMutex = NULL;
        mockPsw = 0x20U;
        assert( MutexLock( mutex ) == MUTEX_INVALID );
        assert( mockPsw == 0x20U );
        interruptRan = 1U;
    }
    mockPsw = previous | 0x20U;
    return previous;
}

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Leave
-------------------------------------------------------------------------------------------------*/
void CriticalPort_Leave( uint32 psw )
{
    assert( ( mockPsw & 0x20U ) != 0U );
    mockPsw = psw;
}

/*-------------------------------------------------------------------------------------------------
    BackendLock
-------------------------------------------------------------------------------------------------*/
static uint32 BackendLock( Mutex *mutex )
{
    assert( mutex != NULL );
    assert( mockPsw == backendPsw );
    backendCalls++;
    return 17U;
}

/*-------------------------------------------------------------------------------------------------
    BackendUnlock
-------------------------------------------------------------------------------------------------*/
static uint32 BackendUnlock( Mutex *mutex )
{
    assert( mutex != NULL );
    assert( mockPsw == backendPsw );
    backendCalls++;
    return 18U;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    uint8 oldOwner;
    Mutex first = { &oldOwner };
    Mutex second = MUTEX_INITIALIZER;
    static const MutexBackend backend = { BackendLock , BackendUnlock };

    Mutex_Constructor( &first );
    assert( MutexUnlock( &first ) == MUTEX_INVALID );
    assert( MutexLock( &first ) == MUTEX_OK );
    assert( MutexLock( &first ) == MUTEX_INVALID );
    assert( MutexLock( &second ) == MUTEX_OK );
    assert( Mutex_InstallBackend( &backend ) == MUTEX_INVALID );
    interruptMutex = &first;
    assert( MutexUnlock( &first ) == MUTEX_OK );
    assert( interruptRan == 1U && mockPsw == 0U );
    assert( Mutex_InstallBackend( &backend ) == MUTEX_INVALID );
    mockPsw = 0x20U;
    assert( MutexLock( &first ) == MUTEX_OK );
    assert( MutexLock( &first ) == MUTEX_INVALID );
    assert( MutexUnlock( &second ) == MUTEX_OK );
    assert( MutexUnlock( &first ) == MUTEX_OK );
    assert( mockPsw == 0x20U );
    mockPsw = 0U;
    assert( Mutex_InstallBackend( &backend ) == MUTEX_OK );
    assert( Mutex_InstallBackend( &backend ) == MUTEX_OK );
    assert( MutexLock( &first ) == 17U );
    assert( MutexUnlock( &first ) == 18U );
    backendPsw = 0x20U;
    mockPsw = backendPsw;
    assert( MutexLock( &first ) == 17U );
    assert( MutexUnlock( &first ) == 18U );
    assert( backendCalls == 4U && mockPsw == 0x20U );
    return 0;
}
