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
    Kernel_UpdatePriority
-------------------------------------------------------------------------------------------------*/
void Kernel_UpdatePriority( TCB *thread )
{
    uint32 i;
    uint8 priority;

    while ( thread != NULL )
    {
        Mutex *waiting = MtxQueue_WaitingMutex( thread );

        priority = thread->basePriority;
        for ( i = 0U; i < KERNEL_MAX_THREADS; i++ )
        {
            if ( ( MtxQueue[ i ].mutex != NULL )
                 && ( MtxQueue[ i ].mutex->owner == thread ) )
            {
                priority = MtxQueue_HighestPriority( MtxQueue[ i ].mutex, priority );
            }
        }
        if ( thread->priority == priority )
        {
            break;
        }
        if ( thread->state == THREAD_READY )
        {
            Kernel_RemoveReadyThread( thread );
            thread->priority = priority;
            Kernel_PushThread( thread );
        }
        else
        {
            if ( thread->state == THREAD_WAITING_MUTEX )
            {
                if ( ( waiting == NULL )
                     || ( MtxQueue_UpdateWaiterPriority( waiting, thread->priority, priority ) != KERNEL_OK ) )
                {
                    Kernel_Fail( );
                    return;
                }
            }
            thread->priority = priority;
        }
        thread = waiting == NULL ? NULL : waiting->owner;
    }
}
