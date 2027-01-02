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
#include "Queue.h"
#include "Kernel_Event.h"
#include "Debug.h"
#include "LCD.h"
#include "RIIC.h"
#include "RLIN3.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define KERNEL_MAX_THREADS      16U
#define KERNEL_PRIORITY_LEVELS   4U /* Priorities 0 to 3; 0 is highest. */
#define KERNEL_SPIN_MAX_US      100U
#ifndef KERNEL_TIME_SLICE_MS
#define KERNEL_TIME_SLICE_MS     4U
#endif

/*-------------------------------------------------------------------------------------------------
    Thread
-------------------------------------------------------------------------------------------------*/
typedef void ( *Thread )( void );

/*-------------------------------------------------------------------------------------------------
    KernelState
-------------------------------------------------------------------------------------------------*/
enum
{
    THREAD_READY    ,
    THREAD_SLEEPING ,
    THREAD_WAITING_MUTEX ,
    THREAD_WAITING_EVENT ,
    THREAD_FINISHED
};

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
    volatile uint32 state;
    QueueNode readyNode;
    QueueNode waitNode;
    Kernel_Event *volatile waitingEvent;
    volatile uint32 waitResult;
    volatile uint8  waitTimeoutEnabled;
} ;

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
void    Kernel_Constructor          ( Kernel_Event *event );
void    Kernel_Destructor           ( void );
void    Kernel_Configure( RLIN3 *serial, Debug *debug,
                          RIIC *lcdBus, LCD *lcd,
                          void ( *transmit )( const char *text ),
                          Thread deepstop );

uint32  Kernel_CreateThread         ( Thread entry , uint8 priority , const char *name );
uint32  Kernel_Start                ( void );
uint32  Kernel_Wait                 ( uint32 ticks );
/* May block on a mutex before waiting with maskable interrupts disabled.
   Call from an interrupt-enabled thread; duration must be 1 to
   KERNEL_SPIN_MAX_US. Invalid context, duration or timer failure is fatal. */
void    Kernel_Spinlock             ( uint32 us );
void    Kernel_Deepstop             ( void );
void    Kernel_Wakeup               ( void );
uint32  Kernel_GetTicks             ( void );
uint8   Kernel_IsRunning            ( void );
uint8   Kernel_IsThreadContext      ( void );
void    Kernel_Fail                 ( void );
void    Kernel_Abort                ( void );
uint32  Kernel_DI                   ( void );
void    Kernel_EI                   ( void );
void    Kernel_EventInit            ( Kernel_Event *event );
uint32  Kernel_EventReset           ( Kernel_Event *event );
uint32  Kernel_EventWait            ( Kernel_Event *event , uint32 timeoutTicks );
uint32  Kernel_EventSignalFromISR   ( Kernel_Event *event );
void    Kernel_ArchInitFrame        ( uint32 *frame );
void    Kernel_ArchStart            ( uint32 *frame );
void    Kernel_Yield                ( void );

#endif
