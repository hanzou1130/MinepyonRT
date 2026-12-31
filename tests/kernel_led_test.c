#include <assert.h>
#include <setjmp.h>
#include <string.h>
#include "type.h"
#include "Debug.h"
#include "ThreadA.h"
#include "ThreadADC.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "LCD2004.h"
#include "LED.h"
#include "MCAL.h"
#include "OSTM.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "TAUJ.h"
#include "ThreadINT.h"
#include "VDI.h"

#include "../src/Kernel/Kernel.c"
#include "../src/Kernel/Interrupt.c"
#include "../src/Kernel/Profiler/Profiler.c"
#include "../src/Kernel/Mutex/MtxQueue.c"
#include "../src/Kernel/Mutex/Mutex.c"

static Kernel_Event constructorEvent;

#define currentThread ExeThread
#define Kernel_RemoveCurrentThread Kernel_RemoveExeThread

static uint64 configuredPeriod;
static uint32 starts;
static uint32 stops;
static uint8 timerRunning;
static uint8 exitOnStop;
static jmp_buf failJump;
static uint32 ostmResult;
static uint8 startFailure;
static uint32 ostmStarts;
static uint32 ostmStops;
static uint32 wakeChecks;
static uint32 wakeAtCheck;
static uint32 deepstopCalls;
static uint32 clockChanges;
static uint8 peripheralsStopped;
static uint32 mockPsw;
static uint32 yieldFrame;
static RLIN3 serial;
static RIIC riic;
static Debug configuredDebug;
static LCD2004 configuredLcd;
static uint8 configurationStep;
static uint8 startupConfigure;
static uint32 startupLabels;

static void TestThread( void );

/*-------------------------------------------------------------------------------------------------
    TestTransmit
-------------------------------------------------------------------------------------------------*/
static void TestTransmit( const char *text )
{
    assert( text == NULL );
}

