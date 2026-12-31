#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "TAUJ.h"

#define TAUJ_CHANNEL_MASK 0x08U

typedef union
{
    uint32 words[ 44 ];
    uint16 halves[ 88 ];
    uint8 bytes[ 176 ];
} RegisterBank;
static RegisterBank banks[ 4 ];
static uint16 interruptControls[ 285 ];
#define registers banks[ 0 ]
#define tauj2Status banks[ 2 ].bytes[ 0x50 ]
#define interruptControl interruptControls[ 83 ]
static uint32 clockCommand;
static uint32 clockStatus;
static uint32 clockSelect;
static uint32 clockSelectActive = 2U;
static uint32 clockDivider;
static uint32 clockDividerActive = 1U;
static uint8 followTriggers = 1U;
static uint32 elapsedTicks;
static uint32 failCount;
static ICU_CCALLBACK icuCallbacks[ ICU_CHANNEL_MAX ];
static void *icuContexts[ ICU_CHANNEL_MAX ];
static uint32 interruptDepth;
static uint32 callbackCount;
static uint8 failClearRequest;

#define ASSERT_TAUJ_SUCCESS( operation ) \
    do \
    { \
        uint32 previousFailures = failCount; \
        operation; \
        assert( failCount == previousFailures ); \
    } while ( 0 )
#define ASSERT_TAUJ_FAILURE( operation ) \
    do \
    { \
        uint32 previousFailures = failCount; \
        operation; \
        assert( failCount == previousFailures + 1U ); \
    } while ( 0 )

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    interruptDepth++;
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
    assert( interruptDepth != 0U );
    interruptDepth--;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel, ICU_CCALLBACK callback, void *context )
{
    assert( channel < 285U );
    icuCallbacks[ channel ] = callback;
    icuContexts[ channel ] = context;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Enable( uint16 channel )
{
    assert( channel < 285U && icuCallbacks[ channel ] != NULL );
    interruptControls[ channel ] = ( uint16 )( ( interruptControls[ channel ] | 0x0040U ) & ~0x0080U );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel < 285U );
    interruptControls[ channel ] |= 0x0080U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel < 285U );
    if ( failClearRequest != 0U )
    {
        KernelFail( );
        return ICU_RESULT_UNSUPPORTED;
    }
    interruptControls[ channel ] &= ( uint16 )~0x1000U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Register8
-------------------------------------------------------------------------------------------------*/
static volatile uint8 * Register8( uint32 address )
{
    static const uint32 bases[ 4 ] = { 0xFFE50000UL, 0xFFE51000UL, 0xFFE50100UL, 0xFFE51100UL };
    RegisterBank *bank;
    uint32 offset;
    uint8 unit;
    uint8 channel;
    uint8 mask;

    for ( unit = 0U; unit < 4U; unit++ )
    {
        if ( address >= bases[ unit ] && address < bases[ unit ] + 0xB0UL )
        {
            break;
        }
    }
    assert( unit < 4U );
    bank = &banks[ unit ];
    offset = address - bases[ unit ];
    if ( offset == 0x50U && followTriggers != 0U )
    {
        for ( channel = 0U; channel < 4U; channel++ )
        {
            mask = ( uint8 )( 1U << channel );
            if ( ( bank->bytes[ 0x54 ] & mask ) != 0U )
            {
                elapsedTicks = 0U;
                if ( ( bank->halves[ ( 0x80U + channel * 4U ) / 2U ] & 1U ) != 0U &&
                     ( bank->bytes[ 0x60 ] & mask ) != 0U &&
                     ( bank->bytes[ 0x98 ] & mask ) == 0U &&
                     ( bank->bytes[ 0x9C ] & mask ) == 0U )
                {
                    bank->bytes[ 0x5C ] ^= mask;
                }
            }
        }
        bank->bytes[ 0x50 ] |= bank->bytes[ 0x54 ];
        bank->bytes[ 0x50 ] &= ( uint8 )~bank->bytes[ 0x58 ];
        bank->bytes[ 0x54 ] = 0U;
        bank->bytes[ 0x58 ] = 0U;
    }
    return &bank->bytes[ offset ];
}

