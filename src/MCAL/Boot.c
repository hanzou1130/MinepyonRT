/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define WRITE_PROTECT_COMMAND 0x000000A5UL
#define MAINOSC_STOP           0x00000002UL
#define MAINOSC_OSC_MODE       0x00000000UL
#define MAINOSC_16M_GAIN       0x00000002UL
#define MAINOSC_ACTIVE         0x00000004UL
#define MAINOSC_DISABLE        0x00000002UL
#define MAINOSC_ENABLE         0x00000001UL
#define MAINOSC_16M_STABILIZE  0x000044C0UL

#define PLL1C_16MHZ_120MHZ     0x00010B3BUL
#define PLL1_INPUT_MAINOSC     0x00000001UL
#define PLL1_ENABLE            0x00000001UL
#define PLL1_ACTIVE            0x00000004UL
#define CPU_CLOCK_PLL1         0x00000003UL
#define CPU_CLOCK_DIVIDE_120   0x00000011UL
#define CLOCK_SOURCE_MASK      0x00000003UL

#define REG32( address ) ( * ( volatile uint32 * )( uintptr )( address ) )
#define PROTECTED_WRITE( command, reg, value ) \
    do {                                      \
        ( command ) = WRITE_PROTECT_COMMAND;  \
        ( reg ) = ( value );                  \
        ( reg ) = ~ ( value );                \
        ( reg ) = ( value );                  \
    } while ( 0 )

#define PROTCMD0         REG32( 0xFFF80000UL )
#define PROTCMD1         REG32( 0xFFF88000UL )
#define MOSCE            REG32( 0xFFF81100UL )
#define MOSCS            REG32( 0xFFF81104UL )
#define MOSCC            REG32( 0xFFF81108UL )
#define MOSCST           REG32( 0xFFF8110CUL )
#define MOSCSTPM         REG32( 0xFFF81118UL )
#define MOSCM            REG32( 0xFFF8111CUL )
#define PLL1E            REG32( 0xFFF89000UL )
#define PLL1S            REG32( 0xFFF89004UL )
#define PLL1C            REG32( 0xFFF89008UL )
#define CKSC_CPUCLKS_CTL REG32( 0xFFF8A000UL )
#define CKSC_CPUCLKS_ACT REG32( 0xFFF8A008UL )
#define CKSC_CPUCLKD_CTL REG32( 0xFFF8A100UL )
#define CKSC_CPUCLKD_ACT REG32( 0xFFF8A108UL )
#define CKSC_PLL1IS_CTL  REG32( 0xFFF8A700UL )
#define CKSC_PLL1IS_ACT  REG32( 0xFFF8A708UL )

#define PPLLCLK_SOURCE_PPLLOUT   0x00000003UL
#define PERI_CLOCK_SOURCE_PPLLCLK 0x00000001UL
#define CKSC_PPLLCLKS_CTL REG32( 0xFFF8A010UL )
#define CKSC_PPLLCLKS_ACT REG32( 0xFFF8A018UL )
#define CKSC_IPERI1S_CTL  REG32( 0xFFF8A200UL )
#define CKSC_IPERI1S_ACT  REG32( 0xFFF8A208UL )
#define CKSC_IPERI2S_CTL  REG32( 0xFFF8A300UL )
#define CKSC_IPERI2S_ACT  REG32( 0xFFF8A308UL )
#define CKSC_IIICS_CTL    REG32( 0xFFF8AC00UL )
#define CKSC_IIICS_ACT    REG32( 0xFFF8AC08UL )

