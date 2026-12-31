#include <assert.h>
#include "type.h"
#include "CGC.h"
#include "ICU.h"
#include "MCAL.h"
#include "PORT.h"
#include "STBC.h"

static volatile uint32 protect0;
static volatile uint32 protect1;
static volatile uint32 protectStatus0;
static volatile uint32 protectStatus1;
static volatile uint32 standbyRegisters[ 0xB04U / 4U ];
static volatile uint32 moscEnable;
static volatile uint32 moscMode;
static volatile uint32 moscGain;
static volatile uint32 moscStabilize;
static volatile uint32 moscStop;
static volatile uint32 pllControl;
static volatile uint32 pllInput;
static volatile uint32 ppllSource;
static volatile uint32 cpuSource;
static volatile uint32 cpuDivider;
static volatile uint32 peri1Source;
static volatile uint32 peri2Source;
static volatile uint32 rlinSource;
static volatile uint32 rlinDivider;
static volatile uint32 rlinStop;
static volatile uint32 iicSource;
static uint32 moscStatusReads;
static uint8 moscAlreadyActive;
static uint32 icuCalls;
static uint8 serialPending;
static uint8 pendingOnArm;
static ICU_ExternalSense serialSense;
static PORT_Level serialLevel = PORT_LEVEL_HIGH;
static uint32 deepstopCalls;

/*-------------------------------------------------------------------------------------------------
    ReadMainOscStatus
-------------------------------------------------------------------------------------------------*/
static uint32 ReadMainOscStatus( void )
{
    moscStatusReads++;
    if ( moscAlreadyActive != 0U )
    {
        return 4UL;
    }
    return moscStatusReads == 1U ? 0U : 4U;
}

#undef PROTCMD0
#undef PROTCMD1
#undef PROTS0
#undef PROTS1
#undef MOSCE
#undef MOSCS
#undef MOSCC
#undef MOSCST
#undef MOSCSTPM
#undef MOSCM
#undef PLL1S
#undef PLL1C
#undef CKSC_PLL1IS_CTL
#undef CKSC_PLL1IS_ACT
#undef CKSC_PPLLCLKS_CTL
#undef CKSC_PPLLCLKS_ACT
#undef CKSC_CPUCLKS_CTL
#undef CKSC_CPUCLKS_ACT
#undef CKSC_CPUCLKD_CTL
#undef CKSC_CPUCLKD_ACT
#undef CKSC_IPERI1S_CTL
#undef CKSC_IPERI1S_ACT
#undef CKSC_IPERI2S_CTL
#undef CKSC_IPERI2S_ACT
#undef CKSC_ILINS_CTL
#undef CKSC_ILINS_ACT
#undef CKSC_ILIND_CTL
#undef CKSC_ILIND_ACT
#undef CKSC_ILIND_STPM
#undef CKSC_IIICS_CTL
#undef CKSC_IIICS_ACT
#define PROTCMD0 protect0
#define PROTCMD1 protect1
#define PROTS0 protectStatus0
#define PROTS1 protectStatus1
#define MOSCE moscEnable
#define MOSCS ReadMainOscStatus( )
#define MOSCC moscGain
#define MOSCST moscStabilize
#define MOSCSTPM moscStop
#define MOSCM moscMode
#define PLL1S 4UL
#define PLL1C pllControl
#define CKSC_PLL1IS_CTL pllInput
#define CKSC_PLL1IS_ACT pllInput
#define CKSC_PPLLCLKS_CTL ppllSource
#define CKSC_PPLLCLKS_ACT ppllSource
#define CKSC_CPUCLKS_CTL cpuSource
#define CKSC_CPUCLKS_ACT cpuSource
#define CKSC_CPUCLKD_CTL cpuDivider
#define CKSC_CPUCLKD_ACT cpuDivider
#define CKSC_IPERI1S_CTL peri1Source
#define CKSC_IPERI1S_ACT peri1Source
#define CKSC_IPERI2S_CTL peri2Source
#define CKSC_IPERI2S_ACT peri2Source
#define CKSC_ILINS_CTL rlinSource
#define CKSC_ILINS_ACT rlinSource
#define CKSC_ILIND_CTL rlinDivider
#define CKSC_ILIND_ACT rlinDivider
#define CKSC_ILIND_STPM rlinStop
#define CKSC_IIICS_CTL iicSource
#define CKSC_IIICS_ACT iicSource
#undef REG32
#define REG32( address ) standbyRegisters[ ( ( address ) - 0xFFF80000UL ) / 4U ]

#include "../src/MCAL/CGC/CGC.c"
#define STBC_Deepstop STBC_HardwareDeepstop
#include "../src/MCAL/STBC/STBC.c"
#undef STBC_Deepstop
#include "../src/MCAL/MCAL.c"

