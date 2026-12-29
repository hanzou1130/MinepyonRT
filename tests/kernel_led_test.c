#include <assert.h>
#include <setjmp.h>
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "LED17.h"
#include "OSTM.h"
#include "TAUJ.h"

#include "../src/Kernel/Kernel.c"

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
static uint8 peripheralsStopped;
static RLIN3 serial;

/*-------------------------------------------------------------------------------------------------
    RIIC0_Stop
-------------------------------------------------------------------------------------------------*/
RIIC_Result RIIC0_Stop( void )
{
    assert( peripheralsStopped == 0U );
    peripheralsStopped = 1U;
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
    return 0U;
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
    ( void )psw;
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

    Kernel_Init( );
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
    assert( Kernel_Sleep( & serial ) == KERNEL_OK );
    assert( peripheralsStopped == 2U );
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
    return 0;
}
