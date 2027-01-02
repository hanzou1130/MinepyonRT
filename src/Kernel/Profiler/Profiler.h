#ifndef PROFILER_H
#define PROFILER_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "LED.h"
#include "Mutex.h"
#include "TAUJ.h"

struct _TCB;

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define PROFILER_IDLE_INDEX KERNEL_MAX_THREADS

/*-------------------------------------------------------------------------------------------------
    Profiler_Class
-------------------------------------------------------------------------------------------------*/
typedef struct Profiler
{
    TAUJ timer;
    TAUJ timingTimer;
    LED led;
    Mutex mutex;
    uint8 timerActive;
    uint8 threadCount;
    const struct _TCB *threads;
    uint32 timingPrevious;
    uint64 elapsed[ KERNEL_MAX_THREADS + 1U ];
    void ( *transmit )( const char *text );
    void ( *report )( void ( *transmit )( const char *text ) );
} Profiler;

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
void    Profiler_Constructor    ( Profiler *this );
void    Profiler_Destructor     ( Profiler *this );

/* Configure a valid, synchronized transmitter before starting Profiler.
   The transmitter must handle transmission failures. The optional report
   callback runs in the Profiler thread after each scheduled report. */
void Profiler_Configure( Profiler *this , void ( *transmit )( const char *text ) ,
                         void ( *report )( void ( *transmit )( const char *text ) ) );
/* Kernel startup/shutdown only, with interrupts disabled. */
uint32 Profiler_Initialize( Profiler *this, const struct _TCB *threads, uint8 threadCount );
void    Profiler_Start      ( Profiler *this );
void    Profiler_Stop       ( Profiler *this );
void    Profiler_Wakeup     ( Profiler *this );
void    Profiler_Deepstop   ( Profiler *this );
/* Shares the timing timer for a read-only wait; returns 0 if it is unavailable. */
uint8   Profiler_WaitUs     ( Profiler *this, uint32 us );

/* TAUJ3 channel 0 is reserved for profiling. Called with interrupts disabled.
   Index is a thread ID or PROFILER_IDLE_INDEX. The counter must be read at
   least once per 2^32 timer clocks. */
void Profiler_Account( Profiler *this, uint8 index );
/* Report scheduled time every 1000 ticks. Interrupt and scheduler time is
   charged to the selected thread; DeepSTOP time is excluded. */
void    Profiler_Run        ( void );

#endif
