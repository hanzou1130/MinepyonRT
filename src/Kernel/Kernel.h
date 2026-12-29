/*-------------------------------------------------------------------------------------------------
    LAYER   :   KERNEL
    FILE    :   Kernel.h
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Realtime Kernel
-------------------------------------------------------------------------------------------------*/

#ifndef KERNEL_H
#define KERNEL_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define KERNEL_MAX_THREADS      32U
#define KERNEL_PRIORITY_LEVELS   4U /* Priorities 0 to 3; 0 is highest. */
#ifndef KERNEL_TIME_SLICE_MS
#define KERNEL_TIME_SLICE_MS     4U
#endif

/*-------------------------------------------------------------------------------------------------
    Kernel_Thread
-------------------------------------------------------------------------------------------------*/
typedef void ( *Kernel_Thread )( void );

/*-------------------------------------------------------------------------------------------------
    Kernel_Event
-------------------------------------------------------------------------------------------------*/
struct TCB;
struct RLIN3;
struct RIIC;
typedef struct
{
    struct TCB * volatile waitersHead;
    struct TCB * volatile waitersTail;
    volatile uint8        signaled;
} Kernel_Event;

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    KERNEL_OK           ,
    KERNEL_INVALID      ,
    KERNEL_FULL         ,
    KERNEL_TIMER_ERROR  ,
    KERNEL_LED_ERROR    ,
    KERNEL_TIMEOUT
};

#define KERNEL_EVENT_WAIT_FOREVER 0U

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
/* Initialize the kernel and the required event before main starts.
   Event pointers passed to the kernel API must be valid. */
void    Kernel_Constructor          ( Kernel_Event * event );
/* Entry must be a valid thread function. */
uint32  Kernel_Create               ( Kernel_Thread entry , uint8 priority );
/* Entry must be a valid thread function. Create before KernelStart;
   at least one thread must be created normally.
   Release all deferred threads from a running thread with interrupts enabled. */
uint32  Kernel_CreateDeferred       ( Kernel_Thread entry , uint8 priority );
uint32  Kernel_ReleaseDeferred      ( void );
uint32  KernelStart                 ( void );
uint32  Kernel_Wait                 ( uint32 ticks );
/* Arm INTP6 with STBC_ArmDeepstop before calling. DeepSTOP restarts from reset. */
void     Kernel_Deepstop            ( struct RLIN3 * serial, struct RIIC * riic );
void     Kernel_Wakeup              ( struct RLIN3 * serial, struct RIIC * riic );
uint32  Kernel_GetTicks             ( void );
/* True only in a running non-idle thread with interrupts enabled. */
uint8   Kernel_IsThreadContext      ( void );
/* Stop and restart the kernel-owned LED timer from thread context. Restart
   begins a new timer period; it does not restore the previous phase. */
uint32  Kernel_StopLedTimer         ( void );
uint32  Kernel_ResumeLedTimer       ( void );
void    KernelFail                  ( void );
void    KernelAbort                 ( void );
/* Initialize before use. Wait is thread-only; timeout 0 waits indefinitely.
   SignalFromISR wakes one waiter; a higher-priority waiter preempts on ISR exit. */
void    Kernel_EventInit            ( Kernel_Event * event );
uint32  Kernel_EventReset           ( Kernel_Event * event );
uint32  Kernel_EventWait            ( Kernel_Event * event, uint32 timeoutTicks );
uint32  Kernel_EventSignalFromISR   ( Kernel_Event * event );

void     Kernel_ArchInitFrame       ( uint32 * frame );
void     Kernel_ArchStart           ( uint32 * frame );
uint32   Kernel_ArchLock            ( void );
void     Kernel_ArchUnlock          ( uint32 psw );
void     Kernel_Yield               ( uint32 psw );

#endif