/*-------------------------------------------------------------------------------------------------
    TestReceive
-------------------------------------------------------------------------------------------------*/
static void TestReceive( const char *text )
{
    assert( text == NULL );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Constructor
-------------------------------------------------------------------------------------------------*/
void RLIN3_Constructor( RLIN3 *device, uint8 unit )
{
    assert( device == &serial && unit == UNIT0 && configurationStep++ == 0U );
}

/*-------------------------------------------------------------------------------------------------
    Debug_Constructor
-------------------------------------------------------------------------------------------------*/
void Debug_Constructor( Debug *device, VDI *vdi )
{
    assert( device == &configuredDebug && vdi == &serial.vdi && configurationStep++ == 1U );
    device->device = vdi;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_DebugConfigure
-------------------------------------------------------------------------------------------------*/
void Kernel_DebugConfigure( Debug *device, Debug_ReceiveHandler receive )
{
    assert( device == &configuredDebug && device->device == &serial.vdi );
    assert( receive == TestReceive && configurationStep++ == 2U );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Constructor
-------------------------------------------------------------------------------------------------*/
void RIIC_Constructor( RIIC *device, uint8 unit )
{
    assert( device == &riic && unit == UNIT1 && configurationStep++ == 3U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Constructor
-------------------------------------------------------------------------------------------------*/
void LCD_Constructor( LCD2004 *device, RIIC *bus, uint8 address )
{
    assert( device == &configuredLcd && bus == &riic && address == LCD_ADDRESS );
    assert( configurationStep++ == 4U );
    device->riic = bus;
}

/*-------------------------------------------------------------------------------------------------
    ThreadA_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadA_Configure( void ( *transmit )( const char *text ), LCD2004 *device )
{
    assert( transmit == TestTransmit && device == &configuredLcd && device->riic == &riic );
    assert( configurationStep++ == 7U );
}

/*-------------------------------------------------------------------------------------------------
    ThreadADC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadADC_Configure( LCD2004 *device )
{
    assert( device == &configuredLcd && device->riic == &riic );
    assert( configurationStep++ == 8U );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Configure( LCD2004 *device )
{
    assert( device == &configuredLcd && device->riic == &riic );
    assert( configurationStep++ == 9U );
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadINT_Configure( LCD2004 *device, void ( *deepstop )( void ) )
{
    assert( device == &configuredLcd && deepstop == TestThread );
    assert( configurationStep++ == 10U );
}

void Debug_ConfigureApplication( void )
{
    if ( startupConfigure != 0U )
    {
        Kernel_Configure( &serial, &configuredDebug, &riic, &configuredLcd,
                          TestTransmit, TestReceive, TestThread );
    }
}

LCD2004 *Debug_GetDisplay( void )
{
    return &configuredLcd;
}

uint32 LCD_Initialize( LCD2004 *device )
{
    assert( device == &configuredLcd && configurationStep++ == 6U );
    return RIIC_RESULT_OK;
}

uint32 LCD_Transmit( LCD2004 *device, uint8 row, const char *text )
{
    assert( device == &configuredLcd && row == 0U );
    assert( strcmp( text, "MinepyonRT" ) == 0 && configurationStep == 10U );
    startupLabels++;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Constructor
-------------------------------------------------------------------------------------------------*/
void MCAL_Constructor( void )
{
}

void STBC_ArmDeepstop( void )
{
    wakeChecks = 0U;
}

uint8 STBC_DeepstopPending( void )
{
    wakeChecks++;
    return ( uint8 )( wakeChecks == wakeAtCheck );
}

void STBC_DisarmDeepstop( void )
{
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Deepstop
-------------------------------------------------------------------------------------------------*/
void MCAL_Deepstop( void )
{
    deepstopCalls++;
    longjmp( failJump, 3 );
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Wakeup
-------------------------------------------------------------------------------------------------*/
void MCAL_Wakeup( void )
{
    assert( configurationStep++ == 5U );
}

uint8 CGC_PrepareDeepstop( void )
{
    clockChanges++;
    return 1U;
}

uint8 CGC_CancelDeepstop( void )
{
    clockChanges++;
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Stop
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Stop( RIIC * device )
{
    assert( device == &riic );
    assert( peripheralsStopped == 0U );
    peripheralsStopped = 1U;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Wakeup
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Wakeup( RIIC * device )
{
    assert( device == & riic );
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Stop
-------------------------------------------------------------------------------------------------*/
void RLIN3_Stop( RLIN3 * device )
{
    assert( device == & serial && peripheralsStopped == 1U );
    peripheralsStopped = 2U;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Resume
-------------------------------------------------------------------------------------------------*/
void RLIN3_Wakeup( RLIN3 * device )
{
    assert( device == & serial );
}

uint32 RLIN3_PrepareDeepstop( RLIN3 * device )
{
    assert( device == &serial && peripheralsStopped == 2U );
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    LED_Constructor
-------------------------------------------------------------------------------------------------*/
void LED_Constructor( LED *this, uint8 channel, uint8 pin )
{
    assert( this == &kernelProfiler.led && channel == 8U && pin == 5U );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ *this, uint8 unit, uint8 channel )
{
    assert( unit == 0U && channel == 3U );
    this->baseAddress = 0UL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ * this, uint64 periodMs )
{
    assert( this == &kernelProfiler.timer );
    configuredPeriod = periodMs;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ * this )
{
    assert( this == &kernelProfiler.timer );
    assert( timerRunning == 0U );
    timerRunning = 1U;
    starts ++;
    if ( startFailure != 0U )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ * this )
{
    assert( this == &kernelProfiler.timer );
    assert( timerRunning == 1U );
    timerRunning = 0U;
    stops ++;
    if ( exitOnStop != 0U )
    {
        longjmp( failJump, 1 );
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchInitFrame
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchInitFrame( uint32 * frame )
{
    ( void )frame;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchStart
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchStart( uint32 * frame )
{
    mockPsw = frame[ 31 ];
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    uint32 psw = mockPsw;

    mockPsw |= 0x20U;
    return psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    mockPsw = psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchYield
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchYield( uint32 psw )
{
    assert( mockPsw == ( psw | 0x20U ) );
    KernelSchedule( & yieldFrame );
    mockPsw = psw;
}

/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
uint32 OSTM0_Start( uint32 compare )
{
    ( void )compare;
    ostmStarts ++;
    return ostmResult;
}

uint32 OSTM0_Stop( void )
{
    ostmStops++;
    return OSTM_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    OSTM0_ClearInterrupt
-------------------------------------------------------------------------------------------------*/
void OSTM0_ClearInterrupt( void )
{
}

/*-------------------------------------------------------------------------------------------------
    TestThread
-------------------------------------------------------------------------------------------------*/
static void TestThread( void )
{
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    uint32 frame;
    uint32 i;

    startupConfigure = 1U;
    Kernel_Constructor( & constructorEvent );
    startupConfigure = 0U;
    assert( configurationStep == 10U && kernelProfiler.transmit == TestTransmit );
    assert( kernelSerial == &serial && kernelLcdBus == &riic );
    assert( threadCount == 2U );
    assert( startupLabels == 0U );
    assert( Kernel_CreateThread( TestThread, 0U ) == KERNEL_OK );
    startFailure = 1U;
    exitOnStop = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Start( );
        assert( 0 );
    }
    assert( starts == 1U && stops == 1U && timerRunning == 0U && ostmStarts == 0U );
    assert( startupLabels == 1U );
    exitOnStop = 0U;
    startFailure = 0U;
    Kernel_InterruptReset( );
    mockPsw = 0U;
    ostmResult = OSTM_RESULT_TIMEOUT;
    assert( Kernel_Start( ) == KERNEL_TIMER_ERROR );
    assert( starts == 2U && stops == 2U && timerRunning == 0U );
    ostmResult = OSTM_RESULT_OK;
    assert( Kernel_Start( ) == KERNEL_INVALID );
    assert( configuredPeriod == ( uint64 )KERNEL_TIME_SLICE_MS * 100U );
    assert( starts == 3U && stops == 2U && timerRunning == 1U );
    STBC_ArmDeepstop( );
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Deepstop( );
        assert( 0 );
    }
    assert( peripheralsStopped == 2U );
    assert( deepstopCalls == 1U && ostmStops == 1U && clockChanges == 1U );
    assert( kernelProfiler.timerActive == 0U && timerRunning == 0U && stops == 3U );
    Kernel_InterruptReset( );
    mockPsw = 0U;
    Profiler_Wakeup( &kernelProfiler );
    assert( timerRunning == 1U && starts == 4U );
    for ( i = 0U; i < 10U; i ++ )
    {
        KernelTick( &frame );
    }
    assert( starts == 4U && stops == 3U && timerRunning == 1U );
    assert( kernelProfiler.samples[ 0 ] == 10U && kernelProfiler.total == 10U );
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &idleThread );
    assert( starts == 4U && stops == 3U && timerRunning == 1U );
    KernelTick( &frame );
    assert( kernelProfiler.samples[ PROFILER_IDLE_INDEX ] == 1U && kernelProfiler.total == 11U );
    exitOnStop = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        KernelFail( );
        assert( 0 );
    }
    assert( stops == 4U && timerRunning == 0U );

    exitOnStop = 0U;
    Kernel_Constructor( & constructorEvent );
    assert( kernelProfiler.total == 0U && kernelProfiler.samples[ 0 ] == 0U &&
            kernelProfiler.samples[ PROFILER_IDLE_INDEX ] == 0U );
    assert( Kernel_CreateThread( TestThread, KERNEL_PRIORITY_LEVELS ) == KERNEL_INVALID );
    assert( Kernel_CreateThread( TestThread, 0U ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U ) == KERNEL_OK );
    assert( threads[ 0 ].state == THREAD_READY && threads[ 1 ].state == THREAD_READY );
    assert( Kernel_Start( ) == KERNEL_INVALID && ExeThread == & threads[ 0 ] );
    peripheralsStopped = 0U;
    wakeAtCheck = 1U;
    STBC_ArmDeepstop( );
    Kernel_Deepstop( );
    assert( wakeChecks == 1U && deepstopCalls == 1U && ostmStops == 1U );
    assert( peripheralsStopped == 0U );
    peripheralsStopped = 0U;
    wakeAtCheck = 2U;
    STBC_ArmDeepstop( );
    Kernel_Deepstop( );
    assert( wakeChecks == 2U && deepstopCalls == 1U && ostmStops == 1U );
    peripheralsStopped = 0U;
    wakeAtCheck = 3U;
    STBC_ArmDeepstop( );
    Kernel_Deepstop( );
    assert( wakeChecks == 3U && deepstopCalls == 1U && ostmStops == 2U && clockChanges == 3U );
    return 0;
}
