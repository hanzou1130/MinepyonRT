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
    LED led;
    Mutex mutex;
    uint8 timerActive;
    uint8 threadCount;
    const struct _TCB *threads;
    volatile uint32 samples[ KERNEL_MAX_THREADS + 1U ];
    volatile uint32 total;
    void ( *transmit )( const char *text );
} Profiler;

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
void    Profiler_Constructor    ( Profiler *this );
void    Profiler_Destructor     ( Profiler *this );

/* Configure a valid, synchronized transmitter before starting Profiler.
   The transmitter must handle transmission failures. */
void Profiler_Configure( Profiler *this, void ( *transmit )( const char *text ) );
/* Kernel startup/shutdown only, with interrupts disabled. */
uint32 Profiler_Initialize( Profiler *this, const struct _TCB *threads, uint8 threadCount );
void    Profiler_Start      ( Profiler *this );
void    Profiler_Stop       ( Profiler *this );
void    Profiler_Wakeup     ( Profiler *this );
void    Profiler_Deepstop   ( Profiler *this );

/* Tick ISR only. Index is the creation-order ID or PROFILER_IDLE_INDEX. */
void Profiler_Record( Profiler *this, uint8 index );
/* Report each thread, idle and CPU usage every 1000 ticks.
   Rates sample the interrupted thread, not exact execution time or ISR time.
   Each report consumes its sample window; DeepSTOP time is excluded. */
void    Profiler_Run        ( void );

#endif
