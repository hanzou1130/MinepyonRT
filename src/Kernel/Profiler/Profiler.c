/*-------------------------------------------------------------------------------------------------
    LAYER   :   KERNEL
    FILE    :   Profiler.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Kernel Profiler
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include <stdio.h>
#include "type.h"
#include "Profiler.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Mutex.h"
#include "LED.h"
#include "TAUJ.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define MONITOR_LED_PORT        8U
#define MONITOR_LED_PIN         5U
#define MONITOR_TIMER_UNIT      0U
#define MONITOR_TIMER_CHANNEL   3U

#define MONITOR_LED_SLICE_COUNT 100ULL
#define MONITOR_REPORT_TICKS    1000U
#define MONITOR_RATE_SCALE      10000UL
#define MONITOR_MAX_SAMPLES     0xFFFFFFFFUL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static Profiler *profiler;

/*-------------------------------------------------------------------------------------------------
    Profiler_Constructor
-------------------------------------------------------------------------------------------------*/
void Profiler_Constructor( Profiler *this )
{
    static const Mutex unlocked = MUTEX_INITIALIZER;
    uint8 i;

    TAUJ_Constructor( &this->timer , MONITOR_TIMER_UNIT , MONITOR_TIMER_CHANNEL );
    LED_Constructor ( &this->led   , MONITOR_LED_PORT   , MONITOR_LED_PIN       );
    this->mutex = unlocked;
    this->timerActive = 0U;
    this->threadCount = 0U;
    this->threads = NULL;
    this->total = 0U;
    this->transmit = NULL;
    for ( i = 0U ; i <= KERNEL_MAX_THREADS ; i++ )
    {
        this->samples[ i ] = 0U;
    }
    profiler = this;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Destructor
-------------------------------------------------------------------------------------------------*/
void    Profiler_Destructor( Profiler *this )
{
    TAUJ_Stop( &this->timer );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Configure
-------------------------------------------------------------------------------------------------*/
void Profiler_Configure( Profiler *this, void ( *transmit )( const char *text ) )
{
    this->transmit = transmit;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 Profiler_Initialize( Profiler *this, const struct _TCB *threads, uint8 threadCount )
{
    this->threadCount = threadCount;
    this->threads = threads;
    TAUJ_Initialize( &this->timer , ( uint64 )KERNEL_TIME_SLICE_MS * MONITOR_LED_SLICE_COUNT );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Start
-------------------------------------------------------------------------------------------------*/
void    Profiler_Start( Profiler *this )
{
    TAUJ_Start( &this->timer );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Stop
-------------------------------------------------------------------------------------------------*/
void    Profiler_Stop( Profiler *this )
{
    TAUJ_Stop( &this->timer );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Deepstop
-------------------------------------------------------------------------------------------------*/
void    Profiler_Deepstop( Profiler *this )
{
    Profiler_Stop( this );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Wakeup
-------------------------------------------------------------------------------------------------*/
void    Profiler_Wakeup( Profiler *this )
{
    MutexLock   ( &this->mutex );
    TAUJ_Start  ( &this->timer );
    MutexUnlock ( &this->mutex );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Record
-------------------------------------------------------------------------------------------------*/
void Profiler_Record( Profiler *this, uint8 index )
{
    if ( this->total != MONITOR_MAX_SAMPLES )
    {
        this->samples[ index ]++;
        this->total++;
    }
}

/*-------------------------------------------------------------------------------------------------
    Profiler_SendRate
-------------------------------------------------------------------------------------------------*/
static void Profiler_SendRate( Profiler *this, const char *label, uint32 samples, uint32 total )
{
    char message[ 48 ];
    uint32 rate = ( uint32 )( ( uint64 )samples * MONITOR_RATE_SCALE / total );

    sprintf( message, "%s%3lu.%02lu%%\r\n", label,
             ( unsigned long )( rate / 100U ), ( unsigned long )( rate % 100U ) );
    this->transmit( message );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Report
-------------------------------------------------------------------------------------------------*/
static void Profiler_Report( Profiler *this )
{
    uint32 samples[ KERNEL_MAX_THREADS + 1U ];
    uint32 total;
    uint8 i;
    char label[ 36 ];

    Kernel_DI( );
    total = this->total;
    this->total = 0U;
    for ( i = 0U ; i <= KERNEL_MAX_THREADS ; i++ )
    {
        samples[ i ] = this->samples[ i ];
        this->samples[ i ] = 0U;
    }
    Kernel_EI( );
    if ( total == 0U )
    {
        this->transmit( "ThreadMonitor: no samples\r\n" );
        return;
    }
    for ( i = 0U ; i < this->threadCount ; i++ )
    {
        sprintf( label, "Thread%02u [%.20s]: ",
                 ( unsigned int )i, this->threads[ i ].name );
        Profiler_SendRate( this, label, samples[ i ], total );
    }
    Profiler_SendRate( this, "Idle:     ", samples[ PROFILER_IDLE_INDEX ], total );
    Profiler_SendRate( this, "CPU:      ", total - samples[ PROFILER_IDLE_INDEX ], total );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Run
-------------------------------------------------------------------------------------------------*/
void    Profiler_Run( void )
{
    Profiler *this = profiler;

    for ( ; ; )
    {
        if ( Kernel_Wait( MONITOR_REPORT_TICKS ) != KERNEL_OK )
        {
            Kernel_Fail( );
            return;
        }
        Profiler_Report( this );
    }
}
