/*-------------------------------------------------------------------------------------------------
    LAYER   :   MCAL
    FILE    :   TAUJ.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   TAUJ Driver
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "ICU.h"
#include    "Kernel.h"
#include    "TAUJ.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define TAUJ0_BASE          0xFFE50000UL
#define TAUJ1_BASE          0xFFE51000UL
#define TAUJ2_BASE          0xFFE50100UL
#define TAUJ3_BASE          0xFFE51100UL
#define TAUJ_UNIT_COUNT     4U
#define TAUJ_CHANNEL_COUNT  4U
#define TAUJ_WAIT_LIMIT     100000UL
#define TAUJ_AWO_TICKS_PER_MS   1000UL
#define TAUJ_PERI_TICKS_PER_MS  5000UL
#define TAUJ_HIGH_CAPTURE_MODE  0x820CU
#define TAUJ_HIGH_CAPTURE_EDGE  3U
#define TAUJ_TIMEOUT_MODE       0x8000U
#define CLOCK_WRITE_COMMAND 0x000000A5UL
#define CLOCK_MAIN_OSC      0x00000002UL
#define CLOCK_DIVIDE_ONE    0x00000001UL

#define TAUJ_CDR( timer )    REG32( ( timer )->base + ( uint32 )( timer )->channel * 4UL )
#define TAUJ_CNT( timer )    REG32( ( timer )->base + 0x10UL + ( uint32 )( timer )->channel * 4UL )
#define TAUJ_CMUR( timer )   REG8 ( ( timer )->base + 0x20UL + ( uint32 )( timer )->channel * 4UL )
#define TAUJ_CSC( timer )    REG8 ( ( timer )->base + 0x40UL + ( uint32 )( timer )->channel * 4UL )
#define TAUJ_TE( timer )     REG8 ( ( timer )->base + 0x50UL )
#define TAUJ_TS( timer )     REG8 ( ( timer )->base + 0x54UL )
#define TAUJ_TT( timer )     REG8 ( ( timer )->base + 0x58UL )
#define TAUJ_TO( timer )     REG8 ( ( timer )->base + 0x5CUL )
#define TAUJ_TOE( timer )    REG8 ( ( timer )->base + 0x60UL )
#define TAUJ_TOL( timer )    REG8 ( ( timer )->base + 0x64UL )
#define TAUJ_CMOR( timer )   REG16( ( timer )->base + 0x80UL + ( uint32 )( timer )->channel * 4UL )
#define TAUJ_TPS( timer )    REG16( ( timer )->base + 0x90UL )
#define TAUJ_TOM( timer )    REG8 ( ( timer )->base + 0x98UL )
#define TAUJ_TOC( timer )    REG8 ( ( timer )->base + 0x9CUL )
#define TAUJ_RDE( timer )    REG8 ( ( timer )->base + 0xA0UL )
#define TAUJ_RDM( timer )    REG8 ( ( timer )->base + 0xA4UL )
#define TAUJ2_TE    REG8 ( TAUJ2_BASE + 0x50UL )
#define TAUJ_EIC( timer )    REG16( 0xFFFFB000UL + ( ( uint32 )interruptBase[ ( timer )->unit ] + ( timer )->channel ) * 2UL )

#define CLOCK_PROTCMD REG32( 0xFFF80000UL )
#define CLOCK_PROTS   REG32( 0xFFF80004UL )
#define CLOCK_SEL     REG32( 0xFFF82100UL )
#define CLOCK_SEL_ACT REG32( 0xFFF82108UL )
#define CLOCK_DIV     REG32( 0xFFF82200UL )
#define CLOCK_DIV_ACT REG32( 0xFFF82208UL )

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static const uint32 unitBase[ TAUJ_UNIT_COUNT ] =
{
    TAUJ0_BASE, TAUJ1_BASE, TAUJ2_BASE, TAUJ3_BASE
};

static const uint16 interruptBase[ TAUJ_UNIT_COUNT ] =
{
    80U, 168U, 277U, 281U
};

/*-------------------------------------------------------------------------------------------------
    TAUJ_WriteClock
-------------------------------------------------------------------------------------------------*/
static uint8 TAUJ_WriteClock( volatile uint32 *control, volatile uint32 *active, uint32 value )
{
    uint32 wait;

    CLOCK_PROTCMD = CLOCK_WRITE_COMMAND;
    *control = value;
    *control = ~value;
    *control = value;
    if ( ( CLOCK_PROTS & 1UL ) != 0UL )
    {
        return 0U;
    }
    for ( wait = 0UL ; wait < TAUJ_WAIT_LIMIT ; wait ++ )
    {
        if ( ( *active & 0x07UL ) == value )
        {
            return 1U;
        }
    }
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_InitConfig
-------------------------------------------------------------------------------------------------*/
void TAUJ_InitConfig( TAUJ *this )
{
    this->base          = 0UL;
    this->unit          = 0U;
    this->channel       = 0U;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void    TAUJ_Constructor( TAUJ *this , uint8 unit , uint8 channel )
{
    TAUJ_InitConfig( this );
    this->base          = unitBase[ unit ];
    this->unit          = unit;
    this->channel       = channel;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Destructor
-------------------------------------------------------------------------------------------------*/
void    TAUJ_Destructor ( TAUJ *this )
{
    uint16 interruptChannel;

    interruptChannel = ( uint16 )( interruptBase[ this->unit ] + this->channel );
    ICU_Disable( interruptChannel );
    TAUJ_Stop( this );
    ICU_SetCallback( interruptChannel, NULL, NULL );
    TAUJ_InitConfig( this );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ *this, uint64 periodMs )
{
    uint32 ticksPerMs;
    uint8 mask;

    ticksPerMs = ( this->unit & 1U ) == 0U ? TAUJ_AWO_TICKS_PER_MS : TAUJ_PERI_TICKS_PER_MS;
    if ( ( periodMs == 0ULL )
         || ( periodMs > ( 0x100000000ULL / ticksPerMs ) ) )
    {
        Kernel_Fail( );
        return;
    }
    mask = ( uint8 )( 1U << this->channel );
    if ( ( ( TAUJ_TE( this ) & 0x0FU ) != 0U )
         || ( ( ( this->unit & 1U ) == 0U )
             && ( ( REG8( TAUJ0_BASE + 0x50UL ) & 0x0FU ) != 0U ) )
         || ( ( ( this->unit & 1U ) == 0U )
             && ( ( TAUJ2_TE & 0x0FU ) != 0U ) ) )
    {
        Kernel_Fail( );
        return;
    }

    if ( ( this->unit & 1U ) == 0U )
    {
        if ( TAUJ_WriteClock( &CLOCK_SEL, &CLOCK_SEL_ACT, CLOCK_MAIN_OSC ) == 0U )
        {
            Kernel_Fail( );
            return;
        }
        if ( TAUJ_WriteClock( &CLOCK_DIV, &CLOCK_DIV_ACT, CLOCK_DIVIDE_ONE ) == 0U )
        {
            Kernel_Fail( );
            return;
        }
    }

    TAUJ_EIC( this ) = ( uint16 )( TAUJ_EIC( this ) | 0x0080U );
    TAUJ_TOE( this ) = ( uint8 )( TAUJ_TOE( this ) & ~mask );
    TAUJ_TO( this ) = ( uint8 )( TAUJ_TO( this ) & ~mask );
    TAUJ_TPS( this ) = ( uint16 )( ( TAUJ_TPS( this ) & 0xF0FFU ) | 0x0400U );
    TAUJ_CMOR( this ) = 0x8001U;
    TAUJ_CMUR( this ) = 0U;
    TAUJ_CDR( this ) = ( uint32 )( periodMs * ticksPerMs - 1ULL );
    TAUJ_TOM( this ) = ( uint8 )( TAUJ_TOM( this ) & ~mask );
    TAUJ_TOC( this ) = ( uint8 )( TAUJ_TOC( this ) & ~mask );
    TAUJ_TOL( this ) = ( uint8 )( TAUJ_TOL( this ) & ~mask );
    TAUJ_RDE( this ) = ( uint8 )( TAUJ_RDE( this ) & ~mask );
    TAUJ_RDM( this ) = ( uint8 )( TAUJ_RDM( this ) & ~mask );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_StartChannel
-------------------------------------------------------------------------------------------------*/
static void TAUJ_StartChannel( TAUJ *this, uint8 output )
{
    uint32 wait;
    uint8 mask;
    uint16 interruptChannel;

    mask = ( uint8 )( 1U << this->channel );
    if ( ( TAUJ_TE( this ) & mask ) != 0U )
    {
        Kernel_Fail( );
        return;
    }
    interruptChannel = ( uint16 )( interruptBase[ this->unit ] + this->channel );
    if ( ICU_IsRegistered( interruptChannel ) != 0U )
    {
        ICU_ClrRF( interruptChannel );
        ICU_Enable( interruptChannel );
    }
    TAUJ_TO( this ) = ( uint8 )( TAUJ_TO( this ) & ~mask );
    if ( output != 0U )
    {
        TAUJ_TOE( this ) = ( uint8 )( TAUJ_TOE( this ) | mask );
    }
    else
    {
        TAUJ_TOE( this ) = ( uint8 )( TAUJ_TOE( this ) & ~mask );
    }
    TAUJ_CSC( this ) = 1U;
    TAUJ_TS( this ) = mask;
    for ( wait = 0UL ; wait < TAUJ_WAIT_LIMIT ; wait ++ )
    {
        if ( ( TAUJ_TE( this ) & mask ) != 0U )
        {
            return;
        }
    }
    Kernel_Fail( );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ *this )
{
    TAUJ_StartChannel( this, 1U );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_StartInput
-------------------------------------------------------------------------------------------------*/
void TAUJ_StartInput( TAUJ *this )
{
    TAUJ_StartChannel( this, 0U );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_ConfigureHighCapture
-------------------------------------------------------------------------------------------------*/
void TAUJ_ConfigureHighCapture( TAUJ *this )
{
    TAUJ_SetMode( this , TAUJ_HIGH_CAPTURE_MODE , TAUJ_HIGH_CAPTURE_EDGE );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_InitializeTimeout
-------------------------------------------------------------------------------------------------*/
void TAUJ_InitializeTimeout( TAUJ *this , uint64 periodMs )
{
    TAUJ_Initialize( this , periodMs );
    TAUJ_SetMode( this , TAUJ_TIMEOUT_MODE , 0U );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetCounter
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetCounter( TAUJ *this )
{
    return TAUJ_CNT( this );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetReload
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetReload( TAUJ *this )
{
    return TAUJ_CDR( this );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_WaitUs
-------------------------------------------------------------------------------------------------*/
uint8 TAUJ_WaitUs( TAUJ *this, uint32 us )
{
    uint32 reload;
    uint32 ticks;
    uint32 start;
    uint32 current;
    uint32 wait;

    Kernel_DI( );
    reload = TAUJ_CDR( this );
    ticks = us * ( ( this->unit & 1U ) == 0U ? 1UL : 5UL ) + 1UL;
    for ( wait = 0UL; wait < TAUJ_WAIT_LIMIT; wait++ )
    {
        start = TAUJ_CNT( this );
        if ( start <= reload )
        {
            break;
        }
    }
    if ( wait == TAUJ_WAIT_LIMIT )
    {
        Kernel_EI( );
        return 0U;
    }
    for ( wait = 0UL; wait < TAUJ_WAIT_LIMIT; wait++ )
    {
        current = TAUJ_CNT( this );
        if ( ( ( start >= current ) ? start - current : start + ( reload - current ) + 1UL ) >= ticks )
        {
            Kernel_EI( );
            return 1U;
        }
    }
    Kernel_EI( );
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetReload
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetReload( TAUJ *this, uint32 reload )
{
    TAUJ_CDR( this ) = reload;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetMode
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetMode( TAUJ *this, uint16 cmor, uint8 cmur )
{
    uint8 mask;

    mask = ( uint8 )( 1U << this->channel );
    if ( ( TAUJ_TE( this ) & mask ) != 0U )
    {
        Kernel_Fail( );
        return;
    }
    TAUJ_CMOR( this ) = cmor;
    TAUJ_CMUR( this ) = cmur;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_IsRunning
-------------------------------------------------------------------------------------------------*/
uint8 TAUJ_IsRunning( TAUJ *this )
{
    return ( uint8 )( ( TAUJ_TE( this ) & ( uint8 )( 1U << this->channel ) ) != 0U );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetCallback
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetCallback( TAUJ *this, ICU_CCALLBACK callback, void *context )
{
    uint16 interruptChannel;

    interruptChannel = ( uint16 )( interruptBase[ this->unit ] + this->channel );
    Kernel_DI( );
    ICU_Disable( interruptChannel );
    ICU_ClrRF( interruptChannel );
    if ( callback == NULL )
    {
        context = NULL;
    }
    ICU_SetCallback( interruptChannel , callback , context );
    if ( callback != NULL )
    {
        ICU_Enable( interruptChannel );
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ *this )
{
    uint32 wait;
    uint8 mask;

    mask = ( uint8 )( 1U << this->channel );
    TAUJ_TOE( this ) = ( uint8 )( TAUJ_TOE( this ) & ~mask );
    TAUJ_TO( this ) = ( uint8 )( TAUJ_TO( this ) & ~mask );
    TAUJ_TT( this ) = mask;
    for ( wait = 0UL ; wait < TAUJ_WAIT_LIMIT ; wait ++ )
    {
        if ( ( TAUJ_TE( this ) & mask ) == 0U )
        {
            TAUJ_EIC( this ) = ( uint16 )( ( TAUJ_EIC( this ) | 0x0080U ) & ~0x1000U );
            return;
        }
    }
    Kernel_Fail( );
}
