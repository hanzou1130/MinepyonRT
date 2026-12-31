#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "ICU.h"

typedef union
{
    uint32 words[ 0x250U / 4U ];
    uint16 halves[ 0x250U / 2U ];
    uint8 bytes[ 0x250U ];
} RegisterBank;

static RegisterBank registers;
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
static void *contexts[ ICU_CHANNEL_MAX ];
static uint8 enabled[ ICU_CHANNEL_MAX ];
static uint16 failChannel = ICU_CHANNEL_MAX;
static uint32 callbackCount;

/*-------------------------------------------------------------------------------------------------
    TestNativeReg8
-------------------------------------------------------------------------------------------------*/
static void TestNativeReg8( void )
{
    uint8 bytes[ 2 ] = { 0U, 0xA5U };

    REG8( ( uintptr )&bytes[ 0 ] ) = 0x5AU;
    assert( bytes[ 0 ] == 0x5AU && bytes[ 1 ] == 0xA5U );
}

/*-------------------------------------------------------------------------------------------------
    Register8
-------------------------------------------------------------------------------------------------*/
static volatile uint8 *Register8( uint32 address )
{
    assert( address >= 0xFFE20000UL && address < 0xFFE20250UL );
    return &registers.bytes[ address - 0xFFE20000UL ];
}

/*-------------------------------------------------------------------------------------------------
    Register16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 *Register16( uint32 address )
{
    assert( address >= 0xFFE20000UL && address < 0xFFE20250UL );
    assert( ( address & 1U ) == 0U );
    return &registers.halves[ ( address - 0xFFE20000UL ) / 2U ];
}

#undef REG8
#undef REG16
#define REG8( address ) ( *Register8( address ) )
#define REG16( address ) ( *Register16( address ) )
#include "../src/MCAL/TAUD/TAUD.c"

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel, ICU_CCALLBACK callback, void *context )
{
    assert( channel < ICU_CHANNEL_MAX );
    if ( channel == failChannel )
    {
        return ICU_RESULT_INVALID;
    }
    callbacks[ channel ] = callback;
    contexts[ channel ] = context;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Enable( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX && callbacks[ channel ] != NULL );
    enabled[ channel ] = 1U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TimerCallback
-------------------------------------------------------------------------------------------------*/
static void TimerCallback( void )
{
    callbackCount++;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    static const uint16 primary[ TAUD_CHANNEL_MAX ] =
    {
        8U, 48U, 9U, 49U, 10U, 50U, 11U, 51U,
        12U, 52U, 13U, 53U, 14U, 54U, 15U, 55U
    };
    static const uint16 alternate[ TAUD_CHANNEL_MAX ] =
    {
        132U, ICU_CHANNEL_MAX, 158U, ICU_CHANNEL_MAX,
        133U, ICU_CHANNEL_MAX, 134U, ICU_CHANNEL_MAX,
        135U, ICU_CHANNEL_MAX, 159U, ICU_CHANNEL_MAX,
        160U, ICU_CHANNEL_MAX, 161U, ICU_CHANNEL_MAX
    };
    TAUD timer;
    uint8 channel;
    uint32 previousCount;

    TestNativeReg8( );
    for ( channel = 0U; channel < TAUD_CHANNEL_MAX; channel++ )
    {
        memset( &registers, 0, sizeof( registers ) );
        TAUD_InitConfig( &timer );
        timer.channel = channel;
        registers.bytes[ 0xC1U + channel * 4U ] = 0xA5U;
        timer.cmur = 0x1234U;
        TAUD_Constructor( &timer );
        assert( registers.bytes[ 0xC0U + channel * 4U ] == 0x34U );
        assert( registers.bytes[ 0xC1U + channel * 4U ] == 0xA5U );
        assert( s_taudInstance[ channel ] == &timer );
        TAUD_SetMode( &timer, 0x8001U, 0x1234U );
        assert( registers.halves[ ( 0x200U + channel * 4U ) / 2U ] == 0x8001U );
        assert( registers.bytes[ 0xC0U + channel * 4U ] == 0x34U );
        assert( registers.bytes[ 0xC1U + channel * 4U ] == 0xA5U );
        assert( timer.cmur == 0x34U );

        TAUD_SetCallback( &timer, TimerCallback );
        assert( enabled[ primary[ channel ] ] != 0U );
        assert( contexts[ primary[ channel ] ] == &s_taudInstance[ channel ] );
        registers.bytes[ 0x181U + channel * 4U ] = 0xA5U;
        previousCount = callbackCount;
        callbacks[ primary[ channel ] ]( contexts[ primary[ channel ] ] );
        assert( callbackCount == previousCount + 1U );
        assert( registers.bytes[ 0x180U + channel * 4U ] == 1U );
        assert( registers.bytes[ 0x181U + channel * 4U ] == 0xA5U );
        if ( alternate[ channel ] < ICU_CHANNEL_MAX )
        {
            assert( enabled[ alternate[ channel ] ] != 0U );
            callbacks[ alternate[ channel ] ]( contexts[ alternate[ channel ] ] );
            assert( callbackCount == previousCount + 2U );
        }
        TAUD_Destructor( &timer );
        assert( registers.halves[ 0x1C8U / 2U ] == ( uint16 )( 1U << channel ) );
        previousCount = callbackCount;
        callbacks[ primary[ channel ] ]( contexts[ primary[ channel ] ] );
        assert( callbackCount == previousCount );
    }

    TAUD_InitConfig( &timer );
    timer.channel = 0U;
    s_taudInstance[ 0 ] = &timer;
    enabled[ 8 ] = 0U;
    enabled[ 132 ] = 0U;
    failChannel = 8U;
    TAUD_SetCallback( &timer, TimerCallback );
    assert( enabled[ 8 ] == 0U && enabled[ 132 ] == 0U );
    return 0;
}
