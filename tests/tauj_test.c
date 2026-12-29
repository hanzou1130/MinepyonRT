#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "TAUJ.h"

static union
{
    uint32 words[ 44 ];
    uint16 halves[ 88 ];
    uint8 bytes[ 176 ];
} registers;
static uint8 tauj2Status;
static uint16 interruptControl;
static uint32 clockCommand;
static uint32 clockStatus;
static uint32 clockSelect;
static uint32 clockSelectActive = 2U;
static uint32 clockDivider;
static uint32 clockDividerActive = 1U;
static uint8 followTriggers = 1U;
static uint32 elapsedTicks;
static uint32 failCount;

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

/*-------------------------------------------------------------------------------------------------
    Register8
-------------------------------------------------------------------------------------------------*/
static volatile uint8 * Register8( uint32 address )
{
    if ( address == 0xFFE50150UL )
    {
        return &tauj2Status;
    }
    assert( address >= 0xFFE50000UL && address < 0xFFE500B0UL );
    if ( address == 0xFFE50050UL && followTriggers != 0U )
    {
        if ( ( registers.bytes[ 0x54 ] & 0x08U ) != 0U )
        {
            elapsedTicks = 0U;
            if ( ( registers.halves[ 0x8C / 2 ] & 1U ) != 0U &&
                 ( registers.bytes[ 0x60 ] & 0x08U ) != 0U &&
                 ( registers.bytes[ 0x98 ] & 0x08U ) == 0U &&
                 ( registers.bytes[ 0x9C ] & 0x08U ) == 0U )
            {
                registers.bytes[ 0x5C ] ^= 0x08U;
            }
        }
        registers.bytes[ 0x50 ] |= registers.bytes[ 0x54 ];
        registers.bytes[ 0x50 ] &= ( uint8 )~registers.bytes[ 0x58 ];
        registers.bytes[ 0x54 ] = 0U;
        registers.bytes[ 0x58 ] = 0U;
    }
    return &registers.bytes[ address - 0xFFE50000UL ];
}

/*-------------------------------------------------------------------------------------------------
    Register16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 * Register16( uint32 address )
{
    if ( address == 0xFFFFB0A6UL )
    {
        return &interruptControl;
    }
    assert( address >= 0xFFE50000UL && address < 0xFFE500B0UL );
    return &registers.halves[ ( address - 0xFFE50000UL ) / 2U ];
}

/*-------------------------------------------------------------------------------------------------
    Register32
-------------------------------------------------------------------------------------------------*/
static volatile uint32 * Register32( uint32 address )
{
    switch ( address )
    {
        case 0xFFF80000UL: return &clockCommand;
        case 0xFFF80004UL: return &clockStatus;
        case 0xFFF82100UL: return &clockSelect;
        case 0xFFF82108UL: return &clockSelectActive;
        case 0xFFF82200UL: return &clockDivider;
        case 0xFFF82208UL: return &clockDividerActive;
        default:
            assert( address >= 0xFFE50000UL && address < 0xFFE500B0UL );
            return &registers.words[ ( address - 0xFFE50000UL ) / 4U ];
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
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    TAUJ timer;
    TAUJ empty = { 0U, 0U };
    uint32 base = TAUJ0_BASE;

    memset( &registers, 0, sizeof( registers ) );
    TAUJ0_TPS = 0xFFFFU;
    TAUJ0_TOE = 0x07U;
    TAUJ0_TO = 0x05U;
    interruptControl = 0x0041U;

    assert( TAUJ_Stop( &empty ) == TAUJ_RESULT_INVALID );
    TAUJ_Constructor( &timer );
    assert( TAUJ_Start( &timer ) == TAUJ_RESULT_NOT_INITIALIZED );
    assert( TAUJ_Stop( &timer ) == TAUJ_RESULT_NOT_INITIALIZED );
    assert( TAUJ_Initialize( &timer, 0ULL ) == TAUJ_RESULT_INVALID );
    assert( TAUJ_Initialize( &timer, 4294968ULL ) == TAUJ_RESULT_INVALID );
    tauj2Status = 1U;
    assert( TAUJ_Initialize( &timer, 400ULL ) == TAUJ_RESULT_BUSY );
    tauj2Status = 0U;
    registers.bytes[ 0x50 ] = 1U;
    assert( TAUJ_Initialize( &timer, 400ULL ) == TAUJ_RESULT_BUSY );
    registers.bytes[ 0x50 ] = 0U;

    clockStatus = 1U;
    assert( TAUJ_Initialize( &timer, 400ULL ) == TAUJ_RESULT_ERROR );
    assert( TAUJ_Start( &timer ) == TAUJ_RESULT_NOT_INITIALIZED );
    clockStatus = 0U;
    clockSelectActive = 1U;
    assert( TAUJ_Initialize( &timer, 400ULL ) == TAUJ_RESULT_TIMEOUT );
    clockSelectActive = 2U;
    assert( TAUJ_Initialize( &timer, 4294967ULL ) == TAUJ_RESULT_OK );
    assert( TAUJ0_CDR3 == 4294966999UL );
    assert( TAUJ_Initialize( &timer, 400ULL ) == TAUJ_RESULT_OK );
    assert( clockCommand == 0xA5U && clockSelect == 2U && clockDivider == 1U );
    assert( TAUJ0_TPS == 0xF4FFU );
    assert( TAUJ0_CMOR3 == 0x8001U && TAUJ0_CDR3 == 399999UL );
    assert( TAUJ0_TOE == 0x07U && interruptControl == 0x00C1U );
    assert( TAUJ0_TO == 0x05U );

    assert( TAUJ_Start( &timer ) == TAUJ_RESULT_OK );
    assert( ( TAUJ0_TE & TAUJ_CHANNEL_MASK ) != 0U );
    assert( TAUJ0_TOE == 0x0FU );
    assert( TAUJ0_TO == 0x0DU );
    AdvanceTimer( 399999U );
    assert( TAUJ0_TO == 0x0DU );
    AdvanceTimer( 1U );
    assert( TAUJ0_TO == 0x05U );
    AdvanceTimer( 399999U );
    assert( TAUJ0_TO == 0x05U );
    AdvanceTimer( 1U );
    assert( TAUJ0_TO == 0x0DU );
    assert( TAUJ_Start( &timer ) == TAUJ_RESULT_BUSY );
    interruptControl = 0x1041U;
    assert( TAUJ_Stop( &timer ) == TAUJ_RESULT_OK );
    assert( interruptControl == 0x00C1U );
    assert( ( TAUJ0_TE & TAUJ_CHANNEL_MASK ) == 0U );
    assert( TAUJ0_TOE == 0x07U );
    assert( TAUJ0_TO == 0x05U );
    followTriggers = 0U;
    assert( TAUJ_Start( &timer ) == TAUJ_RESULT_TIMEOUT );
    assert( ( TAUJ0_TO & TAUJ_CHANNEL_MASK ) == 0U );
    registers.bytes[ 0x50 ] = TAUJ_CHANNEL_MASK;
    TAUJ0_TO = ( uint8 )( TAUJ0_TO | TAUJ_CHANNEL_MASK );
    assert( TAUJ_Stop( &timer ) == TAUJ_RESULT_TIMEOUT );
    assert( TAUJ0_TOE == 0x07U );
    assert( ( TAUJ0_TO & TAUJ_CHANNEL_MASK ) == 0U );
    assert( failCount != 0U );
    return 0;
}
