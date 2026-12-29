#include <assert.h>
#include "type.h"
#include "LED17.h"

static volatile uint16 registers16[ 0x4122U / 2U ];
static volatile uint32 registers32[ 0x4C24U / 4U ];
static uint32 failCount;

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

#undef REG16
#undef REG32
#define REG16( address ) ( registers16[ ( ( address ) - 0xFFC10000UL ) / 2U ] )
#define REG32( address ) ( registers32[ ( ( address ) - 0xFFC10000UL ) / 4U ] )
#include "../src/MCAL/LED17/LED17.c"

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    LED17_PODC = 0xE5U;
    LED17_PMC = 0xFFFFU;
    LED17_PM = 0xFFFFU;
    LED17_PFC = 0xFFFFU;
    LED17_PFCE = 0xFFFFU;
    LED17_PIBC = 0xFFFFU;
    LED17_PBDC = 0xFFFFU;
    assert( LED17_Initialize( ) == LED17_RESULT_OK );
    assert( LED17_PPCMD == LED17_WRITE_COMMAND );
    assert( LED17_PODC == 0xC5U );
    assert( LED17_PSR == 0x00200000UL );
    assert( LED17_PMC == 0xFFFFU );
    assert( LED17_PM == 0xFFDFU );
    assert( LED17_PFC == 0xFFDFU && LED17_PFCE == 0xFFDFU );
    assert( LED17_PIBC == 0xFFDFU && LED17_PBDC == 0xFFDFU );

    LED17_PPROTS = 1U;
    LED17_PMC = 0xFFFFU;
    LED17_PM = 0xFFFFU;
    assert( LED17_Initialize( ) == LED17_RESULT_ERROR );
    assert( LED17_PMC == 0xFFFFU && LED17_PM == 0xFFFFU );
    assert( failCount == 1U );
    return 0;
}
