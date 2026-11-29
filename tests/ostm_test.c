#include <assert.h>
#include "type.h"

static volatile uint32 testCmp;
static volatile uint16 testEic;
static volatile uint8 testTe;
static volatile uint8 testTs;
static volatile uint8 testTt;
static volatile uint8 testCtl;
static uint8 stopTimeout;
static uint8 startTimeout;

static volatile uint8 * TestReg8( uint32 address )
{
    switch ( address )
    {
        case 0xFFD70010UL :
            testTe = ( testTt == 0U || stopTimeout != 0U ||
                      ( testTs != 0U && startTimeout == 0U ) ) ? 1U : 0U;
            return & testTe;
        case 0xFFD70014UL : return & testTs;
        case 0xFFD70018UL : return & testTt;
        case 0xFFD70020UL : return & testCtl;
        default : assert( 0 ); return & testTe;
    }
}

static volatile uint16 * TestReg16( uint32 address )
{
    assert( address == 0xFFFFB0A8UL );
    return & testEic;
}

static volatile uint32 * TestReg32( uint32 address )
{
    assert( address == 0xFFD70000UL );
    return & testCmp;
}

#define OSTM_REG8( address ) ( * TestReg8( address ) )
#define OSTM_REG16( address ) ( * TestReg16( address ) )
#define OSTM_REG32( address ) ( * TestReg32( address ) )
#include "../src/MCAL/OSTM.c"

static void ResetRegisters( void )
{
    testCmp = 0U;
    testEic = 0x1081U;
    testTe = 1U;
    testTs = 0U;
    testTt = 0U;
    testCtl = 0xFFU;
    stopTimeout = 0U;
    startTimeout = 0U;
}

int main( void )
{
    ResetRegisters( );
    assert( OSTM0_Start( 59999UL ) == OSTM_RESULT_OK );
    assert( testTt == 1U && testTs == 1U );
    assert( testCtl == 0U && testCmp == 59999UL );
    assert( testEic == 0x0041U );
    testEic = 0x10C1U;
    OSTM0_ClearInterrupt( );
    assert( testEic == 0x00C1U );

    ResetRegisters( );
    stopTimeout = 1U;
    assert( OSTM0_Start( 123U ) == OSTM_RESULT_TIMEOUT );
    assert( testTt == 1U && testTs == 0U );
    assert( testCmp == 0U && testEic == 0x1081U );

    ResetRegisters( );
    startTimeout = 1U;
    assert( OSTM0_Start( 123U ) == OSTM_RESULT_TIMEOUT );
    assert( testTt == 1U && testTs == 1U );
    assert( testCmp == 123U && testEic == 0x00C1U );
    return 0;
}
