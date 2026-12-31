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
#define CLOCK_WRITE_COMMAND 0x000000A5UL
#define CLOCK_MAIN_OSC      0x00000002UL
#define CLOCK_DIVIDE_ONE    0x00000001UL

#define TAUJ_CDR    REG32( base + ( uint32 )this->channel * 4UL )
#define TAUJ_CNT    REG32( base + 0x10UL + ( uint32 )this->channel * 4UL )
#define TAUJ_CMUR   REG8 ( base + 0x20UL + ( uint32 )this->channel * 4UL )
#define TAUJ_CSC    REG8 ( base + 0x40UL + ( uint32 )this->channel * 4UL )
#define TAUJ_TE     REG8 ( base + 0x50UL )
#define TAUJ_TS     REG8 ( base + 0x54UL )
#define TAUJ_TT     REG8 ( base + 0x58UL )
#define TAUJ_TO     REG8 ( base + 0x5CUL )
#define TAUJ_TOE    REG8 ( base + 0x60UL )
#define TAUJ_TOL    REG8 ( base + 0x64UL )
#define TAUJ_CMOR   REG16( base + 0x80UL + ( uint32 )this->channel * 4UL )
#define TAUJ_TPS    REG16( base + 0x90UL )
#define TAUJ_TOM    REG8 ( base + 0x98UL )
#define TAUJ_TOC    REG8 ( base + 0x9CUL )
#define TAUJ_RDE    REG8 ( base + 0xA0UL )
#define TAUJ_RDM    REG8 ( base + 0xA4UL )
#define TAUJ2_TE    REG8 ( TAUJ2_BASE + 0x50UL )
#define TAUJ_EIC    REG16( 0xFFFFB000UL + ( ( uint32 )interruptBase[ this->unit ] + this->channel ) * 2UL )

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
    this->baseAddress   = 0UL;
    this->unit          = 0U;
    this->channel       = 0U;
    this->callback      = NULL;
    this->context       = NULL;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Constructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Constructor( TAUJ *this, uint8 unit, uint8 channel )
{
    TAUJ_InitConfig( this );
    if ( ( unit < TAUJ_UNIT_COUNT )
         && ( channel < TAUJ_CHANNEL_COUNT ) )
    {
        this->baseAddress   = unitBase[ unit ];
        this->unit          = unit;
        this->channel       = channel;
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Destructor
-------------------------------------------------------------------------------------------------*/
void TAUJ_Destructor( TAUJ *this )
{
    uint16 interruptChannel;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    interruptChannel = ( uint16 )( interruptBase[ this->unit ] + this->channel );
    if ( ICU_Disable( interruptChannel ) != ICU_RESULT_OK )
    {
        return;
    }
    TAUJ_Stop( this );
    if ( ( this->callback != NULL )
         && ( ICU_SetCallback( interruptChannel, NULL, NULL ) != ICU_RESULT_OK ) )
    {
        return;
    }
    TAUJ_InitConfig( this );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Initialize
-------------------------------------------------------------------------------------------------*/
void TAUJ_Initialize( TAUJ *this, uint64 periodMs )
{
    uint32 base;
    uint32 ticksPerMs;
    uint8 mask;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    ticksPerMs = ( this->unit & 1U ) == 0U ? TAUJ_AWO_TICKS_PER_MS : TAUJ_PERI_TICKS_PER_MS;
    if ( ( periodMs == 0ULL )
         || ( periodMs > ( 0x100000000ULL / ticksPerMs ) ) )
    {
        Kernel_Fail( );
        return;
    }
    base = this->baseAddress;
    mask = ( uint8 )( 1U << this->channel );
    if ( ( ( TAUJ_TE & 0x0FU ) != 0U )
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

    TAUJ_EIC = ( uint16 )( TAUJ_EIC | 0x0080U );
    TAUJ_TOE = ( uint8 )( TAUJ_TOE & ~mask );
    TAUJ_TO = ( uint8 )( TAUJ_TO & ~mask );
    TAUJ_TPS = ( uint16 )( ( TAUJ_TPS & 0xF0FFU ) | 0x0400U );
    TAUJ_CMOR = 0x8001U;
    TAUJ_CMUR = 0U;
    TAUJ_CDR = ( uint32 )( periodMs * ticksPerMs - 1ULL );
    TAUJ_TOM = ( uint8 )( TAUJ_TOM & ~mask );
    TAUJ_TOC = ( uint8 )( TAUJ_TOC & ~mask );
    TAUJ_TOL = ( uint8 )( TAUJ_TOL & ~mask );
    TAUJ_RDE = ( uint8 )( TAUJ_RDE & ~mask );
    TAUJ_RDM = ( uint8 )( TAUJ_RDM & ~mask );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Start
-------------------------------------------------------------------------------------------------*/
void TAUJ_Start( TAUJ *this )
{
    uint32 base;
    uint32 wait;
    uint8 mask;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    base = this->baseAddress;
    mask = ( uint8 )( 1U << this->channel );
    if ( ( TAUJ_TE & mask ) != 0U )
    {
        Kernel_Fail( );
        return;
    }
    if ( this->callback != NULL )
    {
        uint16 interruptChannel = ( uint16 )( interruptBase[ this->unit ] + this->channel );

        if ( ( ICU_ClrRF( interruptChannel ) != ICU_RESULT_OK )
             || ( ICU_Enable( interruptChannel ) != ICU_RESULT_OK ) )
        {
            return;
        }
    }
    TAUJ_TO = ( uint8 )( TAUJ_TO & ~mask );
    TAUJ_TOE = ( uint8 )( TAUJ_TOE | mask );
    TAUJ_TS = mask;
    for ( wait = 0UL ; wait < TAUJ_WAIT_LIMIT ; wait ++ )
    {
        if ( ( TAUJ_TE & mask ) != 0U )
        {
            return;
        }
    }
    Kernel_Fail( );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetCounter
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetCounter( TAUJ *this )
{
    uint32 base;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return 0UL;
    }
    base = this->baseAddress;
    return TAUJ_CNT;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_GetReload
-------------------------------------------------------------------------------------------------*/
uint32 TAUJ_GetReload( TAUJ *this )
{
    uint32 base;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return 0UL;
    }
    base = this->baseAddress;
    return TAUJ_CDR;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetReload
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetReload( TAUJ *this, uint32 reload )
{
    uint32 base;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    base = this->baseAddress;
    TAUJ_CDR = reload;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetMode
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetMode( TAUJ *this, uint16 cmor, uint8 cmur )
{
    uint32 base;
    uint8 mask;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    base = this->baseAddress;
    mask = ( uint8 )( 1U << this->channel );
    if ( ( TAUJ_TE & mask ) != 0U )
    {
        Kernel_Fail( );
        return;
    }
    TAUJ_CMOR = cmor;
    TAUJ_CMUR = cmur;
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_IsRunning
-------------------------------------------------------------------------------------------------*/
uint8 TAUJ_IsRunning( TAUJ *this )
{
    uint32 base;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return 0U;
    }
    base = this->baseAddress;
    return ( uint8 )( ( TAUJ_TE & ( uint8 )( 1U << this->channel ) ) != 0U );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_HandleInterrupt
-------------------------------------------------------------------------------------------------*/
void TAUJ_HandleInterrupt( TAUJ *this )
{
    uint32 base = this->baseAddress;

    TAUJ_CSC = 1U;
    if ( this->callback != NULL )
    {
        this->callback( this->context );
    }
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_IrqDispatch
-------------------------------------------------------------------------------------------------*/
static void TAUJ_IrqDispatch( void *context )
{
    TAUJ_HandleInterrupt( context );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_SetCallback
-------------------------------------------------------------------------------------------------*/
void TAUJ_SetCallback( TAUJ *this, ICU_CCALLBACK callback, void *context )
{
    uint16 interruptChannel;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    interruptChannel = ( uint16 )( interruptBase[ this->unit ] + this->channel );
    Kernel_DI( );
    if ( ( ICU_Disable( interruptChannel ) != ICU_RESULT_OK )
         || ( ICU_ClrRF( interruptChannel ) != ICU_RESULT_OK ) )
    {
        Kernel_EI( );
        return;
    }
    this->callback = callback;
    this->context = context;
    if ( callback == NULL )
    {
        if ( ICU_SetCallback( interruptChannel, NULL, NULL ) != ICU_RESULT_OK )
        {
            Kernel_EI( );
            return;
        }
    }
    else if ( ( ICU_SetCallback( interruptChannel, TAUJ_IrqDispatch, this ) != ICU_RESULT_OK )
              || ( ICU_Enable( interruptChannel ) != ICU_RESULT_OK ) )
    {
        Kernel_EI( );
        return;
    }
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    TAUJ_Stop
-------------------------------------------------------------------------------------------------*/
void TAUJ_Stop( TAUJ *this )
{
    uint32 base;
    uint32 wait;
    uint8 mask;

    if ( this->baseAddress == 0UL )
    {
        Kernel_Fail( );
        return;
    }
    base = this->baseAddress;
    mask = ( uint8 )( 1U << this->channel );
    TAUJ_TOE = ( uint8 )( TAUJ_TOE & ~mask );
    TAUJ_TO = ( uint8 )( TAUJ_TO & ~mask );
    TAUJ_TT = mask;
    for ( wait = 0UL ; wait < TAUJ_WAIT_LIMIT ; wait ++ )
    {
        if ( ( TAUJ_TE & mask ) == 0U )
        {
            TAUJ_EIC = ( uint16 )( ( TAUJ_EIC | 0x0080U ) & ~0x1000U );
            return;
        }
    }
    Kernel_Fail( );
}
