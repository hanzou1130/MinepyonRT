#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "MtxQueue.h"

#include "../src/Kernel/Mutex/MtxQueue.c"
#include "../src/Kernel/Mutex/Mutex.c"
#include "../src/Kernel/Mutex/MutexKernel.c"
#include "../src/Kernel/DLINK/DLINK.c"
#include "../src/Kernel/Queue/Queue.c"
#include "../src/Kernel/Kernel_Priority.c"
#include "../src/Kernel/Interrupt.c"

/* MutexLock/MutexUnlock are void, so results are checked at the kernel backend. */
#define MutexLock( mutex )      MutexKernel_Lock( mutex )
#define MutexUnlock( mutex )    MutexKernel_Unlock( mutex )

TCB *volatile ExeThread;
TCB idleThread;
MtxQueueEntry MtxQueue[ KERNEL_MAX_THREADS ];
static TCB bootThread;
static uint8 locked;
static uint8 mockRunning = 1U;
static uint32 yieldCount;

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Enter
-------------------------------------------------------------------------------------------------*/
uint32 CriticalPort_Enter( void )
{
    return 0x20U;
}

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Leave
-------------------------------------------------------------------------------------------------*/
void CriticalPort_Leave( uint32 psw )
{
    assert( psw == 0x20U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalRunning
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_InternalRunning( void )
{
    return mockRunning;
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
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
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
    return ExeThread;
}

/*-------------------------------------------------------------------------------------------------
    TestMutexIntegration
-------------------------------------------------------------------------------------------------*/
static void TestMutexIntegration( void )
{
    Mutex first = MUTEX_INITIALIZER;
    Mutex second = MUTEX_INITIALIZER;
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

    ExeThread = &owner;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( MutexLock( &second ) == KERNEL_OK );
    ExeThread = &firstWaiter;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( firstWaiter.state == THREAD_WAITING_MUTEX && MtxQueue_WaitingMutex( &firstWaiter ) == &first );
    assert( owner.priority == 1U );
    ExeThread = &secondWaiter;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( secondWaiter.state == THREAD_WAITING_MUTEX && MtxQueue_WaitingMutex( &secondWaiter ) == &second );
    assert( owner.priority == 0U && yieldCount == 2U );

    ExeThread = &owner;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &firstWaiter && firstWaiter.state == THREAD_READY );
    assert( MtxQueue_WaitingMutex( &firstWaiter ) == NULL && owner.priority == 0U );
    assert( MtxQueue_Find( &first ) == NULL && MtxQueue_Find( &second ) != NULL );
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( second.owner == &secondWaiter && secondWaiter.state == THREAD_READY );
    assert( MtxQueue_WaitingMutex( &secondWaiter ) == NULL && owner.priority == 3U );
    assert( MtxQueue_Find( &second ) == NULL && MtxQueue_OwnedCount( &owner ) == 0U );

    ExeThread = &firstWaiter;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    ExeThread = &secondWaiter;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( locked == 0U && MtxQueue_OwnedCount( &firstWaiter ) == 0U
            && MtxQueue_OwnedCount( &secondWaiter ) == 0U );
}

/*-------------------------------------------------------------------------------------------------
    TestTransitivePriority
-------------------------------------------------------------------------------------------------*/
static void TestTransitivePriority( void )
{
    Mutex first = MUTEX_INITIALIZER;
    Mutex second = MUTEX_INITIALIZER;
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

    ExeThread = &owner;
    assert( MutexLock( &first ) == KERNEL_OK );
    ExeThread = &intermediate;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( owner.priority == 1U && MtxQueue_WaitingMutex( &intermediate ) == &first );
    ExeThread = &waiter;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( intermediate.priority == 0U && owner.priority == 0U );

    ExeThread = &owner;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &intermediate && intermediate.state == THREAD_READY );
    assert( owner.priority == 3U && intermediate.priority == 0U &&
            MtxQueue_OwnedCount( &intermediate ) == 2U );
    ExeThread = &intermediate;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( second.owner == &waiter && waiter.state == THREAD_READY );
    assert( intermediate.priority == 1U );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    ExeThread = &waiter;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( MtxQueue_Find( &first ) == NULL && MtxQueue_Find( &second ) == NULL );
}

