#include <assert.h>
#include <setjmp.h>
#include <string.h>
#include "Profiler.h"
#include "LED.h"
#include "TAUJ.h"

#include "../src/Kernel/Profiler/Profiler.c"
#include "../src/Kernel/Interrupt.c"

static jmp_buf monitorJump;
static Profiler monitor;
static TCB monitorThreads[ 3 ];
static uint32 mockPsw;
static uint8 threadContext = 1U;
static uint8 initializeFailure;
static uint8 startFailure;
static uint8 stopFailure;
static uint32 starts;
static uint32 stops;
static uint32 waits;
static uint32 messages;
static uint32 expectedMessages;
static const char **expectedLines;
static uint8 sampleOnTransmit;
static uint8 waitFailure;
static uint8 monitorLocked;

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    assert( mutex == &monitor.mutex && mockPsw == 0U && monitorLocked == 0U );
    monitorLocked = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( mutex == &monitor.mutex && mockPsw == 0U && monitorLocked != 0U );
    monitorLocked = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ *this, uint8 unit, uint8 channel )
{
    assert( this == &monitor.timer );
    assert( unit == 0U && channel == 3U );
    this->baseAddress = 0UL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ *this, uint64 periodMs )
{
    assert( this == &monitor.timer );
    assert( periodMs == ( uint64 )KERNEL_TIME_SLICE_MS * 100U );
    if ( initializeFailure != 0U )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ *this )
{
    assert( this == &monitor.timer );
    assert( mockPsw == 0U );
    starts++;
    if ( startFailure != 0U )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ *this )
{
    assert( this == &monitor.timer );
    assert( mockPsw == 0U );
    stops++;
    if ( stopFailure != 0U )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    LED_Constructor
-------------------------------------------------------------------------------------------------*/
void LED_Constructor( LED *this, uint8 channel, uint8 pin )
{
    assert( this == &monitor.led && channel == 8U && pin == 5U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsThreadContext
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsThreadContext( void )
{
    return threadContext;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    uint32 previous = mockPsw;

    mockPsw |= 0x20U;
    return previous;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    mockPsw = psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 1000U && mockPsw == 0U );
    if ( waits++ != 0U )
    {
        longjmp( monitorJump, 2 );
    }
    return waitFailure != 0U ? KERNEL_INVALID : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    longjmp( monitorJump, 1 );
}

/*-------------------------------------------------------------------------------------------------
    Transmit
-------------------------------------------------------------------------------------------------*/
static void Transmit( const char *text )
{
    assert( mockPsw == 0U && messages < expectedMessages );
    assert( strcmp( text, expectedLines[ messages ] ) == 0 );
    messages++;
    if ( sampleOnTransmit != 0U )
    {
        sampleOnTransmit = 0U;
        Profiler_Record( &monitor, 2U );
    }
}

/*-------------------------------------------------------------------------------------------------
    RunReport
-------------------------------------------------------------------------------------------------*/
static void RunReport( const char **lines, uint32 count )
{
    int result;

    expectedLines = lines;
    expectedMessages = count;
    messages = 0U;
    waits = 0U;
    result = setjmp( monitorJump );
    if ( result == 0 )
    {
        Profiler_Run( );
        assert( 0 );
    }
    assert( result == 2 && messages == count && waits == 2U );
}

/*-------------------------------------------------------------------------------------------------
    TestRates
-------------------------------------------------------------------------------------------------*/
static void TestRates( void )
{
    static const char *mixed[ ] =
    {
        "Thread00 [ThreadA]:  33.33%\r\n",
        "Thread01 [ThreadADC]:  33.33%\r\n",
        "Thread02 [Profiler_Run]:   0.00%\r\n",
        "Idle:      33.33%\r\n",
        "CPU:       66.66%\r\n"
    };
    static const char *busy[ ] =
    {
        "Thread00 [ThreadA]:   0.00%\r\n",
        "Thread01 [ThreadADC]:   0.00%\r\n",
        "Thread02 [Profiler_Run]: 100.00%\r\n",
        "Idle:       0.00%\r\n",
        "CPU:      100.00%\r\n"
    };
    static const char *idle[ ] =
    {
        "Thread00 [ThreadA]:   0.00%\r\n",
        "Thread01 [ThreadADC]:   0.00%\r\n",
        "Thread02 [Profiler_Run]:   0.00%\r\n",
        "Idle:     100.00%\r\n",
        "CPU:        0.00%\r\n"
    };
    static const char *empty[ ] = { "ThreadMonitor: no samples\r\n" };

    Profiler_Constructor( &monitor );
    monitorThreads[ 0 ].name = "ThreadA";
    monitorThreads[ 1 ].name = "ThreadADC";
    monitorThreads[ 2 ].name = "Profiler_Run";
    assert( Profiler_Initialize( &monitor, monitorThreads, 3U ) == KERNEL_OK );
    Profiler_Configure( &monitor, Transmit );
    Profiler_Record( &monitor, 0U );
    Profiler_Record( &monitor, 1U );
    Profiler_Record( &monitor, PROFILER_IDLE_INDEX );
    sampleOnTransmit = 1U;
    RunReport( mixed, 5U );
    assert( monitor.total == 1U && monitor.samples[ 2 ] == 1U );
    RunReport( busy, 5U );
    assert( monitor.total == 0U );
    RunReport( empty, 1U );
    monitor.total = MONITOR_MAX_SAMPLES - 1U;
    monitor.samples[ PROFILER_IDLE_INDEX ] = MONITOR_MAX_SAMPLES - 1U;
    Profiler_Record( &monitor, PROFILER_IDLE_INDEX );
    Profiler_Record( &monitor, 0U );
    assert( monitor.total == MONITOR_MAX_SAMPLES && monitor.samples[ 0 ] == 0U );
    RunReport( idle, 5U );
    assert( monitor.total == 0U && monitor.samples[ PROFILER_IDLE_INDEX ] == 0U );
    waitFailure = 1U;
    waits = 0U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Run( );
        assert( 0 );
    }
    assert( waits == 1U );
}

/*-------------------------------------------------------------------------------------------------
    TestLedLifecycle
-------------------------------------------------------------------------------------------------*/
static void TestLedLifecycle( void )
{
    Profiler_Constructor( &monitor );
    initializeFailure = 1U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Initialize( &monitor, monitorThreads, 1U );
        assert( 0 );
    }
    assert( monitor.timerActive == 0U );
    initializeFailure = 0U;
    assert( Profiler_Initialize( &monitor, monitorThreads, 1U ) == KERNEL_OK );
    startFailure = 1U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Start( &monitor );
        assert( 0 );
    }
    assert( starts == 1U && stops == 0U && monitor.timerActive != 0U );
    assert( Profiler_Shutdown( &monitor ) == KERNEL_OK );
    assert( stops == 1U && monitor.timerActive == 0U );
    startFailure = 0U;
    assert( Profiler_Start( &monitor ) == KERNEL_OK );
    assert( Profiler_Stop( &monitor ) == KERNEL_OK && monitor.timerActive == 0U );
    assert( Profiler_Resume( &monitor ) == KERNEL_OK && monitor.timerActive != 0U );
    threadContext = 0U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Stop( &monitor );
        assert( 0 );
    }
    assert( monitor.timerActive != 0U && mockPsw == 0U );
    threadContext = 1U;
    stopFailure = 1U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Stop( &monitor );
        assert( 0 );
    }
    assert( monitor.timerActive != 0U && mockPsw == 0U && monitorLocked != 0U );
    stopFailure = 0U;
    assert( Profiler_Shutdown( &monitor ) == KERNEL_OK );
    assert( monitor.timerActive == 0U && starts == 3U && stops == 4U );
    monitorLocked = 0U;

    startFailure = 1U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Resume( &monitor );
        assert( 0 );
    }
    assert( monitor.timerActive != 0U && monitorLocked != 0U );
    startFailure = 0U;
    assert( Profiler_Shutdown( &monitor ) == KERNEL_OK );
    assert( monitor.timerActive == 0U && stops == 5U );
    monitorLocked = 0U;

    monitor.timerActive = 1U;
    stopFailure = 1U;
    if ( setjmp( monitorJump ) == 0 )
    {
        Profiler_Shutdown( &monitor );
        assert( 0 );
    }
    assert( monitor.timerActive == 0U && stops == 6U );
    assert( Profiler_Shutdown( &monitor ) == KERNEL_OK && stops == 6U );
    stopFailure = 0U;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    TestLedLifecycle( );
    TestRates( );
    return 0;
}
