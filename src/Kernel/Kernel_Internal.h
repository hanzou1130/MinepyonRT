#ifndef KERNEL_INTERNAL_H
#define KERNEL_INTERNAL_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Queue.h"
#include "Kernel.h"
#include "Mutex.h"

/*-------------------------------------------------------------------------------------------------
    MtxQueueEntry
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    const Mutex *mutex;
    Queue waiters;
    /* Counts follow effective priorities, including transitive inheritance. */
    uint32 priorityCounts[ KERNEL_PRIORITY_LEVELS ];
} MtxQueueEntry;

/*-------------------------------------------------------------------------------------------------
    ThreadState
-------------------------------------------------------------------------------------------------*/
extern TCB *volatile ExeThread;
extern TCB idleThread;
extern MtxQueueEntry MtxQueue[ KERNEL_MAX_THREADS ];

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
#define Kernel_InternalExeThread( )  ( ExeThread )
#define Kernel_InternalIdleThread( ) ( &idleThread )

TCB    *Kernel_InternalBootThread   ( void );
uint8   Kernel_InternalRunning      ( void );
void    Kernel_PushThread           ( TCB *thread );
void    Kernel_RemoveReadyThread    ( TCB *thread );
void    Kernel_UpdatePriority       ( TCB *thread );
uint32  MutexKernel_Install          ( void );
TCB    *Kernel_Dispatcher            ( void );
uint32 *Kernel_InterruptExit        ( uint32 *frame );
void    Kernel_InterruptReset       ( void );
uint8   Kernel_WereInterruptsDisabled( uint32 savedPsw );
uint32  Kernel_InterruptPrepareSwitch( void );
uint32  Kernel_ArchDisable          ( void );
void    Kernel_ArchRestore          ( uint32 psw );
void    Kernel_ArchYield            ( uint32 psw );
void    TrapHandler                 ( void );
void    TrapHandler_EI              ( void );

#endif