/*-------------------------------------------------------------------------------------------------
    TestTransitiveWaiterOrdering
-------------------------------------------------------------------------------------------------*/
static void TestTransitiveWaiterOrdering( void )
{
    Mutex first = MUTEX_INITIALIZER;
    Mutex second = MUTEX_INITIALIZER;
    TCB owner = { 0 };
    TCB intermediate = { 0 };
    TCB peer = { 0 };
    TCB donor = { 0 };

    owner.basePriority = 3U;
    owner.priority = 3U;
    owner.state = THREAD_READY;
    intermediate.basePriority = 2U;
    intermediate.priority = 2U;
    intermediate.state = THREAD_READY;
    peer.basePriority = 1U;
    peer.priority = 1U;
    peer.state = THREAD_READY;
    donor.basePriority = 0U;
    donor.priority = 0U;
    donor.state = THREAD_READY;

    ExeThread = &owner;
    assert( MutexLock( &first ) == KERNEL_OK );
    ExeThread = &intermediate;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( MutexLock( &first ) == KERNEL_OK );
    ExeThread = &peer;
    assert( MutexLock( &first ) == KERNEL_OK );
    assert( owner.priority == 1U );
    ExeThread = &donor;
    assert( MutexLock( &second ) == KERNEL_OK );
    assert( intermediate.priority == 0U && owner.priority == 0U );
    assert( intermediate.state == THREAD_WAITING_MUTEX && peer.state == THREAD_WAITING_MUTEX );
    assert( MtxQueue_Find( &first )->waiters.base.head == &intermediate.waitNode
            && intermediate.waitNode.next == &peer.waitNode );
    assert( MtxQueue_HighestPriority( &first , 3U ) == 0U );

    ExeThread = &owner;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( first.owner == &intermediate && intermediate.state == THREAD_READY );
    assert( peer.state == THREAD_WAITING_MUTEX && MtxQueue_HighestPriority( &first , 3U ) == 1U );
    assert( owner.priority == 3U );
    ExeThread = &intermediate;
    assert( MutexUnlock( &second ) == KERNEL_OK );
    assert( intermediate.priority == 1U && donor.state == THREAD_READY );
    assert( MutexUnlock( &first ) == KERNEL_OK );
    assert( intermediate.priority == 2U && first.owner == &peer );
    ExeThread = &peer;
    assert( MutexUnlock( &first ) == KERNEL_OK );
    ExeThread = &donor;
    assert( MutexUnlock( &second ) == KERNEL_OK );
}

/*-------------------------------------------------------------------------------------------------
    TestThreadStateCapacity
-------------------------------------------------------------------------------------------------*/
static void TestThreadStateCapacity( void )
{
    Mutex mutexes[ KERNEL_MAX_THREADS + 1U ] = { { 0 } };
    Mutex extra = MUTEX_INITIALIZER;
    TCB owners[ KERNEL_MAX_THREADS + 1U ] = { { 0 } };
    TCB waiter = { 0 };
    uint32 i;

    for ( i = 0U; i < KERNEL_MAX_THREADS + 1U; i++ )
    {
        owners[ i ].state = THREAD_READY;
        owners[ i ].basePriority = 3U;
        owners[ i ].priority = 3U;
        ExeThread = &owners[ i ];
        assert( MutexLock( &mutexes[ i ] ) == KERNEL_OK );
    }
    waiter.state = THREAD_READY;
    waiter.priority = 0U;
    ExeThread = &waiter;
    assert( MutexLock( &extra ) == KERNEL_FULL && extra.owner == NULL );
    assert( MutexLock( &mutexes[ 0 ] ) == KERNEL_FULL );
    assert( waiter.state == THREAD_READY && MtxQueue_WaitingMutex( &waiter ) == NULL );
    assert( mutexes[ 0 ].owner == &owners[ 0 ] && owners[ 0 ].priority == 3U );

    ExeThread = &owners[ 1 ];
    assert( MutexUnlock( &mutexes[ 1 ] ) == KERNEL_OK );
    ExeThread = &waiter;
    assert( MutexLock( &mutexes[ 0 ] ) == KERNEL_OK );
    assert( waiter.state == THREAD_WAITING_MUTEX && owners[ 0 ].priority == 0U );
    ExeThread = &owners[ 0 ];
    assert( MutexUnlock( &mutexes[ 0 ] ) == KERNEL_OK );
    assert( mutexes[ 0 ].owner == &waiter && MtxQueue_OwnedCount( &waiter ) == 1U );
    ExeThread = &waiter;
    assert( MutexUnlock( &mutexes[ 0 ] ) == KERNEL_OK );

    for ( i = 2U; i < KERNEL_MAX_THREADS + 1U; i++ )
    {
        ExeThread = &owners[ i ];
        assert( MutexUnlock( &mutexes[ i ] ) == KERNEL_OK );
    }
}