/*-------------------------------------------------------------------------------------------------
    Register16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 * Register16( uint32 address )
{
    static const uint32 bases[ 4 ] = { 0xFFE50000UL, 0xFFE51000UL, 0xFFE50100UL, 0xFFE51100UL };
    uint8 unit;

    if ( address >= 0xFFFFB000UL && address < 0xFFFFB000UL + 285UL * 2UL )
    {
        return &interruptControls[ ( address - 0xFFFFB000UL ) / 2UL ];
    }
    for ( unit = 0U; unit < 4U; unit++ )
    {
        if ( address >= bases[ unit ] && address < bases[ unit ] + 0xB0UL )
        {
            return &banks[ unit ].halves[ ( address - bases[ unit ] ) / 2U ];
        }
    }
    assert( 0 );
    return NULL;
}

/*-------------------------------------------------------------------------------------------------
    Register32
-------------------------------------------------------------------------------------------------*/
static volatile uint32 * Register32( uint32 address )
{
    static const uint32 bases[ 4 ] = { 0xFFE50000UL, 0xFFE51000UL, 0xFFE50100UL, 0xFFE51100UL };
    uint8 unit;

    switch ( address )
    {
        case 0xFFF80000UL: return &clockCommand;
        case 0xFFF80004UL: return &clockStatus;
        case 0xFFF82100UL: return &clockSelect;
        case 0xFFF82108UL: return &clockSelectActive;
        case 0xFFF82200UL: return &clockDivider;
        case 0xFFF82208UL: return &clockDividerActive;
        default:
            for ( unit = 0U; unit < 4U; unit++ )
            {
                if ( address >= bases[ unit ] && address < bases[ unit ] + 0xB0UL )
                {
                    return &banks[ unit ].words[ ( address - bases[ unit ] ) / 4U ];
                }
            }
            assert( 0 );
            return NULL;
    }
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( *Register8( address ) )
#define REG16( address ) ( *Register16( address ) )
#define REG32( address ) ( *Register32( address ) )
#include "../src/MCAL/TAUJ/TAUJ.c"

/*-------------------------------------------------------------------------------------------------
    AdvanceTimer
-------------------------------------------------------------------------------------------------*/
static void AdvanceTimer( uint32 ticks )
{
    uint32 period = registers.words[ 0x0C / 4 ] + 1U;

    assert( ( registers.bytes[ 0x50 ] & TAUJ_CHANNEL_MASK ) != 0U );
    assert( ( registers.bytes[ 0x60 ] & TAUJ_CHANNEL_MASK ) != 0U );
    assert( ( registers.bytes[ 0x98 ] & TAUJ_CHANNEL_MASK ) == 0U );
    assert( ( registers.bytes[ 0x9C ] & TAUJ_CHANNEL_MASK ) == 0U );
    elapsedTicks += ticks;
    while ( elapsedTicks >= period )
    {
        elapsedTicks -= period;
        registers.bytes[ 0x5C ] ^= TAUJ_CHANNEL_MASK;
    }
}

/*-------------------------------------------------------------------------------------------------
    TestUnitChannels
-------------------------------------------------------------------------------------------------*/
static void TestUnitChannels( void )
{
    static const uint32 expectedBases[ 4 ] = { 0xFFE50000UL, 0xFFE51000UL, 0xFFE50100UL, 0xFFE51100UL };
    static const uint16 expectedInterrupts[ 4 ] = { 80U, 168U, 277U, 281U };
    TAUJ timer;
    TAUJ second;
    uint8 unit;
    uint8 channel;
    uint8 mask;
    uint8 other;
    uint32 ticksPerMs;
    uint32 failures;

    followTriggers = 1U;
    for ( unit = 0U; unit < 4U; unit++ )
    {
        for ( channel = 0U; channel < 4U; channel++ )
        {
            memset( banks, 0, sizeof( banks ) );
            memset( interruptControls, 0, sizeof( interruptControls ) );
            mask = ( uint8 )( 1U << channel );
            ticksPerMs = ( unit & 1U ) == 0U ? 1000UL : 5000UL;
            interruptControls[ expectedInterrupts[ unit ] + channel ] = 0x1041U;
            banks[ unit ].bytes[ 0x60 ] = 0x0FU;
            banks[ unit ].bytes[ 0x5C ] = 0x0FU;
            banks[ unit ].bytes[ 0x98 ] = 0x0FU;
            banks[ unit ].bytes[ 0x9C ] = 0x0FU;
            banks[ unit ].bytes[ 0x64 ] = 0x0FU;
            banks[ unit ].bytes[ 0xA0 ] = 0x0FU;
            banks[ unit ].bytes[ 0xA4 ] = 0x0FU;
            TAUJ_Constructor( &timer, unit, channel );
            assert( timer.baseAddress == expectedBases[ unit ] );
            clockStatus = ( unit & 1U ) != 0U ? 1U : 0U;
            ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 400ULL ) );
            assert( banks[ unit ].words[ channel ] == 400UL * ticksPerMs - 1UL );
            assert( banks[ unit ].halves[ ( 0x80U + channel * 4U ) / 2U ] == 0x8001U );
            assert( banks[ unit ].bytes[ 0x20U + channel * 4U ] == 0U );
            assert( banks[ unit ].halves[ 0x90U / 2U ] == 0x0400U );
            assert( banks[ unit ].bytes[ 0x60 ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( banks[ unit ].bytes[ 0x5C ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( banks[ unit ].bytes[ 0x98 ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( banks[ unit ].bytes[ 0x9C ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( banks[ unit ].bytes[ 0x64 ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( banks[ unit ].bytes[ 0xA0 ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( banks[ unit ].bytes[ 0xA4 ] == ( uint8 )( 0x0FU & ~mask ) );
            assert( interruptControls[ expectedInterrupts[ unit ] + channel ] == 0x10C1U );
            for ( other = 0U; other < 4U; other++ )
            {
                if ( other != unit )
                {
                    assert( banks[ other ].words[ channel ] == 0U );
                }
                if ( other != channel )
                {
                    assert( interruptControls[ expectedInterrupts[ unit ] + other ] == 0U );
                }
            }
            ASSERT_TAUJ_SUCCESS( TAUJ_Start( &timer ) );
            assert( ( banks[ unit ].bytes[ 0x50 ] & mask ) != 0U );
            ASSERT_TAUJ_SUCCESS( TAUJ_Stop( &timer ) );
            assert( ( banks[ unit ].bytes[ 0x50 ] & mask ) == 0U );
            assert( interruptControls[ expectedInterrupts[ unit ] + channel ] == 0x00C1U );
        }
    }

    clockStatus = 0U;
    memset( banks, 0, sizeof( banks ) );
    banks[ 0 ].bytes[ 0x50 ] = 1U;
    TAUJ_Constructor( &timer, 2U, 0U );
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 10ULL ) );
    TAUJ_Constructor( &timer, 1U, 0U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 10ULL ) );
    memset( banks, 0, sizeof( banks ) );
    TAUJ_Constructor( &timer, 1U, 0U );
    TAUJ_Constructor( &second, 1U, 3U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 10ULL ) );
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &second, 20ULL ) );
    ASSERT_TAUJ_SUCCESS( TAUJ_Start( &timer ) );
    ASSERT_TAUJ_SUCCESS( TAUJ_Start( &second ) );
    assert( ( banks[ 1 ].bytes[ 0x50 ] & 0x09U ) == 0x09U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Stop( &timer ) );
    assert( ( banks[ 1 ].bytes[ 0x50 ] & 0x09U ) == 0x08U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Stop( &second ) );

    TAUJ_Constructor( &timer, 1U, 0U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 858993ULL ) );
    assert( banks[ 1 ].words[ 0 ] == 4294964999UL );
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 858994ULL ) );
    failures = failCount;
    TAUJ_Constructor( &timer, 4U, 0U );
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 1ULL ) );
    ASSERT_TAUJ_FAILURE( TAUJ_Start( &timer ) );
    TAUJ_Constructor( &timer, 0U, 4U );
    ASSERT_TAUJ_FAILURE( TAUJ_Stop( &timer ) );
    assert( failCount == failures + 3U );
}

