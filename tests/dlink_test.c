#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"
#include "DLINK.h"

static uint32 mockPsw;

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
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    DLINK list;
    DLINKNode first;
    DLINKNode middle;
    DLINKNode last;
    uint32 values[3] = { 1U , 2U , 3U };

    DLINK_Constructor( &list );
    DLINKNode_Constructor( &first , &values[0] );
    DLINKNode_Constructor( &middle , &values[1] );
    DLINKNode_Constructor( &last , &values[2] );
    assert( DLINK_PopFront( &list ) == NULL );
    DLINK_Rotate( &list );
    DLINK_PushBack( &list , &first );
    DLINK_PushBack( &list , &middle );
    DLINK_PushBack( &list , &last );
    DLINK_Remove( &list , &middle );
    assert( first.next == &last && last.previous == &first );
    assert( middle.next == NULL && middle.previous == NULL );
    DLINK_PushBack( &list , &middle );
    mockPsw = 0x20U;
    DLINK_Remove( &list , &first );
    assert( DLINK_Head( &list ) == &last && list.tail == &middle );
    DLINK_Rotate( &list );
    assert( DLINK_PopFront( &list ) == &middle );
    assert( DLINK_PopFront( &list ) == &last );
    assert( DLINK_PopFront( &list ) == NULL && list.tail == NULL );
    assert( mockPsw == 0x20U && middle.value == &values[1] );
    return 0;
}
