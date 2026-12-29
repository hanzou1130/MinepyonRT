/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "Kernel.h"
#include    "TAUJ.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define TAUJ0_BASE          0xFFE50000UL
#define TAUJ2_BASE          0xFFE50100UL
#define TAUJ_CHANNEL_MASK   0x08U
#define TAUJ_WAIT_LIMIT     100000UL
#define TAUJ_TICKS_PER_MS   1000UL
#define CLOCK_WRITE_COMMAND 0x000000A5UL
#define CLOCK_MAIN_OSC      0x00000002UL
#define CLOCK_DIVIDE_ONE    0x00000001UL

#define TAUJ0_CDR3    REG32( base + 0x0CUL )
#define TAUJ0_CMUR3   REG8 ( base + 0x2CUL )
#define TAUJ0_TE      REG8 ( base + 0x50UL )
#define TAUJ0_TS      REG8 ( base + 0x54UL )
#define TAUJ0_TT      REG8 ( base + 0x58UL )
#define TAUJ0_TO      REG8 ( base + 0x5CUL )
#define TAUJ0_TOE     REG8 ( base + 0x60UL )
#define TAUJ0_TOL     REG8 ( base + 0x64UL )
#define TAUJ0_CMOR3   REG16( base + 0x8CUL )
#define TAUJ0_TPS     REG16( base + 0x90UL )
#define TAUJ0_TOM     REG8 ( base + 0x98UL )
#define TAUJ0_TOC     REG8 ( base + 0x9CUL )
#define TAUJ0_RDE     REG8 ( base + 0xA0UL )
#define TAUJ0_RDM     REG8 ( base + 0xA4UL )
#define TAUJ2_TE      REG8 ( TAUJ2_BASE + 0x50UL )
#define TAUJ0_EIC3    REG16( 0xFFFFB0A6UL )

#define CLOCK_PROTCMD REG32( 0xFFF80000UL )
#define CLOCK_PROTS   REG32( 0xFFF80004UL )
#define CLOCK_SEL     REG32( 0xFFF82100UL )
#define CLOCK_SEL_ACT REG32( 0xFFF82108UL )
#define CLOCK_DIV     REG32( 0xFFF82200UL )
#define CLOCK_DIV_ACT REG32( 0xFFF82208UL )

