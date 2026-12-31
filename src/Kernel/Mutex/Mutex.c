/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MtxQueue.h"

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex * mutex )
{
    TCB    *owner;
    TCB    *thread;
    uint32  psw;

    psw = Kernel_DI( );
    if ( Kernel_InternalRunning( ) == 0U )
    {
        if ( mutex->owner != NULL )
        {
            Kernel_EI( );
            return KERNEL_INVALID;
        }
        thread = Kernel_InternalBootThread( );
        mutex->owner = thread;
        MtxQueue_Acquire( thread );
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
    for ( owner = mutex->owner ; owner != NULL ;
          owner = owner->waitingMutex == NULL ? NULL : owner->waitingMutex->owner )
    {
        if ( owner == thread )
        {
            Kernel_EI( );
            return KERNEL_INVALID;
        }
    }
    if ( mutex->owner == NULL )
    {
        mutex->owner = thread;
        MtxQueue_Acquire( thread );
        Kernel_EI( );
        return KERNEL_OK;
    }

    if ( MtxQueue_Wait( mutex, thread ) != KERNEL_OK )
    {
        Kernel_EI( );
        return KERNEL_FULL;
    }
    Kernel_Yield( );

    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex * mutex )
{
    TCB * thread;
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
        MtxQueue_Release( mutex, thread );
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
    MtxQueue_Release( mutex, thread );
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
