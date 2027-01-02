/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "CriticalPort.h"
#include "DLINK.h"

/*-------------------------------------------------------------------------------------------------
    DLINK_Unlink
-------------------------------------------------------------------------------------------------*/
static void DLINK_Unlink( DLINK *list , DLINKNode *node )
{
    if ( node->previous == NULL )
    {
        list->head = node->next;
    }
    else
    {
        node->previous->next = node->next;
    }
    if ( node->next == NULL )
    {
        list->tail = node->previous;
    }
    else
    {
        node->next->previous = node->previous;
    }
    node->previous = NULL;
    node->next = NULL;
}

/*-------------------------------------------------------------------------------------------------
    DLINK_Constructor
-------------------------------------------------------------------------------------------------*/
void DLINK_Constructor( DLINK *list )
{
    list->head = NULL;
    list->tail = NULL;
}

/*-------------------------------------------------------------------------------------------------
    DLINKNode_Constructor
-------------------------------------------------------------------------------------------------*/
void DLINKNode_Constructor( DLINKNode *node , void *value )
{
    node->previous = NULL;
    node->next = NULL;
    node->value = value;
}

/*-------------------------------------------------------------------------------------------------
    DLINK_PushBack
-------------------------------------------------------------------------------------------------*/
void DLINK_PushBack( DLINK *list , DLINKNode *node )
{
    uint32 psw = CriticalPort_Enter( );

    node->previous = list->tail;
    node->next = NULL;
    if ( list->tail == NULL )
    {
        list->head = node;
    }
    else
    {
        list->tail->next = node;
    }
    list->tail = node;
    CriticalPort_Leave( psw );
}

/*-------------------------------------------------------------------------------------------------
    DLINK_PopFront
-------------------------------------------------------------------------------------------------*/
DLINKNode *DLINK_PopFront( DLINK *list )
{
    uint32 psw = CriticalPort_Enter( );
    DLINKNode *node = list->head;

    if ( node != NULL )
    {
        DLINK_Unlink( list , node );
    }
    CriticalPort_Leave( psw );
    return node;
}

/*-------------------------------------------------------------------------------------------------
    DLINK_Remove
-------------------------------------------------------------------------------------------------*/
void DLINK_Remove( DLINK *list , DLINKNode *node )
{
    uint32 psw = CriticalPort_Enter( );

    DLINK_Unlink( list , node );
    CriticalPort_Leave( psw );
}

/*-------------------------------------------------------------------------------------------------
    DLINK_Rotate
-------------------------------------------------------------------------------------------------*/
void DLINK_Rotate( DLINK *list )
{
    uint32 psw = CriticalPort_Enter( );

    if ( list->head != list->tail )
    {
        DLINKNode *node = list->head;

        DLINK_Unlink( list , node );
        node->previous = list->tail;
        list->tail->next = node;
        list->tail = node;
    }
    CriticalPort_Leave( psw );
}

/*-------------------------------------------------------------------------------------------------
    DLINK_Head
-------------------------------------------------------------------------------------------------*/
DLINKNode *DLINK_Head( const DLINK *list )
{
    uint32 psw = CriticalPort_Enter( );
    DLINKNode *node = list->head;

    CriticalPort_Leave( psw );
    return node;
}
