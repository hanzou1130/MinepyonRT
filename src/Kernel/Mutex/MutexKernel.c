/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MutexBackend.h"
#include "MtxQueue.h"

/*-------------------------------------------------------------------------------------------------
    MutexKernel_Lock
-------------------------------------------------------------------------------------------------*/
static uint32 MutexKernel_Lock( Mutex *mutex )
{
    TCB *owner;
    TCB *thread;
    uint32 psw;

    psw = Kernel_DI( );
    if ( Kernel_InternalRunning( ) == 0U )
    {
        if ( mutex->owner != NULL )
        {
            Kernel_EI( );
            return KERNEL_INVALID;
        }
        thread = Kernel_InternalBootThread( );
        if ( MtxQueue_Acquire( thread ) != KERNEL_OK )
        {
            Kernel_EI( );
            return KERNEL_FULL;
        }
        mutex->owner = thread;
        Kernel_EI( );
        return KERNEL_OK;
    }
    thread = Kernel_InternalExeThread( );
    if ( ( Kernel_WereInterruptsDisabled( psw ) != 0U )
         || ( thread == NULL )
         || ( thread == Kernel_InternalIdleThread( ) ) )
    {
        Kernel_EI( );
        return KERNEL_INVALID;
    }
    for ( owner = mutex->owner; owner != NULL; )
    {
        Mutex *waiting;

        if ( owner == thread )
        {
            Kernel_EI( );
            return KERNEL_INVALID;
        }
        waiting = MtxQueue_WaitingMutex( owner );
        owner = waiting == NULL ? NULL : waiting->owner;
    }
    if ( mutex->owner == NULL )
    {
        if ( MtxQueue_Acquire( thread ) != KERNEL_OK )
        {
            Kernel_EI( );
            return KERNEL_FULL;
        }
        mutex->owner = thread;
        Kernel_EI( );
        return KERNEL_OK;
    }
    if ( MtxQueue_Wait( mutex , thread ) != KERNEL_OK )
    {
        Kernel_EI( );
        return KERNEL_FULL;
    }
    Kernel_Yield( );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexKernel_Unlock
-------------------------------------------------------------------------------------------------*/
static uint32 MutexKernel_Unlock( Mutex *mutex )
{
    TCB *thread;
    uint32 psw;

    psw = Kernel_DI( );
    if ( Kernel_InternalRunning( ) == 0U )
    {
        thread = Kernel_InternalBootThread( );
        if ( mutex->owner != thread )
        {
            Kernel_EI( );
            return KERNEL_INVALID;
        }
        MtxQueue_Release( mutex , thread );
        Kernel_EI( );
        return KERNEL_OK;
    }
    thread = Kernel_InternalExeThread( );
    if ( ( Kernel_WereInterruptsDisabled( psw ) != 0U )
         || ( thread == NULL )
         || ( thread == Kernel_InternalIdleThread( ) )
         || ( mutex->owner != thread ) )
    {
        Kernel_EI( );
        return KERNEL_INVALID;
    }
    MtxQueue_Release( mutex , thread );
    if ( Kernel_Dispatcher( ) != thread )
    {
        Kernel_Yield( );
    }
    else
    {
        Kernel_EI( );
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexKernel_Install
-------------------------------------------------------------------------------------------------*/
uint32 MutexKernel_Install( void )
{
    static const MutexBackend backend = { MutexKernel_Lock , MutexKernel_Unlock };

    return Mutex_InstallBackend( &backend );
}
