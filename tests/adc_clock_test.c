#include <assert.h>
#include "type.h"
#include "CGC.h"

static volatile uint32 testProtcmd;
static volatile uint32 testProts;
static volatile uint32 testMoscs;
static volatile uint32 testSourceControl;
static volatile uint32 testSourceActive;
static volatile uint32 testDividerControl;
static volatile uint32 testDividerActive;

#undef PROTCMD0
#undef PROTS0
#undef MOSCS
#undef CKSC_AADCAS_CTL
#undef CKSC_AADCAS_ACT
#undef CKSC_AADCAD_CTL
#undef CKSC_AADCAD_ACT
#define PROTCMD0 testProtcmd
#define PROTS0 testProts
#define MOSCS testMoscs
#define CKSC_AADCAS_CTL testSourceControl
#define CKSC_AADCAS_ACT testSourceActive
#define CKSC_AADCAD_CTL testDividerControl
#define CKSC_AADCAD_ACT testDividerActive
#include "../src/MCAL/CGC/CGC.c"

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    assert( CGC_ConfigureADCClock( ) == 0U );
    assert( testProtcmd == 0U );

    testMoscs = 4U;
    testProts = 1U;
    assert( CGC_ConfigureADCClock( ) == 0U );
    assert( testSourceControl == ADCA0_CLK_SOURCE_MAINOSC );

    testProts = 0U;
    assert( CGC_ConfigureADCClock( ) == 0U );
    assert( testDividerControl == 0U );

    testSourceActive = ADCA0_CLK_SOURCE_MAINOSC;
    assert( CGC_ConfigureADCClock( ) == 0U );
    assert( testDividerControl == ADCA0_CLK_DIVIDER_1 );

    testDividerActive = ADCA0_CLK_DIVIDER_1;
    assert( CGC_ConfigureADCClock( ) == 1U );
    return 0;
}
