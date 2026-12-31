#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MtxQueue.h"

#include "../src/Kernel/Mutex/MtxQueue.c"
#include "../src/Kernel/Mutex/Mutex.c"
#include "../src/Kernel/Interrupt.c"

static TCB *testThread;
static TCB idleThread;
static TCB bootThread;
static uint8 locked;
static uint32 yieldCount;

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalRunning
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_InternalRunning( void )
{
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalExeThread
-------------------------------------------------------------------------------------------------*/
TCB *Kernel_InternalExeThread( void )
{
    return testThread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalIdleThread
-------------------------------------------------------------------------------------------------*/
TCB *Kernel_InternalIdleThread( void )
{
    return &idleThread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalBootThread
-------------------------------------------------------------------------------------------------*/
TCB *Kernel_InternalBootThread( void )
{
    return &bootThread;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    assert( locked == 0U );
    locked = 1U;
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    assert( locked != 0U && psw == 0U );
    locked = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Yield
-------------------------------------------------------------------------------------------------*/
void Kernel_Yield( void )
{
    assert( locked != 0U );
    Kernel_EI( );
    yieldCount++;
}

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_RemoveReadyThread
-------------------------------------------------------------------------------------------------*/
void Kernel_RemoveReadyThread( TCB *thread )
{
    assert( thread->state == THREAD_READY || thread->state == THREAD_WAITING_MUTEX );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_PushThread
-------------------------------------------------------------------------------------------------*/
void Kernel_PushThread( TCB *thread )
{
    assert( thread->state == THREAD_READY );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Dispatcher
-------------------------------------------------------------------------------------------------*/
TCB *Kernel_Dispatcher( void )
{
    return testThread;
}

/*-------------------------------------------------------------------------------------------------
    TestMutexIntegration
-------------------------------------------------------------------------------------------------*/
static void TestMutexIntegration( void )
{
    Mutex first = Mutex_INITIALIZER;
    Mutex second = Mutex_INITIALIZER;
    TCB owner = { 0 };
    TCB firstWaiter = { 0 };
    TCB secondWaiter = { 0 };

    owner.basePriority = 3U;
    owner.priority = 3U;
    owner.state = THREAD_READY;
    firstWaiter.basePriority = 1U;
    firstWaiter.priority = 1U;
    firstWaiter.state = THREAD_READY;
    secondWaiter.basePriority = 0U;
    secondWaiter.priority = 0U;
    secondWaiter.state = THREAD_READY;

    testThread = &owner;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( MutexLock( &second ) == KERNEL_OK );
    testThread = &firstWaiter;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( firstWaiter.state == THREAD_WAITING_MUTEX && firstWaiter.waitingMutex == &first );
    assert( owner.priority == 1U );
    testThread = &secondWaiter;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( secondWaiter.state == THREAD_WAITING_MUTEX && secondWaiter.waitingMutex == &second );
    assert( owner.priority == 0U && yieldCount == 2U );

    testThread = &owner;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &firstWaiter && firstWaiter.state == THREAD_READY );
    assert( firstWaiter.waitingMutex == NULL && owner.priority == 0U );
    assert( MtxQueue_Find( &first ) == NULL && MtxQueue_Find( &second ) != NULL );
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( second.owner == &secondWaiter && secondWaiter.state == THREAD_READY );
    assert( secondWaiter.waitingMutex == NULL && owner.priority == 3U );
    assert( MtxQueue_Find( &second ) == NULL && owner.ownedMutexCount == 0U );

    testThread = &firstWaiter;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    testThread = &secondWaiter;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( locked == 0U && firstWaiter.ownedMutexCount == 0U && secondWaiter.ownedMutexCount == 0U );
}

/*-------------------------------------------------------------------------------------------------
    TestTransitivePriority
-------------------------------------------------------------------------------------------------*/
static void TestTransitivePriority( void )
{
    Mutex first = Mutex_INITIALIZER;
    Mutex second = Mutex_INITIALIZER;
    TCB owner = { 0 };
    TCB intermediate = { 0 };
    TCB waiter = { 0 };

    owner.basePriority = 3U;
    owner.priority = 3U;
    owner.state = THREAD_READY;
    intermediate.basePriority = 1U;
    intermediate.priority = 1U;
    intermediate.state = THREAD_READY;
    waiter.basePriority = 0U;
    waiter.priority = 0U;
    waiter.state = THREAD_READY;

    testThread = &owner;
    assert( MutexLock( &first ) == KERNEL_OK );
    testThread = &intermediate;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( owner.priority == 1U && intermediate.waitingMutex == &first );
    testThread = &waiter;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( intermediate.priority == 0U && owner.priority == 0U );

    testThread = &owner;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &intermediate && intermediate.state == THREAD_READY );
    assert( owner.priority == 3U && intermediate.priority == 0U &&
            intermediate.ownedMutexCount == 2U );
    testThread = &intermediate;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( second.owner == &waiter && waiter.state == THREAD_READY );
    assert( intermediate.priority == 1U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    testThread = &waiter;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( MtxQueue_Find( &first ) == NULL && MtxQueue_Find( &second ) == NULL );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    Mutex mutex = Mutex_INITIALIZER;
    Mutex other = Mutex_INITIALIZER;
    Mutex poolMutexes[ KERNEL_MAX_THREADS + 1U ] = { { 0 } };
    TCB poolWaiters[ KERNEL_MAX_THREADS ] = { { 0 } };
    TCB overflow = { 0 };
    TCB first = { 0 };
    TCB middle = { 0 };
    TCB third = { 0 };
    TCB last = { 0 };
    TCB fullOwner = { 0 };
    TCB blocked = { 0 };
    uint32 i;

    assert( MtxQueue_Dequeue( &mutex ) == NULL );
    assert( MtxQueue_HighestPriority( &mutex, 3U ) == 3U );

    first.priority = 2U;
    middle.priority = 1U;
    third.priority = 2U;
    last.priority = 3U;
    assert( MtxQueue_Enqueue( &mutex, &first ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &mutex, &middle ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &mutex, &third ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &mutex, &last ) == KERNEL_OK );
    assert( MtxQueue_HighestPriority( &mutex, 3U ) == 1U );
    assert( MtxQueue_HighestPriority( &mutex, 0U ) == 0U );
    assert( MtxQueue_Dequeue( &mutex ) == &middle );
    assert( middle.waitNext == NULL && first.waitNext == &third );

    last.priority = 1U;
    assert( MtxQueue_Dequeue( &mutex ) == &last );
    assert( MtxQueue_Find( &mutex )->tail == &third && third.waitNext == NULL );
    assert( MtxQueue_Dequeue( &mutex ) == &first );
    assert( MtxQueue_Dequeue( &mutex ) == &third );
    assert( MtxQueue_Find( &mutex ) == NULL );

    assert( MtxQueue_Enqueue( &mutex, &first ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &other, &middle ) == KERNEL_OK );
    assert( MtxQueue_Dequeue( &mutex ) == &first );
    assert( MtxQueue_Find( &mutex ) == NULL );
    assert( MtxQueue_Dequeue( &other ) == &middle );
    assert( MtxQueue_Find( &other ) == NULL );

    for ( i = 0U; i < KERNEL_MAX_THREADS; i++ )
    {
        poolWaiters[ i ].priority = 2U;
        assert( MtxQueue_Enqueue( &poolMutexes[ i ], &poolWaiters[ i ] ) == KERNEL_OK );
    }
    overflow.priority = 1U;
    overflow.waitNext = &first;
    assert( MtxQueue_Enqueue( &poolMutexes[ KERNEL_MAX_THREADS ], &overflow ) == KERNEL_FULL );
    assert( overflow.waitNext == &first );
    assert( MtxQueue_HighestPriority( &poolMutexes[ KERNEL_MAX_THREADS ], 3U ) == 3U );
    fullOwner.basePriority = 3U;
    fullOwner.priority = 3U;
    fullOwner.state = THREAD_READY;
    fullOwner.ownedMutexCount = 1U;
    poolMutexes[ KERNEL_MAX_THREADS ].owner = &fullOwner;
    blocked.priority = 0U;
    blocked.state = THREAD_READY;
    testThread = &blocked;
    assert( MutexLock( &poolMutexes[ KERNEL_MAX_THREADS ] ) == KERNEL_FULL );
    assert( blocked.state == THREAD_READY && blocked.waitingMutex == NULL );
    assert( fullOwner.priority == 3U && locked == 0U && yieldCount == 0U );
    poolMutexes[ KERNEL_MAX_THREADS ].owner = NULL;
    assert( MtxQueue_Enqueue( &poolMutexes[ 0 ], &overflow ) == KERNEL_OK );
    assert( MtxQueue_Dequeue( &poolMutexes[ 0 ] ) == &overflow );
    assert( MtxQueue_Find( &poolMutexes[ 0 ] ) != NULL );
    assert( MtxQueue_Enqueue( &poolMutexes[ KERNEL_MAX_THREADS ], &overflow ) == KERNEL_FULL );
    assert( MtxQueue_Dequeue( &poolMutexes[ 1 ] ) == &poolWaiters[ 1 ] );
    assert( MtxQueue_Enqueue( &poolMutexes[ KERNEL_MAX_THREADS ], &overflow ) == KERNEL_OK );
    for ( i = 0U; i < KERNEL_MAX_THREADS; i++ )
    {
        if ( i != 1U )
        {
            assert( MtxQueue_Dequeue( &poolMutexes[ i ] ) == &poolWaiters[ i ] );
        }
    }
    assert( MtxQueue_Dequeue( &poolMutexes[ KERNEL_MAX_THREADS ] ) == &overflow );

    TestMutexIntegration( );
    TestTransitivePriority( );
    return 0;
}
