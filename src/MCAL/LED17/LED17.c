/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "type.h"
#include    "Kernel.h"
#include    "LED17.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define LED17_PORT_BASE     0xFFC10000UL
#define LED17_PIN_MASK      0x0020U
#define LED17_WRITE_COMMAND 0x000000A5UL

#define LED17_PSR    REG32( LED17_PORT_BASE + 0x0120UL )
#define LED17_PM     REG16( LED17_PORT_BASE + 0x0320UL )
#define LED17_PMC    REG16( LED17_PORT_BASE + 0x0420UL )
#define LED17_PFC    REG16( LED17_PORT_BASE + 0x0520UL )
#define LED17_PFCE   REG16( LED17_PORT_BASE + 0x0620UL )
#define LED17_PIBC   REG16( LED17_PORT_BASE + 0x4020UL )
#define LED17_PBDC   REG16( LED17_PORT_BASE + 0x4120UL )
#define LED17_PODC   REG32( LED17_PORT_BASE + 0x4520UL )
#define LED17_PPROTS REG32( LED17_PORT_BASE + 0x4B20UL )
#define LED17_PPCMD  REG32( LED17_PORT_BASE + 0x4C20UL )

/*-------------------------------------------------------------------------------------------------
    LED17_Initialize
-------------------------------------------------------------------------------------------------*/
LED17_Result LED17_Initialize( void )
{
    uint32 outputMode = LED17_PODC & ~( uint32 )LED17_PIN_MASK;

    LED17_PPCMD = LED17_WRITE_COMMAND;
    LED17_PODC = outputMode;
    LED17_PODC = ~outputMode;
    LED17_PODC = outputMode;
    if ( ( LED17_PPROTS & 1UL ) != 0UL )
    {
        KernelFail( );
        return LED17_RESULT_ERROR;
    }

    LED17_PSR = ( uint32 )LED17_PIN_MASK << 16U;
    LED17_PMC = ( uint16 )( LED17_PMC & ~LED17_PIN_MASK );
    LED17_PIBC = ( uint16 )( LED17_PIBC & ~LED17_PIN_MASK );
    LED17_PBDC = ( uint16 )( LED17_PBDC & ~LED17_PIN_MASK );
    LED17_PFC = ( uint16 )( LED17_PFC & ~LED17_PIN_MASK );
    LED17_PFCE = ( uint16 )( LED17_PFCE & ~LED17_PIN_MASK );
    LED17_PM = ( uint16 )( LED17_PM & ~LED17_PIN_MASK );
    LED17_PMC = ( uint16 )( LED17_PMC | LED17_PIN_MASK );
    return LED17_RESULT_OK;
}
