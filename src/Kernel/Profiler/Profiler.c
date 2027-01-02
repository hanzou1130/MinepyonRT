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
#define MONITOR_TIMING_UNIT     3U
#define MONITOR_TIMING_CHANNEL  0U

#define MONITOR_LED_SLICE_COUNT 100ULL
#define MONITOR_REPORT_TICKS    1000U
#define MONITOR_RATE_SCALE      10000UL
#define MONITOR_TIMING_RELOAD   0xFFFFFFFFUL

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
    TAUJ_Constructor( &this->timingTimer, MONITOR_TIMING_UNIT, MONITOR_TIMING_CHANNEL );
    LED_Constructor ( &this->led   , MONITOR_LED_PORT   , MONITOR_LED_PIN       );
    this->mutex = unlocked;
    this->timerActive = 0U;
    this->threadCount = 0U;
    this->threads = NULL;
    this->timingPrevious = 0U;
    this->transmit = NULL;
    this->report = NULL;
    for ( i = 0U ; i <= KERNEL_MAX_THREADS ; i++ )
    {
        this->elapsed[ i ] = 0ULL;
    }
    profiler = this;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Destructor
-------------------------------------------------------------------------------------------------*/
void    Profiler_Destructor( Profiler *this )
{
    TAUJ_Stop( &this->timer );
    if ( this->timerActive != 0U )
    {
        TAUJ_Stop( &this->timingTimer );
        this->timerActive = 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Configure
-------------------------------------------------------------------------------------------------*/
void Profiler_Configure( Profiler *this , void ( *transmit )( const char *text ) ,
                         void ( *report )( void ( *transmit )( const char *text ) ) )
{
    this->transmit = transmit;
    this->report = report;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 Profiler_Initialize( Profiler *this, const struct _TCB *threads, uint8 threadCount )
{
    this->threadCount = threadCount;
    this->threads = threads;
    TAUJ_Initialize( &this->timer , ( uint64 )KERNEL_TIME_SLICE_MS * MONITOR_LED_SLICE_COUNT );
    TAUJ_Initialize( &this->timingTimer, 1ULL );
    TAUJ_SetReload( &this->timingTimer, MONITOR_TIMING_RELOAD );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Start
-------------------------------------------------------------------------------------------------*/
void    Profiler_Start( Profiler *this )
{
    TAUJ_Start( &this->timer );
    TAUJ_StartInput( &this->timingTimer );
    this->timingPrevious = TAUJ_GetCounter( &this->timingTimer );
    this->timerActive = 1U;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Stop
-------------------------------------------------------------------------------------------------*/
void    Profiler_Stop( Profiler *this )
{
    Kernel_DI( );
    if ( this->timerActive != 0U )
    {
        if ( ( Kernel_InternalRunning( ) != 0U )
             && ( ExeThread != NULL ) )
        {
            uint8 index = ExeThread == &idleThread ? PROFILER_IDLE_INDEX :
                          ( uint8 )( ExeThread - this->threads );
            Profiler_Account( this, index );
        }
        TAUJ_Stop( &this->timingTimer );
        this->timerActive = 0U;
    }
    TAUJ_Stop( &this->timer );
    Kernel_EI( );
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
    Kernel_DI( );
    Profiler_Start( this );
    Kernel_EI( );
    MutexUnlock ( &this->mutex );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_WaitUs
-------------------------------------------------------------------------------------------------*/
uint8 Profiler_WaitUs( Profiler *this, uint32 us )
{
    uint8 result = 0U;

    Kernel_DI( );
    if ( this->timerActive != 0U )
    {
        result = TAUJ_WaitUs( &this->timingTimer, us );
    }
    Kernel_EI( );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Account
-------------------------------------------------------------------------------------------------*/
void Profiler_Account( Profiler *this, uint8 index )
{
    if ( this->timerActive != 0U )
    {
        uint32 current = TAUJ_GetCounter( &this->timingTimer );
        uint32 elapsed = this->timingPrevious - current;

        this->elapsed[ index ] += elapsed;
        this->timingPrevious = current;
    }
}

/*-------------------------------------------------------------------------------------------------
    Profiler_SendRate
-------------------------------------------------------------------------------------------------*/
static void Profiler_SendRate( Profiler *this, const char *label, uint64 elapsed, uint64 total )
{
    char message[ 48 ];
    uint32 rate = ( uint32 )( elapsed * MONITOR_RATE_SCALE / total );

    sprintf( message, "%s%3lu.%02lu%%\r\n", label,
             ( unsigned long )( rate / 100U ), ( unsigned long )( rate % 100U ) );
    this->transmit( message );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Report
-------------------------------------------------------------------------------------------------*/
static void Profiler_Report( Profiler *this )
{
    uint64 elapsed[ KERNEL_MAX_THREADS + 1U ];
    uint64 total = 0ULL;
    uint8 i;
    char label[ 36 ];
    uint8 currentIndex;

    Kernel_DI( );
    currentIndex = ExeThread == &idleThread ? PROFILER_IDLE_INDEX :
                   ( uint8 )( ExeThread - this->threads );
    Profiler_Account( this, currentIndex );
    for ( i = 0U ; i <= KERNEL_MAX_THREADS ; i++ )
    {
        elapsed[ i ] = this->elapsed[ i ];
        total += elapsed[ i ];
        this->elapsed[ i ] = 0ULL;
    }
    Kernel_EI( );
    if ( total == 0U )
    {
        this->transmit( "ThreadMonitor: no elapsed time\r\n" );
        return;
    }
    for ( i = 0U ; i < this->threadCount ; i++ )
    {
        sprintf( label, "Thread%02u [%.20s]: ",
                 ( unsigned int )i, this->threads[ i ].name );
        Profiler_SendRate( this, label, elapsed[ i ], total );
    }
    Profiler_SendRate( this, "Idle:     ", elapsed[ PROFILER_IDLE_INDEX ], total );
    Profiler_SendRate( this, "CPU:      ", total - elapsed[ PROFILER_IDLE_INDEX ], total );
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
        if ( this->report != NULL )
        {
            this->report( this->transmit );
        }
    }
}
