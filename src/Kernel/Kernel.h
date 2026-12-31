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
#include "Kernel_Event.h"
#include "Debug.h"
#include "LCD2004.h"
#include "RIIC.h"
#include "RLIN3.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define KERNEL_MAX_THREADS      16U
#define KERNEL_PRIORITY_LEVELS   4U /* Priorities 0 to 3; 0 is highest. */
#ifndef KERNEL_TIME_SLICE_MS
#define KERNEL_TIME_SLICE_MS     4U
#endif

/*-------------------------------------------------------------------------------------------------
    Thread
-------------------------------------------------------------------------------------------------*/
typedef void ( *Thread )( void );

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
                          RIIC *lcdBus, LCD2004 *lcd,
                          void ( *transmit )( const char *text ),
                          void ( *receive )( const char *text ), Thread deepstop );

uint32  Kernel_CreateThread         ( Thread entry , uint8 priority );
uint32  Kernel_Start                ( void );
uint32  Kernel_Wait                 ( uint32 ticks );
void    Kernel_Deepstop             ( void );
void    Kernel_Wakeup               ( void );
uint32  Kernel_GetTicks             ( void );
uint8   Kernel_IsRunning            ( void );
uint8   Kernel_IsThreadContext      ( void );
void    Kernel_Fail                  ( void );
void    Kernel_Abort                 ( void );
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
