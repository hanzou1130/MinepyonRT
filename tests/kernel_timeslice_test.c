#include <assert.h>
#include "type.h"
#include "CriticalPort.h"

#define KERNEL_TIME_SLICE_MS 3U
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "Debug.h"
#include "ThreadA.h"
#include "ThreadADC.h"
#include "LCD.h"
#include "MCAL.h"
#include "Mutex.h"
#include "LED.h"
#include "OSTM.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "TAUJ.h"
#include "ThreadINT.h"
#include "VDI.h"
#include "../src/Kernel/Kernel.c"
#include "../src/Kernel/Kernel_Priority.c"
#include "../src/Kernel/Interrupt.c"
#include "../src/Kernel/Profiler/Profiler.c"
#include "../src/Kernel/Mutex/MtxQueue.c"
#include "../src/Kernel/Mutex/Mutex.c"
#include "../src/Kernel/Mutex/MutexKernel.c"
#include "../src/Kernel/DLINK/DLINK.c"
#include "../src/Kernel/Queue/Queue.c"

static Kernel_Event constructorEvent;

#define currentThread ExeThread
#define Kernel_RemoveCurrentThread Kernel_RemoveExeThread
#define KernelStart Kernel_Start
#define KernelSchedule Kernel_Schedule

#include "kernel_test_stubs.h"

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Enter
-------------------------------------------------------------------------------------------------*/
uint32 CriticalPort_Enter( void )
{
    return 0x20U;
}

/*-------------------------------------------------------------------------------------------------
    CriticalPort_Leave
-------------------------------------------------------------------------------------------------*/
void CriticalPort_Leave( uint32 psw )
{
    assert( psw == 0x20U );
}

static uint32 taujStarts;
static uint32 taujStops;

void Debug_ConfigureApplication( void )
{
}

LCD *Debug_GetDisplay( void )
{
    return NULL;
}

uint32 LCD_Initialize( LCD *device )
{
    ( void )device;
    return RIIC_RESULT_OK;
}

uint32 LCD_Transmit( LCD *device , const char *text )
{
    ( void )device;
    ( void )text;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Constructor
-------------------------------------------------------------------------------------------------*/
void MCAL_Constructor( void )
{
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Deepstop
-------------------------------------------------------------------------------------------------*/
void MCAL_Deepstop( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    MCAL_Wakeup
-------------------------------------------------------------------------------------------------*/
void MCAL_Wakeup( void )
{
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Constructor
-------------------------------------------------------------------------------------------------*/
void RLIN3_Constructor( RLIN3 *device, uint8 unit )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Debug_Constructor
-------------------------------------------------------------------------------------------------*/
void Debug_Constructor( Debug *device, VDI *vdi )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_DebugConfigure
-------------------------------------------------------------------------------------------------*/
void Kernel_DebugConfigure( Debug *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Constructor
-------------------------------------------------------------------------------------------------*/
void RIIC_Constructor( RIIC *device, uint8 unit )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Constructor
-------------------------------------------------------------------------------------------------*/
void LCD_Constructor( LCD *device, RIIC *bus, uint8 address )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadA_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadA_Configure( void ( *transmit )( const char *text ), LCD *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadADC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadADC_Configure( LCD *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Configure( LCD *device )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Report
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Report( void ( *transmit )( const char *text ) )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadINT_Configure( LCD *device, void ( *deepstop )( void ) )
{
    assert( 0 );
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
    assert( ( unit == 0U && channel == 3U ) || ( unit == 3U && channel == 0U ) );
    this->base = 0UL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ * this, uint64 periodMs )
{
    ( void )this;
    ( void )periodMs;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ * this )
{
    ( void )this;
    taujStarts ++;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_StartInput
-------------------------------------------------------------------------------------------------*/
void TAUJ_StartInput( TAUJ *this )
{
    assert( this == &kernelProfiler.timingTimer );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetCounter
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetCounter( TAUJ *this )
{
    assert( this == &kernelProfiler.timingTimer );
    return 0xFFFFFFFFUL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetReload
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetReload( TAUJ *this, uint32 reload )
{
    assert( this == &kernelProfiler.timingTimer && reload == 0xFFFFFFFFUL );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ * this )
{
    ( void )this;
    taujStops ++;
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
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    return 0U;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    ( void )psw;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_ArchYield
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchYield( uint32 psw )
{
    ( void )psw;
}
/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
uint32 OSTM0_Start( uint32 compare )
{
    ( void )compare;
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
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( ExeThread == &threads[ 2 ] );

    threads[ 2 ].state = THREAD_SLEEPING;
    threads[ 2 ].wakeTick = 2U;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 0 ] );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 0 ] && threads[ 0 ].sliceRemaining == 2U );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 2 ] && threads[ 0 ].sliceRemaining == 1U );

    threads[ 2 ].state = THREAD_SLEEPING;
    threads[ 2 ].wakeTick = 100U;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( ExeThread == &threads[ 0 ] && threads[ 0 ].sliceRemaining == 1U );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 1 ] && threads[ 0 ].sliceRemaining == 3U );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 1 ] && threads[ 1 ].sliceRemaining == 2U );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 1 ] && threads[ 1 ].sliceRemaining == 1U );
    KernelTick( &frame );
    assert( ExeThread == &threads[ 0 ] && threads[ 1 ].sliceRemaining == 3U );

    threads[ 0 ].sliceRemaining = 1U;
    threads[ 0 ].state = THREAD_SLEEPING;
    threads[ 0 ].wakeTick = tickCount + 2U;
    Kernel_RemoveCurrentThread( );
    KernelSchedule( &frame );
    assert( threads[ 0 ].sliceRemaining == 3U && ExeThread == &threads[ 1 ] );
    KernelTick( &frame );
    KernelTick( &frame );
    assert( threads[ 0 ].state == THREAD_READY && threads[ 0 ].sliceRemaining == 3U );

    Kernel_Constructor( & constructorEvent );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 1U, "TestThread" ) == KERNEL_OK );
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    for ( i = 0U; i < 9U; i ++ )
    {
        assert( ExeThread == &threads[ 2 ] );
        threads[ 2 ].state = THREAD_SLEEPING;
        threads[ 2 ].wakeTick = tickCount + 1U;
        Kernel_RemoveCurrentThread( );
        KernelSchedule( &frame );
        assert( ExeThread == ( ( ( i / 3U ) % 2U ) == 0U ? &threads[ 0 ] : &threads[ 1 ] ) );
        KernelTick( &frame );
    }
    assert( ExeThread == &threads[ 2 ] && tickCount == 9U );

    Kernel_Constructor( & constructorEvent );
    taujStarts = 0U;
    taujStops = 0U;
    assert( Kernel_CreateThread( TestThread, 0U, "TestThread" ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    for ( i = 0U; i < 300U; i ++ )
    {
        KernelTick( &frame );
    }
    assert( taujStarts == 1U && taujStops == 0U );
    return 0;
}
