#ifndef KERNEL_INTERNAL_H
#define KERNEL_INTERNAL_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "Mutex.h"

/*-------------------------------------------------------------------------------------------------
    ThreadState
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    THREAD_READY    ,
    THREAD_SLEEPING ,
    THREAD_WAITING_MUTEX,
    THREAD_WAITING_EVENT,
    THREAD_WAITING_STARTUP,
    THREAD_FINISHED
} ThreadState;

/*-------------------------------------------------------------------------------------------------
    TCB
-------------------------------------------------------------------------------------------------*/
typedef struct TCB
{
    uint32 * frame;
    uint32   wakeTick;
    uint32   sliceRemaining;
    uint8    basePriority;
    uint8    priority;
    volatile ThreadState state;
    struct TCB * next;
    struct TCB * waitNext;
    Mutex * waitingMutex;
    Kernel_Event * volatile waitingEvent;
    volatile uint32 waitResult;
    volatile uint8 waitTimeoutEnabled;
    Mutex * ownedMutexes;
} TCB;

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
TCB    *Kernel_InternalExeThread    ( void );
TCB    *Kernel_InternalIdleThread   ( void );
TCB    *Kernel_InternalBootThread   ( void );
uint8   Kernel_InternalRunning      ( void );
void    Kernel_PushThread           ( TCB *thread );
void    Kernel_RemoveReadyThread    ( TCB *thread );
TCB    *Kernel_Dispatcher            ( void );
uint32 *Kernel_InterruptExit        ( uint32 *frame );
void    TrapHandler                 ( void );
void    TrapHandler_EI              ( void );

#endif