/*-------------------------------------------------------------------------------------------------
    STBC_Deepstop
-------------------------------------------------------------------------------------------------*/
void STBC_Deepstop( void )
{
    deepstopCalls++;
}

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ICU_Constructor
-------------------------------------------------------------------------------------------------*/
void ICU_Constructor( void )
{
    assert( cpuSource == 3UL && cpuDivider == 0x11UL );
    assert( ppllSource == 3UL && peri1Source == 1UL && peri2Source == 1UL );
    assert( rlinSource == 1UL && rlinDivider == 1UL && rlinStop == 2UL );
    assert( iicSource == 1UL );
    icuCalls++;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel == STBC_SERIAL_CHANNEL );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetExternalSense
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetExternalSense( uint8 channel, ICU_ExternalSense sense )
{
    assert( channel == STBC_SERIAL_INTP );
    serialSense = sense;
    if ( sense == ICU_EXT_SENSE_FALLING_EDGE && pendingOnArm != 0U )
    {
        serialPending = 1U;
    }
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel == STBC_SERIAL_CHANNEL );
    serialPending = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_GetRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_GetRF( uint16 channel, uint8 *pending )
{
    assert( channel == STBC_SERIAL_CHANNEL );
    *pending = serialPending;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Constructor
-------------------------------------------------------------------------------------------------*/
void PORT_Constructor( PORT *this, uint8 channel, uint8 pin, uint8 dir )
{
    assert( channel == STBC_SERIAL_PORT && pin == STBC_SERIAL_PIN && dir == PORT_INPUT );
    this->channel = channel;
    this->pin = pin;
    this->dir = dir;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Read
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Read( PORT *this, PORT_Level *level )
{
    assert( this->channel == STBC_SERIAL_PORT && this->pin == STBC_SERIAL_PIN );
    *level = serialLevel;
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    MCAL_Constructor( );
    MCAL_Wakeup( );
    assert( STBC_WasDeepstopWakeup( ) == 0U );
    MCAL_Deepstop( );
    assert( deepstopCalls == 1U );
    assert( icuCalls == 1U );
    assert( moscStop == 2UL && moscMode == 0UL && moscGain == 2UL );
    assert( moscStabilize == 0x44C0UL && moscEnable == 1UL );
    assert( pllControl == 0x00010B3BUL && pllInput == 1UL );
    assert( protect0 == 0xA5UL && protect1 == 0xA5UL );
    moscAlreadyActive = 1U;
    moscEnable = 0UL;
    moscGain = 6UL;
    moscStabilize = 0x1234UL;
    CGC_SetMainOSC( );
    assert( moscEnable == 0UL && moscGain == 6UL && moscStabilize == 0x1234UL );
    assert( CGC_PrepareDeepstop( ) == 1U && cpuSource == CPU_CLK_SOURCE_MAINOSC );
    assert( CGC_CancelDeepstop( ) == 1U && cpuSource == CPU_CLK_SOURCE_CPLL1OUT );
    protectStatus1 = 1U;
    assert( CGC_PrepareDeepstop( ) == 0U );
    protectStatus1 = 0U;
    STBC_WUF0 = STBC_BUTTON_WAKE;
    STBC_ArmDeepstop( );
    assert( STBC_WUFMSK0 == ~( STBC_BUTTON_WAKE | STBC_SERIAL_WAKE ) && STBC_WUFC0 == STBC_BUTTON_WAKE );
    assert( STBC_WUFMSK1 == 0xFFFFFFFFUL && STBC_WUFMSK20 == 0xFFFFFFFFUL );
    assert( serialSense == ICU_EXT_SENSE_FALLING_EDGE );
    assert( STBC_DeepstopPending( ) != 0U );
    STBC_WUF0 = 0UL;
    assert( STBC_DeepstopPending( ) == 0U );
    STBC_WUF0 = STBC_SERIAL_WAKE;
    assert( STBC_DeepstopPending( ) != 0U );
    STBC_WUF0 = 0UL;
    serialPending = 1U;
    assert( STBC_DeepstopPending( ) != 0U );
    serialPending = 0U;
    serialLevel = PORT_LEVEL_LOW;
    assert( STBC_DeepstopPending( ) != 0U );
    serialLevel = PORT_LEVEL_HIGH;
    STBC_DisarmDeepstop( );
    assert( serialSense == ICU_EXT_SENSE_DISABLE && serialPending == 0U );
    pendingOnArm = 1U;
    STBC_ArmDeepstop( );
    assert( serialPending != 0U && STBC_DeepstopPending( ) != 0U );
    pendingOnArm = 0U;
    STBC_IOHOLD = 1UL;
    MCAL_Wakeup( );
    assert( STBC_IOHOLD == 0UL && STBC_WUFMSK0 == 0xFFFFFFFFUL );
    assert( serialSense == ICU_EXT_SENSE_DISABLE && serialPending == 0U );
    assert( STBC_WasDeepstopWakeup( ) == 1U );
    MCAL_Wakeup( );
    assert( STBC_WasDeepstopWakeup( ) == 1U );
    return 0;
}
