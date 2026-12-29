#include <assert.h>
#include <setjmp.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "LED17.h"
#include "OSTM.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "TAUJ.h"
#include "VDI.h"

#include "../src/Kernel/Kernel.c"

static Kernel_Event constructorEvent;

#define currentThread ExeThread
#define Kernel_RemoveCurrentThread Kernel_RemoveExeThread

static uint64 configuredPeriod;
static uint32 starts;
static uint32 stops;
static uint8 timerRunning;
static uint8 exitOnStop;
static jmp_buf failJump;
static OSTM_Result ostmResult;
static TAUJ_Result startResult;
static uint32 ostmStarts;
static uint32 ostmStops;
static uint32 wakeChecks;
static uint32 wakeAtCheck;
static uint32 deepstopCalls;
static uint32 clockChanges;
static uint8 peripheralsStopped;
static uint32 mockPsw;
static uint32 yieldFrame;
static uint32 yieldCalls;
static RLIN3 serial;
static RIIC riic;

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

void STBC_Deepstop( void )
{
    deepstopCalls++;
    longjmp( failJump, 3 );
}

void STBC_Wakeup( void )
{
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
RIIC_Result RIIC_Stop( RIIC * device )
{
    assert( device == &riic );
    assert( peripheralsStopped == 0U );
    peripheralsStopped = 1U;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Resume
-------------------------------------------------------------------------------------------------*/
RIIC_Result RIIC_Resume( RIIC * device )
{
    assert( device == & riic );
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Stop
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Stop( RLIN3 * device )
{
    assert( device == & serial && peripheralsStopped == 1U );
    peripheralsStopped = 2U;
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Resume
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Resume( RLIN3 * device )
{
    assert( device == & serial );
    return VDI_OK;
}

uint32 RLIN3_PrepareDeepstop( RLIN3 * device )
{
    assert( device == &serial && peripheralsStopped == 2U );
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    LED17_Initialize
-------------------------------------------------------------------------------------------------*/
LED17_Result LED17_Initialize( void )
{
    return LED17_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ * this )
{
    this->initialized = 0U;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Initialize( TAUJ * this, uint64 periodMs )
{
    assert( this == &ledTimer );
    configuredPeriod = periodMs;
    return TAUJ_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Start( TAUJ * this )
{
    assert( this == &ledTimer );
    assert( timerRunning == 0U );
    timerRunning = 1U;
    starts ++;
    return startResult;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Stop( TAUJ * this )
{
    assert( this == &ledTimer );
    assert( timerRunning == 1U );
    timerRunning = 0U;
    stops ++;
    if ( exitOnStop != 0U )
    {
        longjmp( failJump, 1 );
    }
    return TAUJ_RESULT_OK;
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
    ( void )frame;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchLock
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchLock( void )
{
    return mockPsw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchUnlock
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchUnlock( uint32 psw )
{
    ( void )psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Yield
-------------------------------------------------------------------------------------------------*/
void Kernel_Yield( uint32 psw )
{
    assert( psw == mockPsw );
    yieldCalls ++;
    KernelSchedule( & yieldFrame );
}

/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
OSTM_Result OSTM0_Start( uint32 compare )
{
    ( void )compare;
    ostmStarts ++;
    return ostmResult;
}

OSTM_Result OSTM0_Stop( void )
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

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    startResult = TAUJ_RESULT_TIMEOUT;
    assert( KernelStart( ) == KERNEL_TIMER_ERROR );
    assert( starts == 1U && stops == 1U && timerRunning == 0U && ostmStarts == 0U );
    startResult = TAUJ_RESULT_OK;
    ostmResult = OSTM_RESULT_TIMEOUT;
    assert( KernelStart( ) == KERNEL_TIMER_ERROR );
    assert( starts == 2U && stops == 2U && timerRunning == 0U );
    ostmResult = OSTM_RESULT_OK;
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( configuredPeriod == ( uint64 )KERNEL_TIME_SLICE_MS * 100U );
    assert( starts == 3U && stops == 2U && timerRunning == 1U );
    STBC_ArmDeepstop( );
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Deepstop( &serial, &riic );
        assert( 0 );
    }
    assert( peripheralsStopped == 2U );
    assert( deepstopCalls == 1U && ostmStops == 1U && clockChanges == 1U );
    assert( ledTimerActive == 0U && timerRunning == 0U && stops == 3U );
    assert( Kernel_ResumeLedTimer( ) == KERNEL_OK );
    assert( ledTimerActive != 0U && timerRunning == 1U && starts == 4U );
    for ( i = 0U; i < 10U; i ++ )
    {
        KernelTick( &frame );
    }
    assert( starts == 4U && stops == 3U && timerRunning == 1U );
    ExeThread->state = THREAD_FINISHED;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &idleThread );
    assert( starts == 4U && stops == 3U && timerRunning == 1U );
    exitOnStop = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        KernelFail( );
        assert( 0 );
    }
    assert( stops == 4U && timerRunning == 0U );

    exitOnStop = 0U;
    Kernel_Constructor( & constructorEvent );
    assert( Kernel_ReleaseDeferred( ) == KERNEL_INVALID );
    assert( Kernel_CreateDeferred( TestThread, KERNEL_PRIORITY_LEVELS ) == KERNEL_INVALID );
    assert( Kernel_CreateDeferred( TestThread, 0U ) == KERNEL_OK );
    assert( Kernel_CreateDeferred( TestThread, 1U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID && running == 0U );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID && ExeThread == & threads[ 2 ] );
    assert( threads[ 0 ].state == THREAD_WAITING_STARTUP );
    assert( threads[ 1 ].state == THREAD_WAITING_STARTUP );
    threads[ 2 ].state = THREAD_WAITING_EVENT;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( & frame );
    assert( ExeThread == & idleThread );
    KernelTick( & frame );
    assert( ExeThread == & idleThread );
    threads[ 2 ].state = THREAD_READY;
    Kernel_PushThread( & threads[ 2 ] );
    KernelSchedule( & frame );
    mockPsw = 0x20U;
    assert( Kernel_ReleaseDeferred( ) == KERNEL_INVALID );
    assert( threads[ 0 ].state == THREAD_WAITING_STARTUP );
    mockPsw = 0U;
    assert( Kernel_ReleaseDeferred( ) == KERNEL_OK );
    assert( yieldCalls == 1U && ExeThread == & threads[ 0 ] );
    assert( threads[ 0 ].state == THREAD_READY && threads[ 1 ].state == THREAD_READY );
    assert( RdyQueue[ 1 ].head == & threads[ 2 ] && RdyQueue[ 1 ].tail == & threads[ 1 ] );
    assert( Kernel_ReleaseDeferred( ) == KERNEL_OK && yieldCalls == 1U );
    peripheralsStopped = 0U;
    wakeAtCheck = 1U;
    STBC_ArmDeepstop( );
    Kernel_Deepstop( &serial, &riic );
    assert( wakeChecks == 1U && deepstopCalls == 1U && ostmStops == 1U );
    assert( peripheralsStopped == 0U );
    peripheralsStopped = 0U;
    wakeAtCheck = 2U;
    STBC_ArmDeepstop( );
    Kernel_Deepstop( &serial, &riic );
    assert( wakeChecks == 2U && deepstopCalls == 1U && ostmStops == 1U );
    peripheralsStopped = 0U;
    wakeAtCheck = 3U;
    STBC_ArmDeepstop( );
    Kernel_Deepstop( &serial, &riic );
    assert( wakeChecks == 3U && deepstopCalls == 1U && ostmStops == 2U && clockChanges == 3U );
    return 0;
}
