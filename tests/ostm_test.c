#include <assert.h>
#include "type.h"
#include "OSTM.h"

static volatile uint32 testCmp;
static volatile uint16 testEic;
static volatile uint8 testTe;
static volatile uint8 testTs;
static volatile uint8 testTt;
static volatile uint8 testCtl;
static uint8 stopTimeout;
static uint8 startTimeout;
static uint32 failCount;

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

/*-------------------------------------------------------------------------------------------------
    TestCommonRegisters
-------------------------------------------------------------------------------------------------*/
static void TestCommonRegisters( void )
{
    uint8 bytes[ 2 ] = { 0U, 0U };
    uint16 half = 0U;
    uint32 word = 0U;
    uintptr address = ( uintptr )bytes;

    REG8( address++ ) = 0xA5U;
    REG16( ( uintptr )&half ) = 0xA55AU;
    REG32( ( uintptr )&word ) = 0xA55A1234UL;
    assert( address == ( uintptr )bytes + 1U && bytes[ 0 ] == 0xA5U && bytes[ 1 ] == 0U );
    assert( REG16( ( uintptr )&half ) == 0xA55AU );
    assert( REG32( ( uintptr )&word ) == 0xA55A1234UL );
}

/*-------------------------------------------------------------------------------------------------
    TestReg8
-------------------------------------------------------------------------------------------------*/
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

/*-------------------------------------------------------------------------------------------------
    TestReg16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 * TestReg16( uint32 address )
{
    assert( address == 0xFFFFB0A8UL );
    return & testEic;
}

/*-------------------------------------------------------------------------------------------------
    TestReg32
-------------------------------------------------------------------------------------------------*/
static volatile uint32 * TestReg32( uint32 address )
{
    assert( address == 0xFFD70000UL );
    return & testCmp;
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( * TestReg8( address ) )
#define REG16( address ) ( * TestReg16( address ) )
#define REG32( address ) ( * TestReg32( address ) )
#include "../src/MCAL/OSTM/OSTM.c"

/*-------------------------------------------------------------------------------------------------
    ResetRegisters
-------------------------------------------------------------------------------------------------*/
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

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    TestCommonRegisters( );
    ResetRegisters( );
    assert( OSTM0_Start( 59999UL ) == OSTM_RESULT_OK );
    assert( testTt == 1U && testTs == 1U );
    assert( testCtl == 0U && testCmp == 59999UL );
    assert( testEic == 0x0041U );
    testEic = 0x10C1U;
    OSTM0_ClearInterrupt( );
    assert( testEic == 0x00C1U );

    ResetRegisters( );
    assert( OSTM0_Stop( ) == OSTM_RESULT_OK );
    assert( testTt == 1U && testTs == 0U && testEic == 0x0081U );

    ResetRegisters( );
    stopTimeout = 1U;
    assert( OSTM0_Stop( ) == OSTM_RESULT_TIMEOUT );
    assert( testTt == 1U && ( testEic & 0x0080U ) != 0U );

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
    assert( failCount == 3U );
    return 0;
}
