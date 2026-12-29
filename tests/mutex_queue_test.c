#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "Kernel_Internal.h"
#include "MutexQueue.h"

#include "../src/Kernel/Mutex/MutexQueue.c"

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    MutexQueue queue = { 0, 0 };
    TCB first = { 0 };
    TCB middle = { 0 };
    TCB third = { 0 };
    TCB last = { 0 };

    assert( MutexQueue_Dequeue( & queue ) == NULL );
    assert( MutexQueue_HighestPriority( & queue, 3U ) == 3U );

    first.priority = 2U;
    middle.priority = 1U;
    third.priority = 2U;
    last.priority = 3U;
    MutexQueue_Enqueue( & queue, & first );
    MutexQueue_Enqueue( & queue, & middle );
    MutexQueue_Enqueue( & queue, & third );
    MutexQueue_Enqueue( & queue, & last );
    assert( MutexQueue_HighestPriority( & queue, 3U ) == 1U );
    assert( MutexQueue_HighestPriority( & queue, 0U ) == 0U );
    assert( MutexQueue_Dequeue( & queue ) == & middle );
    assert( middle.waitNext == NULL && first.waitNext == & third );

    last.priority = 1U;
    assert( MutexQueue_Dequeue( & queue ) == & last );
    assert( queue.tail == & third && third.waitNext == NULL );
    assert( MutexQueue_Dequeue( & queue ) == & first );
    assert( MutexQueue_Dequeue( & queue ) == & third );
    assert( queue.head == NULL && queue.tail == NULL );

    MutexQueue_Enqueue( & queue, & first );
    assert( MutexQueue_Dequeue( & queue ) == & first );
    assert( queue.head == NULL && queue.tail == NULL );
    return 0;
}