/*-------------------------------------------------------------------------------------------------
    TimerCallback
-------------------------------------------------------------------------------------------------*/
static void TimerCallback( void *context )
{
    TAUJ *timer = context;

    assert( banks[ timer->unit ].bytes[ 0x40U + timer->channel * 4U ] == 1U );
    callbackCount++;
}

/*-------------------------------------------------------------------------------------------------
    TestTimerApi
-------------------------------------------------------------------------------------------------*/
static void TestTimerApi( void )
{
    static const uint16 expectedInterrupts[ 4 ] = { 80U, 168U, 277U, 281U };
    TAUJ timer;
    uint8 unit;
    uint8 channel;
    uint16 interruptChannel;
    uint32 failures;

    followTriggers = 1U;
    clockStatus = 0U;
    for ( unit = 0U; unit < 4U; unit++ )
    {
        for ( channel = 0U; channel < 4U; channel++ )
        {
            memset( banks, 0, sizeof( banks ) );
            interruptChannel = ( uint16 )( expectedInterrupts[ unit ] + channel );
            interruptControls[ interruptChannel ] = 0x1000U;
            TAUJ_Constructor( &timer, unit, channel );
            ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 10ULL ) );
            banks[ unit ].words[ 4U + channel ] = 0x12345678UL;
            assert( TAUJ_GetCounter( &timer ) == 0x12345678UL );
            ASSERT_TAUJ_SUCCESS( TAUJ_SetReload( &timer, 0xABCDEF01UL ) );
            assert( TAUJ_GetReload( &timer ) == 0xABCDEF01UL );
            ASSERT_TAUJ_SUCCESS( TAUJ_SetMode( &timer, 0x8001U, 2U ) );
            assert( banks[ unit ].halves[ ( 0x80U + channel * 4U ) / 2U ] == 0x8001U );
            assert( banks[ unit ].bytes[ 0x20U + channel * 4U ] == 2U );
            assert( TAUJ_IsRunning( &timer ) == 0U );

            ASSERT_TAUJ_SUCCESS( TAUJ_SetCallback( &timer, TimerCallback, &timer ) );
            assert( interruptDepth == 0U && icuCallbacks[ interruptChannel ] != NULL );
            assert( icuContexts[ interruptChannel ] == &timer );
            assert( ( interruptControls[ interruptChannel ] & 0x1080U ) == 0U );
            failures = callbackCount;
            icuCallbacks[ interruptChannel ]( icuContexts[ interruptChannel ] );
            assert( callbackCount == failures + 1U );

            ASSERT_TAUJ_SUCCESS( TAUJ_Start( &timer ) );
            assert( TAUJ_IsRunning( &timer ) != 0U );
            ASSERT_TAUJ_FAILURE( TAUJ_SetMode( &timer, 0U, 0U ) );
            assert( banks[ unit ].halves[ ( 0x80U + channel * 4U ) / 2U ] == 0x8001U );
            ASSERT_TAUJ_SUCCESS( TAUJ_SetReload( &timer, 123U ) );
            assert( TAUJ_GetReload( &timer ) == 123U );
            ASSERT_TAUJ_SUCCESS( TAUJ_Stop( &timer ) );
            assert( TAUJ_IsRunning( &timer ) == 0U );
            assert( ( interruptControls[ interruptChannel ] & 0x0080U ) != 0U );
            ASSERT_TAUJ_SUCCESS( TAUJ_Start( &timer ) );
            assert( ( interruptControls[ interruptChannel ] & 0x0080U ) == 0U );
            ASSERT_TAUJ_SUCCESS( TAUJ_Destructor( &timer ) );
            assert( ( interruptControls[ interruptChannel ] & 0x0080U ) != 0U );
            assert( icuCallbacks[ interruptChannel ] == NULL && icuContexts[ interruptChannel ] == NULL );
            assert( timer.baseAddress == 0UL && timer.callback == NULL && timer.context == NULL );
        }
    }

    TAUJ_Constructor( &timer, 1U, 0U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 1ULL ) );
    failClearRequest = 1U;
    ASSERT_TAUJ_FAILURE( TAUJ_SetCallback( &timer, TimerCallback, &timer ) );
    assert( interruptDepth == 0U && timer.callback == NULL && icuCallbacks[ 168 ] == NULL );
    assert( ( interruptControls[ 168 ] & 0x0080U ) != 0U );
    failClearRequest = 0U;
    ASSERT_TAUJ_SUCCESS( TAUJ_SetCallback( &timer, TimerCallback, &timer ) );
    ASSERT_TAUJ_SUCCESS( TAUJ_Stop( &timer ) );
    failClearRequest = 1U;
    ASSERT_TAUJ_FAILURE( TAUJ_Start( &timer ) );
    assert( ( banks[ 1 ].bytes[ 0x50 ] & 1U ) == 0U );
    assert( ( interruptControls[ 168 ] & 0x0080U ) != 0U );
    failClearRequest = 0U;
    ASSERT_TAUJ_SUCCESS( TAUJ_SetCallback( &timer, NULL, NULL ) );
    assert( icuCallbacks[ 168 ] == NULL && ( interruptControls[ 168 ] & 0x0080U ) != 0U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Start( &timer ) );
    assert( ( interruptControls[ 168 ] & 0x0080U ) != 0U );
    ASSERT_TAUJ_SUCCESS( TAUJ_Destructor( &timer ) );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    TAUJ timer;
    TAUJ empty = { 0U };
    TAUJ *this = &timer;
    uint32 base = TAUJ0_BASE;

    memset( &registers, 0, sizeof( registers ) );
    TAUJ_TPS = 0xFFFFU;
    TAUJ_TOE = 0x07U;
    TAUJ_TO = 0x05U;
    interruptControl = 0x0041U;

    ASSERT_TAUJ_FAILURE( TAUJ_Stop( &empty ) );
    TAUJ_Constructor( &timer, 0U, 3U );
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 0ULL ) );
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 4294968ULL ) );
    tauj2Status = 1U;
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 400ULL ) );
    tauj2Status = 0U;
    registers.bytes[ 0x50 ] = 1U;
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 400ULL ) );
    registers.bytes[ 0x50 ] = 0U;

    clockStatus = 1U;
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 400ULL ) );
    clockStatus = 0U;
    clockSelectActive = 1U;
    ASSERT_TAUJ_FAILURE( TAUJ_Initialize( &timer, 400ULL ) );
    clockSelectActive = 2U;
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 4294967ULL ) );
    assert( TAUJ_CDR == 4294966999UL );
    ASSERT_TAUJ_SUCCESS( TAUJ_Initialize( &timer, 400ULL ) );
    assert( clockCommand == 0xA5U && clockSelect == 2U && clockDivider == 1U );
    assert( TAUJ_TPS == 0xF4FFU );
    assert( TAUJ_CMOR == 0x8001U && TAUJ_CDR == 399999UL );
    assert( TAUJ_TOE == 0x07U && interruptControl == 0x00C1U );
    assert( TAUJ_TO == 0x05U );

    ASSERT_TAUJ_SUCCESS( TAUJ_Start( &timer ) );
    assert( ( TAUJ_TE & TAUJ_CHANNEL_MASK ) != 0U );
    assert( TAUJ_TOE == 0x0FU );
    assert( TAUJ_TO == 0x0DU );
    AdvanceTimer( 399999U );
    assert( TAUJ_TO == 0x0DU );
    AdvanceTimer( 1U );
    assert( TAUJ_TO == 0x05U );
    AdvanceTimer( 399999U );
    assert( TAUJ_TO == 0x05U );
    AdvanceTimer( 1U );
    assert( TAUJ_TO == 0x0DU );
    ASSERT_TAUJ_FAILURE( TAUJ_Start( &timer ) );
    interruptControl = 0x1041U;
    ASSERT_TAUJ_SUCCESS( TAUJ_Stop( &timer ) );
    assert( interruptControl == 0x00C1U );
    assert( ( TAUJ_TE & TAUJ_CHANNEL_MASK ) == 0U );
    assert( TAUJ_TOE == 0x07U );
    assert( TAUJ_TO == 0x05U );
    followTriggers = 0U;
    ASSERT_TAUJ_FAILURE( TAUJ_Start( &timer ) );
    assert( ( TAUJ_TO & TAUJ_CHANNEL_MASK ) == 0U );
    registers.bytes[ 0x50 ] = TAUJ_CHANNEL_MASK;
    TAUJ_TO = ( uint8 )( TAUJ_TO | TAUJ_CHANNEL_MASK );
    ASSERT_TAUJ_FAILURE( TAUJ_Stop( &timer ) );
    assert( TAUJ_TOE == 0x07U );
    assert( ( TAUJ_TO & TAUJ_CHANNEL_MASK ) == 0U );
    assert( failCount != 0U );
    TestUnitChannels( );
    TestTimerApi( );
    return 0;
}
