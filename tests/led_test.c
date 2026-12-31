#include <assert.h>
#include <setjmp.h>
#include "type.h"
#include "LED.h"
#include "PORT.h"

static volatile uint16 registers16[ 0x4122U / 2U ];
static volatile uint32 registers32[ 0x4C24U / 4U ];
static uint32 failCount;
static uint8 portLocked;
static jmp_buf failJump;
static uint8 failureExpected;

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
    assert( failureExpected != 0U );
    longjmp( failJump, 1 );
}

#undef REG16
#undef REG32
#define REG16( address ) ( registers16[ ( ( address ) - 0xFFC10000UL ) / 2U ] )
#define REG32( address ) ( registers32[ ( ( address ) - 0xFFC10000UL ) / 4U ] )
#include "../src/MCAL/PORT/PORT.c"
#include "../src/VDI/LED/LED.c"

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    assert( mutex == &portMutex && portLocked == 0U );
    portLocked = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( mutex == &portMutex && portLocked != 0U );
    portLocked = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    LED led;
    LED alternateLed;

    REG32( 0xFFC14520UL ) = 0xE5U;
    REG16( 0xFFC10420UL ) = 0xFFFFU;
    REG16( 0xFFC10320UL ) = 0xFFFFU;
    REG16( 0xFFC10520UL ) = 0xFFFFU;
    REG16( 0xFFC10620UL ) = 0xFFFFU;
    REG16( 0xFFC14020UL ) = 0xFFFFU;
    REG16( 0xFFC14120UL ) = 0xFFFFU;
    LED_Constructor( &led, 8U, 5U );
    assert( REG32( 0xFFC14C20UL ) == 0xA5UL );
    assert( REG32( 0xFFC14520UL ) == 0xC5U );
    assert( REG32( 0xFFC10120UL ) == 0x00200000UL );
    assert( REG16( 0xFFC10420UL ) == 0xFFFFU );
    assert( REG16( 0xFFC10320UL ) == 0xFFDFU );
    assert( REG16( 0xFFC10520UL ) == 0xFFDFU && REG16( 0xFFC10620UL ) == 0xFFDFU );
    assert( REG16( 0xFFC14020UL ) == 0xFFDFU && REG16( 0xFFC14120UL ) == 0xFFDFU );

    assert( PORT_Write( LED_AsPort( &led ), PORT_LEVEL_HIGH ) == PORT_RESULT_OK );
    assert( REG32( 0xFFC10120UL ) == 0x00000020UL );

    REG16( 0xFFC10400UL ) = 0x0004U;
    REG16( 0xFFC10300UL ) = 0xFFFFU;
    REG16( 0xFFC10500UL ) = 0xFFFFU;
    LED_Constructor( &alternateLed, 0U, 1U );
    assert( REG16( 0xFFC10400UL ) == 0x0006U );
    assert( REG16( 0xFFC10300UL ) == 0xFFFDU );
    assert( REG16( 0xFFC10500UL ) == 0xFFFDU );
    assert( REG32( 0xFFC10100UL ) == 0x00020000UL );
    assert( PORT_Write( LED_AsPort( &alternateLed ), PORT_LEVEL_HIGH ) == PORT_RESULT_OK );
    assert( REG32( 0xFFC10100UL ) == 0x00000002UL );

    REG32( 0xFFC14B20UL ) = 1U;
    REG16( 0xFFC10420UL ) = 0xFFFFU;
    REG16( 0xFFC10320UL ) = 0xFFFFU;
    failureExpected = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        LED_Constructor( &led, 8U, 5U );
        assert( 0 );
    }
    failureExpected = 0U;
    assert( REG16( 0xFFC10420UL ) == 0xFFFFU && REG16( 0xFFC10320UL ) == 0xFFFFU );
    assert( failCount == 1U );

    return 0;
}
