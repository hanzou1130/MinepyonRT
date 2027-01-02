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
TCB *volatile ExeThread;
TCB idleThread;
static uint32 mockPsw;
static uint32 counter;
static uint32 starts;
static uint32 stops;
static uint32 waits;
static uint32 messages;
static uint32 expectedMessages;
static const char **expectedLines;
static uint8 accountOnTransmit;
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
    assert( ( this == &monitor.timer && unit == 0U && channel == 3U )
            || ( this == &monitor.timingTimer && unit == 3U && channel == 0U ) );
    this->base = 0UL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ *this, uint64 periodMs )
{
    assert( ( this == &monitor.timer && periodMs == ( uint64 )KERNEL_TIME_SLICE_MS * 100U )
            || ( this == &monitor.timingTimer && periodMs == 1U ) );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetReload
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetReload( TAUJ *this, uint32 reload )
{
    assert( this == &monitor.timingTimer && reload == 0xFFFFFFFFUL );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_StartInput
-------------------------------------------------------------------------------------------------*/
void TAUJ_StartInput( TAUJ *this )
{
    assert( this == &monitor.timingTimer );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetCounter
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetCounter( TAUJ *this )
{
    assert( this == &monitor.timingTimer );
    return counter;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_WaitUs
-------------------------------------------------------------------------------------------------*/
uint8 TAUJ_WaitUs( TAUJ *this, uint32 us )
{
    assert( this == &monitor.timingTimer && us != 0U );
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ *this )
{
    assert( this == &monitor.timer );
    starts++;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ *this )
{
    assert( this == &monitor.timer || this == &monitor.timingTimer );
    stops++;
}

/*-------------------------------------------------------------------------------------------------
    LED_Constructor
-------------------------------------------------------------------------------------------------*/
void LED_Constructor( LED *this, uint8 channel, uint8 pin )
{
    assert( this == &monitor.led && channel == 8U && pin == 5U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InternalRunning
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_InternalRunning( void )
{
    return 1U;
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
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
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
    if ( accountOnTransmit != 0U )
    {
        accountOnTransmit = 0U;
        Kernel_DI( );
        counter -= 50U;
        Profiler_Account( &monitor, 2U );
        Kernel_EI( );
    }
}

/*-------------------------------------------------------------------------------------------------
    ReportExtra
-------------------------------------------------------------------------------------------------*/
static void ReportExtra( void ( *transmit )( const char *text ) )
{
    transmit( "ENC: +1\r\n" );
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
    static const char *empty[ ] = { "ThreadMonitor: no elapsed time\r\n" };
    static const char *emptyWithReport[ ] =
    {
        "ThreadMonitor: no elapsed time\r\n",
        "ENC: +1\r\n"
    };

    Profiler_Constructor( &monitor );
    monitorThreads[ 0 ].name = "ThreadA";
    monitorThreads[ 1 ].name = "ThreadADC";
    monitorThreads[ 2 ].name = "Profiler_Run";
    assert( Profiler_Initialize( &monitor, monitorThreads, 3U ) == KERNEL_OK );
    Profiler_Configure( &monitor , Transmit , NULL );
    counter = 1000U;
    Profiler_Start( &monitor );
    counter = 900U;
    Profiler_Account( &monitor, 0U );
    counter = 800U;
    Profiler_Account( &monitor, 1U );
    counter = 700U;
    Profiler_Account( &monitor, PROFILER_IDLE_INDEX );
    ExeThread = &monitorThreads[ 2 ];
    accountOnTransmit = 1U;
    RunReport( mixed, 5U );
    assert( monitor.elapsed[ 2 ] == 50U );
    RunReport( busy, 5U );
    assert( monitor.elapsed[ 2 ] == 0U );
    RunReport( empty, 1U );
    Profiler_Configure( &monitor , Transmit , ReportExtra );
    RunReport( emptyWithReport , 2U );
    Profiler_Configure( &monitor , Transmit , NULL );
    ExeThread = &idleThread;
    counter -= 100U;
    RunReport( idle, 5U );
    assert( monitor.elapsed[ PROFILER_IDLE_INDEX ] == 0U );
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
    assert( Profiler_Initialize( &monitor, monitorThreads, 1U ) == KERNEL_OK );
    ExeThread = &monitorThreads[ 0 ];
    counter = 1000U;
    Profiler_Start( &monitor );
    counter = 900U;
    Profiler_Stop( &monitor );
    assert( monitor.timerActive == 0U && monitor.elapsed[ 0 ] == 100U );
    assert( starts == 1U && stops == 2U && mockPsw == 0U );
    counter = 500U;
    Profiler_Account( &monitor, 0U );
    assert( monitor.elapsed[ 0 ] == 100U );
    Profiler_Wakeup( &monitor );
    counter = 450U;
    Profiler_Account( &monitor, 0U );
    assert( monitor.elapsed[ 0 ] == 150U && monitor.timerActive != 0U );
    assert( starts == 2U && monitorLocked == 0U && mockPsw == 0U );
    Profiler_Destructor( &monitor );
    assert( stops == 4U && monitor.timerActive == 0U );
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
