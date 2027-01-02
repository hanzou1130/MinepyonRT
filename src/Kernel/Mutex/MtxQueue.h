#ifndef MTX_QUEUE_H
#define MTX_QUEUE_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

struct _TCB;
struct Mutex;

/* All operations require interrupts disabled. Slots are reserved only while
   a mutex has waiters; pool exhaustion returns KERNEL_FULL.
   The kernel computes transitive inheritance from cached priorities without
   traversing waiters before release; waiters are selected by priority, then FIFO. */
uint32 MtxQueue_Enqueue( const struct Mutex *mutex, struct _TCB *thread );
struct _TCB *MtxQueue_Dequeue( const struct Mutex *mutex );
uint8 MtxQueue_HighestPriority( const struct Mutex *mutex, uint8 priority );
uint32 MtxQueue_UpdateWaiterPriority( const struct Mutex *mutex, uint8 oldPriority, uint8 newPriority );
/* Track an uncontended acquisition. Wait blocks a ready thread on success;
   the caller must yield. Release transfers ownership and restores priorities. */
uint32 MtxQueue_Acquire( struct _TCB *thread );
uint32 MtxQueue_OwnedCount( const struct _TCB *thread );
struct Mutex *MtxQueue_WaitingMutex( const struct _TCB *thread );
uint32 MtxQueue_Wait( struct Mutex *mutex, struct _TCB *thread );
void MtxQueue_Release( struct Mutex *mutex, struct _TCB *thread );

#endif
