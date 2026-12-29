/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MutexQueue.h"

/*-------------------------------------------------------------------------------------------------
    Kernel_UpdatePriority
-------------------------------------------------------------------------------------------------*/
static void Kernel_UpdatePriority( TCB * thread )
{
    Mutex  *mutex;
    uint8   priority;

    while ( thread != NULL )
    {
        priority = thread->basePriority;

        for ( mutex = thread->ownedMutexes ; mutex != NULL ; mutex = mutex->nextOwned )
        {
            priority = MutexQueue_HighestPriority( &mutex->waitQueue , priority );
        }
        if ( thread->priority == priority )
        {
            break;
        }
        if ( thread->state == THREAD_READY )
        {
            Kernel_RemoveReadyThread( thread );
            thread->priority = priority;
            Kernel_PushThread       ( thread );
        }
        else
        {
            thread->priority = priority;
        }
        thread = thread->waitingMutex == NULL ? NULL : thread->waitingMutex->owner;
    }
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex * mutex )
{
    TCB    *owner;
    TCB    *thread;
    uint32  psw;

    if ( mutex == NULL )
    {
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock( );
    if ( Kernel_InternalRunning( ) == 0U )
    {
        if ( mutex->owner != NULL )
        {
            Kernel_ArchUnlock( psw );
            return KERNEL_INVALID;
        }
        thread = Kernel_InternalBootThread( );
        mutex->owner = thread;
        mutex->nextOwned = thread->ownedMutexes;
        thread->ownedMutexes = mutex;
        Kernel_ArchUnlock( psw );
        return KERNEL_OK;
    }
    thread = Kernel_InternalExeThread( );
    if ( ( psw & 0x20U ) != 0U || thread == NULL || thread == Kernel_InternalIdleThread( ) )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_INVALID;
    }
    for ( owner = mutex->owner; owner != NULL;
          owner = owner->waitingMutex == NULL ? NULL : owner->waitingMutex->owner )
    {
        if ( owner == thread )
        {
            Kernel_ArchUnlock( psw );
            return KERNEL_INVALID;
        }
    }
    if ( mutex->owner == NULL )
    {
        mutex->owner = thread;
        mutex->nextOwned = thread->ownedMutexes;
        thread->ownedMutexes = mutex;
        Kernel_ArchUnlock( psw );
        return KERNEL_OK;
    }

    thread->waitingMutex = mutex;
    MutexQueue_Enqueue      ( & mutex->waitQueue, thread );
    thread->state = THREAD_WAITING_MUTEX;
    Kernel_RemoveReadyThread( thread );
    Kernel_UpdatePriority   ( mutex->owner );
    Kernel_Yield            ( psw );

    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex * mutex )
{
    TCB * thread;
    TCB * best;
    Mutex ** owned;
    uint32 psw;

    if ( mutex == NULL )
    {
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock( );
    if ( Kernel_InternalRunning( ) == 0U )
    {
        thread = Kernel_InternalBootThread( );
        if ( mutex->owner != thread )
        {
            Kernel_ArchUnlock( psw );
            return KERNEL_INVALID;
        }
        owned = &thread->ownedMutexes;
        while ( *owned != mutex )
        {
            owned = & ( *owned )->nextOwned;
        }
        *owned = mutex->nextOwned;
        mutex->nextOwned = NULL;
        mutex->owner = NULL;
        Kernel_ArchUnlock( psw );
        return KERNEL_OK;
    }
    thread = Kernel_InternalExeThread( );
    if ( ( psw & 0x20U ) != 0U || thread == NULL || thread == Kernel_InternalIdleThread( ) ||
         mutex->owner != thread )
    {
        Kernel_ArchUnlock( psw );
        return KERNEL_INVALID;
    }
    owned = &thread->ownedMutexes;
    while ( *owned != mutex )
    {
        owned = & ( *owned )->nextOwned;
    }
    * owned = mutex->nextOwned;
    mutex->nextOwned = NULL;

    best = MutexQueue_Dequeue( &mutex->waitQueue );
    if ( best == NULL )
    {
        mutex->owner = NULL;
    }
    else
    {
        best->waitingMutex = NULL;
        mutex->owner = best;
        mutex->nextOwned = best->ownedMutexes;
        best->ownedMutexes = mutex;
        best->state = THREAD_READY;
        Kernel_PushThread( best );
    }
    Kernel_UpdatePriority( thread );
    if ( best != NULL )
    {
        Kernel_UpdatePriority( best );
    }
    if ( Kernel_Dispatcher( ) != thread )
    {
        Kernel_Yield( psw );
    }
    else
    {
        Kernel_ArchUnlock( psw );
    }
    return KERNEL_OK;
}
