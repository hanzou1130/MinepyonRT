#ifndef DLINK_H
#define DLINK_H

/*-------------------------------------------------------------------------------------------------
    DLINKNode
-------------------------------------------------------------------------------------------------*/
typedef struct DLINKNode
{
    struct DLINKNode *previous;
    struct DLINKNode *next;
    void *value;
} DLINKNode;

/*-------------------------------------------------------------------------------------------------
    DLINK
-------------------------------------------------------------------------------------------------*/
typedef struct DLINK
{
    DLINKNode *head;
    DLINKNode *tail;
} DLINK;

/* Initialize before sharing. A node may belong to one list at a time and
   may only be removed from its current list. Keep the node and its value
   alive while linked. Peeking and subsequent operations require external
   synchronization. FE-level interrupts must not access shared lists. */
void DLINK_Constructor( DLINK *list );
void DLINKNode_Constructor( DLINKNode *node , void *value );
void DLINK_PushBack( DLINK *list , DLINKNode *node );
DLINKNode *DLINK_PopFront( DLINK *list );
void DLINK_Remove( DLINK *list , DLINKNode *node );
void DLINK_Rotate( DLINK *list );
DLINKNode *DLINK_Head( const DLINK *list );

#endif