/*-------------------------------------------------------------------------------------------------
    MainOSC_WaitOperation
-------------------------------------------------------------------------------------------------*/
static void MainOSC_WaitOperation( void )
{
    while ( ( MOSCE & 0x00000003UL ) != 0UL )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    MainOSC_Disable
-------------------------------------------------------------------------------------------------*/
static void MainOSC_Disable( void )
{
    PROTECTED_WRITE( PROTCMD0, MOSCE, MAINOSC_DISABLE );
    while ( ( MOSCS & MAINOSC_ACTIVE ) != 0UL )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    MainOSC_Enable
-------------------------------------------------------------------------------------------------*/
static void MainOSC_Enable( void )
{
    PROTECTED_WRITE( PROTCMD0, MOSCE, MAINOSC_ENABLE );
    while ( ( MOSCS & MAINOSC_ACTIVE ) == 0UL )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Boot_SetMainOSC
-------------------------------------------------------------------------------------------------*/
static void Boot_SetMainOSC( void )
{
    MOSCSTPM = MAINOSC_STOP;

    if ( ( MOSCS & MAINOSC_ACTIVE ) != 0UL )
    {
        MainOSC_WaitOperation( );
        MainOSC_Disable( );
    }

    PROTECTED_WRITE( PROTCMD0, MOSCM, MAINOSC_OSC_MODE );
    PROTECTED_WRITE( PROTCMD0, MOSCC, MAINOSC_16M_GAIN );
    PROTECTED_WRITE( PROTCMD0, MOSCST, MAINOSC_16M_STABILIZE );
    MainOSC_WaitOperation( );
    MainOSC_Enable( );
}

/*-------------------------------------------------------------------------------------------------
    Boot_SetPLL1
-------------------------------------------------------------------------------------------------*/
static void Boot_SetPLL1( void )
{
    PROTECTED_WRITE( PROTCMD1, PLL1C, PLL1C_16MHZ_120MHZ );
    PROTECTED_WRITE( PROTCMD1, CKSC_PLL1IS_CTL, PLL1_INPUT_MAINOSC );

    while ( ( CKSC_PLL1IS_ACT & CLOCK_SOURCE_MASK ) != PLL1_INPUT_MAINOSC )
    {
    }

    if ( ( PLL1S & PLL1_ACTIVE ) == 0UL )
    {
        PROTECTED_WRITE( PROTCMD1, PLL1E, PLL1_ENABLE );
        while ( ( PLL1S & PLL1_ACTIVE ) == 0UL )
        {
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    Boot_SetCPUClock
-------------------------------------------------------------------------------------------------*/
static void Boot_SetCPUClock( void )
{
    PROTECTED_WRITE( PROTCMD1, CKSC_CPUCLKS_CTL, CPU_CLOCK_PLL1 );
    while ( ( CKSC_CPUCLKS_ACT & CLOCK_SOURCE_MASK ) != CPU_CLOCK_PLL1 )
    {
    }

    PROTECTED_WRITE( PROTCMD1, CKSC_CPUCLKD_CTL, CPU_CLOCK_DIVIDE_120 );
    while ( CKSC_CPUCLKD_ACT != CPU_CLOCK_DIVIDE_120 )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Boot_SetPeripheralClock
-------------------------------------------------------------------------------------------------*/
static void Boot_SetPeripheralClock( void )
{
    PROTECTED_WRITE( PROTCMD1, CKSC_PPLLCLKS_CTL, PPLLCLK_SOURCE_PPLLOUT );
    while ( ( CKSC_PPLLCLKS_ACT & CLOCK_SOURCE_MASK ) != PPLLCLK_SOURCE_PPLLOUT )
    {
    }

    PROTECTED_WRITE( PROTCMD1, CKSC_IPERI1S_CTL, PERI_CLOCK_SOURCE_PPLLCLK );
    while ( ( CKSC_IPERI1S_ACT & CLOCK_SOURCE_MASK ) != PERI_CLOCK_SOURCE_PPLLCLK )
    {
    }

    PROTECTED_WRITE( PROTCMD1, CKSC_IPERI2S_CTL, PERI_CLOCK_SOURCE_PPLLCLK );
    while ( ( CKSC_IPERI2S_ACT & CLOCK_SOURCE_MASK ) != PERI_CLOCK_SOURCE_PPLLCLK )
    {
    }

    PROTECTED_WRITE( PROTCMD1, CKSC_IIICS_CTL, PERI_CLOCK_SOURCE_PPLLCLK );
    while ( ( CKSC_IIICS_ACT & CLOCK_SOURCE_MASK ) != PERI_CLOCK_SOURCE_PPLLCLK )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Boot_Initialize
-------------------------------------------------------------------------------------------------*/
void Boot_Initialize( void )
{
    Boot_SetMainOSC( );
    Boot_SetPLL1( );
    Boot_SetCPUClock( );
    Boot_SetPeripheralClock( );
}

/*-------------------------------------------------------------------------------------------------
    TrapHandler
-------------------------------------------------------------------------------------------------*/
void TrapHandler( void )
{
    for ( ; ; )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    TrapHandler_EI
-------------------------------------------------------------------------------------------------*/
void TrapHandler_EI( void )
{
    for ( ; ; )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    ICU_Handler
-------------------------------------------------------------------------------------------------*/
void ICU_Handler( uint16 channel )
{
    ( void )channel;
    for ( ; ; )
    {
    }
}
