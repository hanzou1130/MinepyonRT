#ifndef KERNEL_INTERNAL_H
#define KERNEL_INTERNAL_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "Mutex.h"

/*-------------------------------------------------------------------------------------------------
    KernelState
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    THREAD_READY    ,
    THREAD_SLEEPING ,
    THREAD_WAITING_MUTEX,
    THREAD_WAITING_EVENT,
    THREAD_FINISHED
} ThreadState;

/*-------------------------------------------------------------------------------------------------
    TCB
-------------------------------------------------------------------------------------------------*/
typedef struct _TCB  TCB;

struct _TCB
{
    const char *name;
    uint32  *frame;
    uint32   wakeTick;
    uint32   sliceRemaining;
    uint8    basePriority;
    uint8    priority;
    volatile ThreadState state;
    TCB     *next;
    TCB     *waitNext;
    Mutex   *waitingMutex;
    Kernel_Event *volatile waitingEvent;
    volatile uint32 waitResult;
    volatile uint8  waitTimeoutEnabled;
    uint32  ownedMutexCount;
} ;

/*-------------------------------------------------------------------------------------------------
    ThreadState
-------------------------------------------------------------------------------------------------*/
extern TCB *volatile ExeThread;
extern TCB idleThread;

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
#define Kernel_InternalExeThread( )  ( ExeThread )
#define Kernel_InternalIdleThread( ) ( &idleThread )

TCB    *Kernel_InternalBootThread   ( void );
uint8   Kernel_InternalRunning      ( void );
void    Kernel_PushThread           ( TCB *thread );
void    Kernel_RemoveReadyThread    ( TCB *thread );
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
