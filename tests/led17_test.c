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
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/LED17/LED17.c"

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchLock
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchLock( void )
{
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchUnlock
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchUnlock( uint32 psw )
{
    assert( psw == 0U );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    REG32( 0xFFC14520UL ) = 0xE5U;
    REG16( 0xFFC10420UL ) = 0xFFFFU;
    REG16( 0xFFC10320UL ) = 0xFFFFU;
    REG16( 0xFFC10520UL ) = 0xFFFFU;
    REG16( 0xFFC10620UL ) = 0xFFFFU;
    REG16( 0xFFC14020UL ) = 0xFFFFU;
    REG16( 0xFFC14120UL ) = 0xFFFFU;
    assert( LED17_Initialize( ) == LED17_RESULT_OK );
    assert( REG32( 0xFFC14C20UL ) == 0xA5UL );
    assert( REG32( 0xFFC14520UL ) == 0xC5U );
    assert( REG32( 0xFFC10120UL ) == 0x00200000UL );
    assert( REG16( 0xFFC10420UL ) == 0xFFFFU );
    assert( REG16( 0xFFC10320UL ) == 0xFFDFU );
    assert( REG16( 0xFFC10520UL ) == 0xFFDFU && REG16( 0xFFC10620UL ) == 0xFFDFU );
    assert( REG16( 0xFFC14020UL ) == 0xFFDFU && REG16( 0xFFC14120UL ) == 0xFFDFU );

    REG32( 0xFFC14B20UL ) = 1U;
    REG16( 0xFFC10420UL ) = 0xFFFFU;
    REG16( 0xFFC10320UL ) = 0xFFFFU;
    assert( LED17_Initialize( ) == LED17_RESULT_ERROR );
    assert( REG16( 0xFFC10420UL ) == 0xFFFFU && REG16( 0xFFC10320UL ) == 0xFFFFU );
    assert( failCount == 1U );
    return 0;
}
