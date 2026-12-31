#include <assert.h>
#include <setjmp.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "ICU.h"
#include "INTP.h"
#include "Kernel.h"
#include "PORT.h"

typedef struct
{
    PORT base;
    PORT_Level level;
    uint32 result;
} TestPort;

static union
{
    uint32 words[ 0x4C40 / 4 ];
    uint16 halves[ 0x4C40 / 2 ];
} portRegisters;
static uint8 intc1[ 64 ];
static uint8 intc2[ 358 * 2 ];
static uint8 fcla[ 14 * 4 ];
static uint32 mockPsw;
static uint32 archLocks;
static uint8 portLocked;
static uint32 callbackCount;
static void * callbackContext;
static uint32 failCount;
static uint8 failJumpActive;
static jmp_buf failJump;

/*-------------------------------------------------------------------------------------------------
    PortReg16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 * PortReg16( uint32 address )
{
    assert( address >= 0xFFC10000UL && address < 0xFFC14C40UL );
    return & portRegisters.halves[ ( address - 0xFFC10000UL ) / 2U ];
}

/*-------------------------------------------------------------------------------------------------
    PortReg32
-------------------------------------------------------------------------------------------------*/
static volatile uint32 * PortReg32( uint32 address )
{
    assert( address >= 0xFFC10000UL && address < 0xFFC14C40UL );
    return & portRegisters.words[ ( address - 0xFFC10000UL ) / 4U ];
}

/*-------------------------------------------------------------------------------------------------
    IcuReg8
-------------------------------------------------------------------------------------------------*/
static volatile uint8 * IcuReg8( uint32 address )
{
    if ( address >= 0xFFFEEA00UL && address < 0xFFFEEA40UL )
    {
        return & intc1[ address - 0xFFFEEA00UL ];
    }
    if ( address >= 0xFFFFB000UL && address < 0xFFFFB000UL + sizeof( intc2 ) )
    {
        return & intc2[ address - 0xFFFFB000UL ];
    }
    assert( address >= 0xFFC34020UL && address < 0xFFC34020UL + sizeof( fcla ) );
    return & fcla[ address - 0xFFC34020UL ];
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( * IcuReg8( address ) )
#define REG16( address ) ( * PortReg16( address ) )
#define REG32( address ) ( * PortReg32( address ) )
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/ICU/ICU.c"
#include "../src/MCAL/INTP/INTP.c"
#include "../src/Kernel/Interrupt.c"

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    assert( mutex == &portMutex && mockPsw == 0U && portLocked == 0U );
    portLocked = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( mutex == &portMutex && mockPsw == 0U && portLocked != 0U );
    portLocked = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    uint32 previous = mockPsw;
    archLocks++;
    mockPsw |= 0x20U;
    return previous;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    mockPsw = psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount ++;
    if ( failJumpActive != 0U )
    {
        longjmp( failJump, 1 );
    }
}

/*-------------------------------------------------------------------------------------------------
    Callback
-------------------------------------------------------------------------------------------------*/
static void Callback( void * context )
{
    callbackContext = context;
    callbackCount ++;
}

/*-------------------------------------------------------------------------------------------------
    TestNestedInterrupts
-------------------------------------------------------------------------------------------------*/
static void TestNestedInterrupts( void )
{
    uint32 psw;
    uint32 failures = failCount;

    Kernel_InterruptReset( );
    mockPsw = 0x40U;
    psw = Kernel_DI( );
    assert( psw == 0x40U && mockPsw == 0x60U );
    assert( Kernel_WereInterruptsDisabled( psw ) == 0U );
    psw = Kernel_DI( );
    assert( psw == 0x60U );
    assert( Kernel_WereInterruptsDisabled( psw ) != 0U );
    Kernel_EI( );
    assert( mockPsw == 0x60U );
    Kernel_EI( );
    assert( mockPsw == 0x40U );

    mockPsw = 0xA5U;
    Kernel_DI( );
    Kernel_DI( );
    Kernel_EI( );
    Kernel_EI( );
    assert( mockPsw == 0xA5U );

    mockPsw = 0x40U;
    Kernel_DI( );
    psw = Kernel_InterruptPrepareSwitch( );
    assert( psw == 0x40U && mockPsw == 0x60U );
    Kernel_ArchRestore( psw );
    Kernel_DI( );
    Kernel_EI( );
    assert( mockPsw == 0x40U );

    Kernel_EI( );
    assert( failCount == failures + 1U );
    Kernel_DI( );
    Kernel_DI( );
    Kernel_InterruptPrepareSwitch( );
    assert( failCount == failures + 2U && mockPsw == 0x60U );
    Kernel_EI( );
    Kernel_EI( );
    assert( mockPsw == 0x40U );

    Kernel_DI( );
    interruptDepth = 0xFFFFFFFFUL;
    Kernel_DI( );
    assert( failCount == failures + 3U && interruptDepth == 0xFFFFFFFFUL );
    Kernel_InterruptReset( );
    mockPsw = 0U;
    archLocks = 0U;
    failCount = failures;
}