/*-------------------------------------------------------------------------------------------------
    TAUJ_CheckResult
-------------------------------------------------------------------------------------------------*/
static TAUJ_Result TAUJ_CheckResult( TAUJ_Result result )
{
    if ( result != TAUJ_RESULT_OK )
    {
        KernelFail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_WriteClock
-------------------------------------------------------------------------------------------------*/
static TAUJ_Result TAUJ_WriteClock( volatile uint32 * control, volatile uint32 * active, uint32 value )
{
    uint32 wait;

    CLOCK_PROTCMD = CLOCK_WRITE_COMMAND;
    * control = value;
    * control = ~value;
    * control = value;
    if ( ( CLOCK_PROTS & 1UL ) != 0UL )
    {
        return TAUJ_RESULT_ERROR;
    }
    for ( wait = 0UL; wait < TAUJ_WAIT_LIMIT; wait ++ )
    {
        if ( ( * active & 0x07UL ) == value )
        {
            return TAUJ_RESULT_OK;
        }
    }
    return TAUJ_RESULT_TIMEOUT;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ * this )
{
    if ( this != NULL )
    {
        this->baseAddress = TAUJ0_BASE;
        this->initialized = 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Initialize( TAUJ * this, uint64 periodMs )
{
    TAUJ_Result result;
    uint32 base;

    if ( ( this == NULL ) || ( this->baseAddress != TAUJ0_BASE ) ||
         ( periodMs == 0ULL ) || ( periodMs > ( 0x100000000ULL / TAUJ_TICKS_PER_MS ) ) )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_INVALID );
    }
    base = this->baseAddress;
    if ( ( TAUJ0_TE & 0x0FU ) != 0U || ( TAUJ2_TE & 0x0FU ) != 0U )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_BUSY );
    }
    this->initialized = 0U;

    result = TAUJ_WriteClock( & CLOCK_SEL, & CLOCK_SEL_ACT, CLOCK_MAIN_OSC );
    if ( result != TAUJ_RESULT_OK )
    {
        return TAUJ_CheckResult( result );
    }
    result = TAUJ_WriteClock( & CLOCK_DIV, & CLOCK_DIV_ACT, CLOCK_DIVIDE_ONE );
    if ( result != TAUJ_RESULT_OK )
    {
        return TAUJ_CheckResult( result );
    }

    TAUJ0_EIC3 = ( uint16 )( TAUJ0_EIC3 | 0x0080U );
    TAUJ0_TOE = ( uint8 )( TAUJ0_TOE & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TO = ( uint8 )( TAUJ0_TO & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TPS = ( uint16 )( ( TAUJ0_TPS & 0xF0FFU ) | 0x0400U );
    TAUJ0_CMOR3 = 0x8001U;
    TAUJ0_CMUR3 = 0U;
    TAUJ0_CDR3 = ( uint32 )( periodMs * TAUJ_TICKS_PER_MS - 1ULL );
    TAUJ0_TOM = ( uint8 )( TAUJ0_TOM & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TOC = ( uint8 )( TAUJ0_TOC & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TOL = ( uint8 )( TAUJ0_TOL & ~TAUJ_CHANNEL_MASK );
    TAUJ0_RDE = ( uint8 )( TAUJ0_RDE & ~TAUJ_CHANNEL_MASK );
    TAUJ0_RDM = ( uint8 )( TAUJ0_RDM & ~TAUJ_CHANNEL_MASK );
    this->initialized = 1U;
    return TAUJ_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Start( TAUJ * this )
{
    uint32 base;
    uint32 wait;

    if ( ( this == NULL ) || ( this->baseAddress != TAUJ0_BASE ) )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_INVALID );
    }
    if ( this->initialized == 0U )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_NOT_INITIALIZED );
    }
    base = this->baseAddress;
    if ( ( TAUJ0_TE & TAUJ_CHANNEL_MASK ) != 0U )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_BUSY );
    }
    TAUJ0_TO = ( uint8 )( TAUJ0_TO & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TOE = ( uint8 )( TAUJ0_TOE | TAUJ_CHANNEL_MASK );
    TAUJ0_TS = TAUJ_CHANNEL_MASK;
    for ( wait = 0UL; wait < TAUJ_WAIT_LIMIT; wait ++ )
    {
        if ( ( TAUJ0_TE & TAUJ_CHANNEL_MASK ) != 0U )
        {
            return TAUJ_RESULT_OK;
        }
    }
    return TAUJ_CheckResult( TAUJ_RESULT_TIMEOUT );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
TAUJ_Result TAUJ_Stop( TAUJ * this )
{
    uint32 base;
    uint32 wait;

    if ( ( this == NULL ) || ( this->baseAddress != TAUJ0_BASE ) )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_INVALID );
    }
    if ( this->initialized == 0U )
    {
        return TAUJ_CheckResult( TAUJ_RESULT_NOT_INITIALIZED );
    }
    base = this->baseAddress;
    TAUJ0_TOE = ( uint8 )( TAUJ0_TOE & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TO = ( uint8 )( TAUJ0_TO & ~TAUJ_CHANNEL_MASK );
    TAUJ0_TT = TAUJ_CHANNEL_MASK;
    for ( wait = 0UL; wait < TAUJ_WAIT_LIMIT; wait ++ )
    {
        if ( ( TAUJ0_TE & TAUJ_CHANNEL_MASK ) == 0U )
        {
            return TAUJ_RESULT_OK;
        }
    }
    return TAUJ_CheckResult( TAUJ_RESULT_TIMEOUT );
}
