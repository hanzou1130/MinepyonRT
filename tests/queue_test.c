#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"
#include "DLINK.h"
#include "Queue.h"

static uint32 mockPsw;
static Queue *interruptQueue;
static QueueNode *interruptNode;
static uint8 interruptRan;

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Enter
-------------------------------------------------------------------------------------------------*/
uint32 CriticalPort_Enter( void )
{
    uint32 previous = mockPsw;

    mockPsw |= 0x20U;
    return previous;
}

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Leave
-------------------------------------------------------------------------------------------------*/
void CriticalPort_Leave( uint32 psw )
{
    assert( ( mockPsw & 0x20U ) != 0U );
    mockPsw = psw;
    if ( ( psw == 0U )
         && ( interruptQueue != NULL ) )
    {
        Queue *queue = interruptQueue;

        interruptQueue = NULL;
        mockPsw = 0x20U;
        Queue_Push( queue , interruptNode );
        assert( mockPsw == 0x20U );
        interruptRan = 1U;
        mockPsw = psw;
    }
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    Queue queue;
    Queue other;
    QueueNode first;
    QueueNode second;
    QueueNode third;
    uint32 values[3] = { 1U , 2U , 3U };

    Queue_Constructor( &queue );
    Queue_Constructor( &other );
    QueueNode_Constructor( &first , &values[0] );
    QueueNode_Constructor( &second , &values[1] );
    QueueNode_Constructor( &third , &values[2] );
    assert( Queue_Pop( &queue ) == NULL );
    Queue_Rotate( &queue );
    Queue_Push( &queue , &first );
    Queue_Push( &queue , &second );
    Queue_Push( &queue , &third );
    assert( Queue_Head( &queue ) == &first );
    assert( queue.base.tail == &third && second.previous == &first && second.next == &third );
    Queue_Remove( &queue , &second );
    assert( first.next == &third && third.previous == &first );
    Queue_Push( &other , &second );
    Queue_Rotate( &queue );
    assert( Queue_Pop( &queue ) == &third );
    assert( Queue_Pop( &queue ) == &first );
    assert( Queue_Pop( &queue ) == NULL && queue.base.tail == NULL );
    assert( Queue_Pop( &other ) == &second && second.value == &values[1] );
    assert( mockPsw == 0U );
    mockPsw = 0x20U;
    Queue_Push( &queue , &first );
    assert( mockPsw == 0x20U );
    Queue_Remove( &queue , &first );
    assert( mockPsw == 0x20U && Queue_Head( &queue ) == NULL );
    DLINK_PushBack( &queue.base , &first );
    assert( Queue_Pop( &queue ) == &first );
    Queue_Push( &queue , &second );
    assert( DLINK_PopFront( &queue.base ) == &second );
    assert( mockPsw == 0x20U );
    mockPsw = 0U;
    Queue_Push( &queue , &first );
    Queue_Push( &queue , &second );
    interruptQueue = &queue;
    interruptNode = &third;
    Queue_Rotate( &queue );
    assert( interruptRan == 1U );
    assert( Queue_Pop( &queue ) == &second );
    assert( Queue_Pop( &queue ) == &first );
    assert( Queue_Pop( &queue ) == &third );
    return 0;
}