/*-------------------------------------------------------------------------------------------------
    TestPortWrite
-------------------------------------------------------------------------------------------------*/
static uint32 TestPortWrite( PORT *this, PORT_Level level )
{
    TestPort *port = ( TestPort * )this;

    if ( port->result == PORT_RESULT_OK )
    {
        port->level = level;
    }
    return port->result;
}

/*-------------------------------------------------------------------------------------------------
    TestPortRead
-------------------------------------------------------------------------------------------------*/
static uint32 TestPortRead( PORT *this, PORT_Level *level )
{
    TestPort *port = ( TestPort * )this;

    if ( port->result == PORT_RESULT_OK )
    {
        *level = port->level;
    }
    return port->result;
}

/*-------------------------------------------------------------------------------------------------
    TestVirtualPorts
-------------------------------------------------------------------------------------------------*/
static void TestVirtualPorts( void )
{
    TestPort first;
    TestPort second;
    PORT hardware;
    PORT invalid;
    PORT_VMT vmt;
    PORT_Level level = PORT_LEVEL_LOW;
    uint32 failures = failCount;

    PORT_Constructor( &first.base, 8U, 2U, PORT_OUTPUT );
    PORT_Constructor( &second.base, 10U, 3U, PORT_OUTPUT );
    assert( first.base.vmt == second.base.vmt );
    vmt = *first.base.vmt;
    vmt.Write = TestPortWrite;
    vmt.Read = TestPortRead;
    first.base.vmt = &vmt;
    second.base.vmt = &vmt;
    first.level = PORT_LEVEL_LOW;
    first.result = PORT_RESULT_OK;
    second.level = PORT_LEVEL_LOW;
    second.result = PORT_RESULT_OK;

    assert( PORT_Write( &first.base, PORT_LEVEL_HIGH ) == PORT_RESULT_OK );
    assert( PORT_Read( &first.base, &level ) == PORT_RESULT_OK && level == PORT_LEVEL_HIGH );
    assert( PORT_Read( &second.base, &level ) == PORT_RESULT_OK && level == PORT_LEVEL_LOW );
    first.result = PORT_RESULT_ERROR;
    assert( PORT_Write( &first.base, PORT_LEVEL_LOW ) == PORT_RESULT_ERROR );
    assert( first.level == PORT_LEVEL_HIGH );
    assert( PORT_Read( &first.base, &level ) == PORT_RESULT_ERROR && level == PORT_LEVEL_LOW );
    assert( REG32( 0xFFC10120UL ) == 0UL );

    PORT_Constructor( &hardware, 0U, 2U, PORT_OUTPUT );
    assert( hardware.vmt->SetDrive( &hardware, PORT_DRIVE_HIGH ) == PORT_RESULT_OK );
    assert( ( REG32( 0xFFC14600UL ) & 4UL ) != 0UL );
    assert( hardware.vmt->SetDrive( &hardware, PORT_DRIVE_NORMAL ) == PORT_RESULT_OK );
    assert( ( REG32( 0xFFC14600UL ) & 4UL ) == 0UL );
    PORT_Constructor( &invalid, 255U, 255U, PORT_OUTPUT );
    assert( PORT_Read( &invalid, &level ) == PORT_RESULT_INVALID );
    assert( failCount == failures + 1U );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    INTP input;
    PORT port;
    PORT_Level level;
    uint8 sense;
    uint16 i;

    TestNestedInterrupts( );
    memset( & portRegisters, 0, sizeof( portRegisters ) );
    memset( intc1, 0x8FU, sizeof( intc1 ) );
    memset( intc2, 0x8FU, sizeof( intc2 ) );
    TestVirtualPorts( );
    for ( i = 1U; i < sizeof( intc1 ); i += 2U )
    {
        intc1[ i ] = 0U;
    }
    for ( i = 1U; i < sizeof( intc2 ); i += 2U )
    {
        intc2[ i ] = 0U;
    }
    ICU_Constructor( );

    assert( GetPORT( 1U, 0U ) == NULL );
    assert( GetPORT( 0U, 15U ) == NULL );
    assert( GetPORT( 10U, 15U ) != NULL );
    PORT_Constructor( & port, 8U, 2U, PORT_INPUT );
    assert( PORT_SetFunction( & port, 3U ) == PORT_RESULT_OK );
    assert( ( REG16( 0xFFC10620UL ) & 4U ) != 0U );
    assert( PORT_SetFunction( & port, 5U ) == PORT_RESULT_UNSUPPORTED );
    assert( PORT_SetPeripheralInput( & port, 1U ) == PORT_RESULT_UNSUPPORTED );
    assert( PORT_SetOpenDrain( & port, 1U ) == PORT_RESULT_OK );
    assert( ( REG32( 0xFFC14520UL ) & 4UL ) != 0UL );
    assert( PORT_SetDrive( 8U, 2U, PORT_DRIVE_HIGH ) == PORT_RESULT_UNSUPPORTED );
    REG32( 0xFFC14B00UL ) = 1UL;
    assert( PORT_SetDrive( 0U, 2U, PORT_DRIVE_HIGH ) == PORT_RESULT_ERROR );
    REG32( 0xFFC14B00UL ) = 0UL;
    assert( PORT_Write( & port, PORT_LEVEL_HIGH ) == PORT_RESULT_OK );
    assert( REG32( 0xFFC10120UL ) == 0x00040004UL );
    REG16( 0xFFC10220UL ) = 4U;
    assert( PORT_Read( & port, & level ) == PORT_RESULT_OK && level == PORT_LEVEL_HIGH );
    assert( PORT_Toggle( & port ) == PORT_RESULT_OK );
    assert( REG16( 0xFFC10720UL ) == 4U );
    assert( archLocks == 0U && portLocked == 0U );

    assert( ICU_IsRegistered( 18U ) == 0U );
    assert( ICU_SetCallback( 18U, Callback, NULL ) == ICU_RESULT_OK );
    assert( ICU_GetContext( 18U ) == NULL && ICU_IsRegistered( 18U ) != 0U );
    assert( ICU_SetCallback( 18U, NULL, NULL ) == ICU_RESULT_OK );
    assert( ICU_IsRegistered( 18U ) == 0U );

    assert( ICU_Enable( 37U ) == ICU_RESULT_INVALID );
    assert( ICU_SetCallback( ICU_KERNEL_TICK_CHANNEL, Callback, NULL ) == ICU_RESULT_RESERVED );
    assert( ICU_Disable( ICU_CHANNEL_MAX ) == ICU_RESULT_INVALID );
    assert( ICU_SetExternalSense( 9U, ICU_EXT_SENSE_RISING_EDGE ) == ICU_RESULT_INVALID );
    assert( ICU_SetExternalSense( 13U, ICU_EXT_SENSE_HIGH_LEVEL ) == ICU_RESULT_OK );
    assert( ICU_GetExternalSenseRaw( 13U, & sense ) == ICU_RESULT_OK && sense == 5U );
    assert( ICU_SetCallback( 300U, Callback, & port ) == ICU_RESULT_OK );
    assert( ICU_GetContext( 300U ) == & port );
    assert( ICU_GetContext( ICU_CHANNEL_MAX ) == NULL );
    assert( ICU_Enable( 300U ) == ICU_RESULT_OK );
    assert( intc2[ 600 ] == 0x4FU );
    intc2[ 601 ] = 0x10U;
    ICU_Handler( 300U );
    assert( callbackCount == 1U && ICU_DiagLastChannel == 300U && ICU_DiagHitCount == 1U );
    assert( callbackContext == & port );
    assert( intc2[ 601 ] == 0x10U );
    assert( ICU_ClrRF( 300U ) == ICU_RESULT_OK && intc2[ 601 ] == 0U );
    assert( ICU_GetRF( 300U, &sense ) == ICU_RESULT_OK && sense == 0U );
    assert( ICU_SetRF( 300U ) == ICU_RESULT_OK && intc2[ 601 ] == 0x10U );
    assert( ICU_GetRF( 300U, &sense ) == ICU_RESULT_OK && sense == 1U );
    intc2[ 601 ] = 0x90U;
    assert( ICU_ClrRF( 300U ) == ICU_RESULT_UNSUPPORTED && intc2[ 601 ] == 0x90U );
    assert( ICU_SetRF( 300U ) == ICU_RESULT_UNSUPPORTED && intc2[ 601 ] == 0x90U );
    assert( ICU_Disable( 300U ) == ICU_RESULT_OK && intc2[ 600 ] == 0xCFU );

    INTP_Constructor( & input, 0U, 1U, 0U, 38U );
    assert( INTP_Initialize( & input ) == INTP_RESULT_INVALID );
    INTP_Constructor( & input, 0U, 1U, 0U, 37U );
    assert( INTP_Initialize( & input ) == INTP_RESULT_OK );
    assert( ( REG16( 0xFFC10600UL ) & 2U ) != 0U );
    assert( ( REG16( 0xFFC10500UL ) & 2U ) == 0U );
    assert( ( REG16( 0xFFC10400UL ) & 2U ) != 0U );
    assert( ( REG16( 0xFFC10300UL ) & 2U ) != 0U );
    assert( ( REG16( 0xFFC14000UL ) & 2U ) == 0U );
    assert( ( REG16( 0xFFC14100UL ) & 2U ) == 0U );
    assert( ( REG16( 0xFFC14300UL ) & 2U ) != 0U );
    assert( INTP_Enable( & input ) == INTP_RESULT_INVALID );
    assert( INTP_SetSense( & input, ICU_EXT_SENSE_FALLING_EDGE ) == INTP_RESULT_OK );
    assert( INTP_SetCallback( & input, Callback, & input ) == INTP_RESULT_OK );
    intc2[ 37U * 2U + 1U ] = 0x10U;
    assert( INTP_Enable( & input ) == INTP_RESULT_OK );
    assert( fcla[ 0 ] == 2U && intc2[ 74 ] == 0x4FU && intc2[ 75 ] == 0U );
    assert( INTP_SetSense( & input, ICU_EXT_SENSE_RISING_EDGE ) == INTP_RESULT_BUSY );
    ICU_Handler( 37U );
    assert( callbackCount == 2U && callbackContext == & input );
    assert( INTP_Disable( & input ) == INTP_RESULT_OK );
    assert( ( intc2[ 74 ] & 0x80U ) != 0U && mockPsw == 0U );

    INTP_Constructor( & input, 8U, 2U, 6U, 128U );
    assert( INTP_Initialize( & input ) == INTP_RESULT_OK );
    assert( ( REG16( 0xFFC10620UL ) & 4U ) != 0U );
    INTP_Constructor( & input, 11U, 6U, 13U, 206U );
    assert( INTP_Initialize( & input ) == INTP_RESULT_OK );
    assert( INTP_SetSense( & input, ICU_EXT_SENSE_RISING_EDGE ) == INTP_RESULT_OK );
    assert( fcla[ 13U * 4U ] == 1U );
    REG16( 0xFFC14400UL ) |= 2U;
    INTP_Constructor( & input, 0U, 1U, 0U, 37U );
    assert( INTP_Initialize( & input ) == INTP_RESULT_ERROR );
    assert( ( intc2[ 74 ] & 0x80U ) != 0U );

    failJumpActive = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        ICU_Handler( 36U );
        assert( 0 );
    }
    assert( failCount != 0U );
    return 0;
}