/*-------------------------------------------------------------------------------------------------
    TestBootMutex
-------------------------------------------------------------------------------------------------*/
static void TestBootMutex( void )
{
    Mutex mutex = MUTEX_INITIALIZER;

    mockRunning = 0U;
    assert( MutexLock( &mutex ) == KERNEL_OK );
    assert( mutex.owner == &bootThread && MtxQueue_OwnedCount( &bootThread ) == 1U );
    assert( MutexLock( &mutex ) == KERNEL_INVALID );
    assert( MutexUnlock( &mutex ) == KERNEL_OK );
    assert( mutex.owner == NULL && MtxQueue_OwnedCount( &bootThread ) == 0U );
    mockRunning = 1U;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    Mutex mutex = MUTEX_INITIALIZER;
    Mutex other = MUTEX_INITIALIZER;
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

    assert( MutexKernel_Install( ) == MUTEX_OK );
    assert( MtxQueue_Dequeue( &mutex ) == NULL );
    assert( MtxQueue_HighestPriority( &mutex, 3U ) == 3U );
    assert( MtxQueue_UpdateWaiterPriority( &mutex , 1U , 0U ) == KERNEL_INVALID );

    first.priority = 2U;
    middle.priority = 1U;
    third.priority = 2U;
    last.priority = 1U;
    assert( MtxQueue_Enqueue( &mutex, &first ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &mutex, &middle ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &mutex, &third ) == KERNEL_OK );
    assert( MtxQueue_Enqueue( &mutex, &last ) == KERNEL_OK );
    assert( MtxQueue_HighestPriority( &mutex, 3U ) == 1U );
    assert( MtxQueue_HighestPriority( &mutex, 0U ) == 0U );
    first.waitNode.next = NULL;
    assert( MtxQueue_HighestPriority( &mutex , 3U ) == 1U );
    first.waitNode.next = &middle.waitNode;
    assert( MtxQueue_Dequeue( &mutex ) == &middle );
    assert( middle.waitNode.next == NULL && first.waitNode.next == &third.waitNode );
    assert( MtxQueue_HighestPriority( &mutex , 3U ) == 1U );

    assert( MtxQueue_Dequeue( &mutex ) == &last );
    assert( MtxQueue_Find( &mutex )->waiters.base.tail == &third.waitNode && third.waitNode.next == NULL );
    assert( MtxQueue_HighestPriority( &mutex , 3U ) == 2U );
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
    overflow.waitNode.next = &first.waitNode;
    assert( MtxQueue_Enqueue( &poolMutexes[ KERNEL_MAX_THREADS ], &overflow ) == KERNEL_FULL );
    assert( overflow.waitNode.next == &first.waitNode );
    assert( MtxQueue_HighestPriority( &poolMutexes[ KERNEL_MAX_THREADS ], 3U ) == 3U );
    fullOwner.basePriority = 3U;
    fullOwner.priority = 3U;
    fullOwner.state = THREAD_READY;
    assert( MtxQueue_Acquire( &fullOwner ) == KERNEL_OK );
    poolMutexes[ KERNEL_MAX_THREADS ].owner = &fullOwner;
    blocked.priority = 0U;
    blocked.state = THREAD_READY;
    ExeThread = &blocked;
    assert( MutexLock( &poolMutexes[ KERNEL_MAX_THREADS ] ) == KERNEL_FULL );
    assert( blocked.state == THREAD_READY && MtxQueue_WaitingMutex( &blocked ) == NULL );
    assert( MtxQueue_FindThread( &blocked ) == NULL );
    assert( fullOwner.priority == 3U && locked == 0U && yieldCount == 0U );
    MtxQueue_Release( &poolMutexes[ KERNEL_MAX_THREADS ] , &fullOwner );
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
    TestTransitiveWaiterOrdering( );
    TestThreadStateCapacity( );
    TestBootMutex( );
    return 0;
}
