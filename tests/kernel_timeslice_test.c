#include <assert.h>
#include "type.h"

#define KERNEL_TIME_SLICE_MS 3U
#include "Kernel.h"
#include "Kernel_Internal.h"
#include "LED17.h"
#include "OSTM.h"
#include "TAUJ.h"
#include "../src/Kernel/Kernel.c"

static Kernel_Event constructorEvent;

#define currentThread ExeThread
#define Kernel_RemoveCurrentThread Kernel_RemoveExeThread

static uint32 taujStarts;
static uint32 taujStops;

/*-------------------------------------------------------------------------------------------------
    MCAL_Constructor
-------------------------------------------------------------------------------------------------*/
void MCAL_Constructor( void )
{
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
    ( void )this;
    ( void )periodMs;
    return TAUJ_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Start( TAUJ * this )
{
    ( void )this;
    taujStarts ++;
    return TAUJ_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Stop( TAUJ * this )
{
    ( void )this;
    taujStops ++;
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
    Kernel_ArchYield
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchYield( uint32 psw )
{
    ( void )psw;
}
/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
OSTM_Result OSTM0_Start( uint32 compare )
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
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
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
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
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
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    for ( i = 0U; i < 300U; i ++ )
    {
        KernelTick( &frame );
    }
    assert( taujStarts == 1U && taujStops == 0U );
    return 0;
}
