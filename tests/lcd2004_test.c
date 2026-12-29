#include <assert.h>
#include "type.h"
#include "Kernel.h"
#include "Mutex.h"
#include "LCD2004.h"
#include "RIIC.h"
#include "Debug.h"
#include "VDI.h"

#include "../src/VDI/LCD2004.c"
#include "../src/VDI/VDI.c"
#include "../src/Kernel/Debug/Debug.c"

static uint8 writes[ 128 ];
static RIIC riicBus;
static LCD2004 lcd;
static uint32 writeCount;
static uint32 nextResult;
static uint32 failAt;
static uint32 lockCalls;
static uint32 unlockCalls;
static uint8 locked;
static uint8 lockFailure;
static uint8 testContention;
static uint32 failCount;

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex * mutex )
{
    assert( mutex == & lcd.mutex );
    if ( lockFailure != 0U || locked != 0U )
    {
        return KERNEL_INVALID;
    }
    locked = 1U;
    lockCalls ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex * mutex )
{
    assert( mutex == & lcd.mutex && locked != 0U );
    locked = 0U;
    unlockCalls ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Write
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Write( RIIC * device, uint8 address7, const uint8 * data, uint16 size )
{
    assert( device == &riicBus );
    assert( address7 == 0x27U );
    assert( locked != 0U );
    if ( testContention != 0U )
    {
        testContention = 0U;
        assert( LCD_WriteStringAt( &lcd, 2U, 0U, "other" ) == RIIC_RESULT_INVALID );
    }
    assert( size == 1U );
    assert( writeCount < sizeof( writes ) );
    writes[ writeCount ++  ] = * data;
    return writeCount == failAt ? nextResult : RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ByteAt
-------------------------------------------------------------------------------------------------*/
static uint8 ByteAt( uint32 offset )
{
    return ( uint8 )( ( writes[ offset ] & 0xF0U ) | ( writes[ offset + 2U ] >> 4U ) );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    LCD2004 unusable;
    Debug debug;
    char received[ 2 ];

    nextResult = RIIC_RESULT_OK;
    failAt = 0U;

    LCD_Constructor( &unusable, &riicBus, 0x80U );
    assert( LCD_Initialize( &unusable ) == RIIC_RESULT_INVALID );
    assert( writeCount == 0U && lockCalls == 0U );

    LCD_Constructor( &lcd, &riicBus, 0x27U );
    assert( LCD_Initialize( &lcd ) == RIIC_RESULT_OK );
    writeCount = 0U;
    lockCalls = 0U;
    unlockCalls = 0U;

    testContention = 1U;
    assert( LCD_WriteStringAt( &lcd, 1U, 10U, "AB" ) == RIIC_RESULT_OK );
    assert( testContention == 0U && lockCalls == 1U && unlockCalls == 1U && locked == 0U );
    assert( writeCount == 12U );
    assert( ByteAt( 0U ) == 0xCAU );
    assert( ByteAt( 4U ) == 'A' && ByteAt( 8U ) == 'B' );
    assert( ( writes[ 0 ] & LCD_RS ) == 0U && ( writes[ 4 ] & LCD_RS ) != 0U );

    writeCount = 0U;
    assert( LCD_WriteStringAt( &lcd, 2U, 19U, "AB" ) == RIIC_RESULT_OK );
    assert( writeCount == 8U );
    assert( ByteAt( 0U ) == 0xA7U && ByteAt( 4U ) == 'A' );

    writeCount = 0U;
    assert( LCD_WriteStringAt( &lcd, 4U, 0U, "A" ) == RIIC_RESULT_INVALID );
    assert( LCD_WriteStringAt( &lcd, 0U, 20U, "A" ) == RIIC_RESULT_INVALID );
    assert( LCD_SetCursor( &lcd, 4U, 0U ) == RIIC_RESULT_INVALID );
    assert( LCD_SetCursor( &lcd, 0U, 20U ) == RIIC_RESULT_INVALID );
    assert( LCD_Transmit( &lcd, 4U, "A" ) == RIIC_RESULT_INVALID );
    assert( writeCount == 0U );

    assert( LCD_Transmit( &lcd, 0U, "A" ) == RIIC_RESULT_OK );
    assert( writeCount == 84U );
    assert( ByteAt( 0U ) == 0x80U && ByteAt( 4U ) == 'A' );
    assert( ByteAt( 8U ) == ' ' && ByteAt( 80U ) == ' ' );

    writeCount = 0U;
    nextResult = RIIC_RESULT_NACK;
    failAt = 5U;
    assert( LCD_WriteStringAt( &lcd, 0U, 0U, "A" ) == RIIC_RESULT_NACK );
    assert( writeCount == 5U && locked == 0U && lockCalls == unlockCalls );

    lockFailure = 1U;
    assert( LCD_Clear( &lcd ) == RIIC_RESULT_INVALID );
    assert( locked == 0U && lockCalls == unlockCalls );
    lockFailure = 0U;
    writeCount = 0U;
    failAt = 0U;
    assert( LCD_Initialize( &lcd ) == RIIC_RESULT_OK );
    assert( locked == 0U && lockCalls == unlockCalls );
    writeCount = 0U;
    assert( LCD_SetCursor( &lcd, 1U, 3U ) == RIIC_RESULT_OK );
    assert( ByteAt( 0U ) == 0xC3U && locked == 0U && lockCalls == unlockCalls );
    writeCount = 0U;
    assert( LCD_Clear( &lcd ) == RIIC_RESULT_OK );
    assert( ByteAt( 0U ) == 0x01U && locked == 0U && lockCalls == unlockCalls );

    Debug_Constructor( &debug, &lcd.vdi );
    writeCount = 0U;
    assert( Debug_Transmit( &debug, "RX" ) == VDI_OK );
    assert( writeCount == 84U && ByteAt( 0U ) == 0xD4U );
    assert( ByteAt( 4U ) == 'R' && ByteAt( 8U ) == 'X' && ByteAt( 12U ) == ' ' );
    writeCount = 0U;
    assert( Debug_Transmit( &debug, "12345678901234567890extra" ) == VDI_OK );
    assert( writeCount == 84U && ByteAt( 80U ) == '0' );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_INVALID );

    lockFailure = 1U;
    assert( Debug_Transmit( &debug, "RX" ) == VDI_INVALID );
    lockFailure = 0U;
    writeCount = 0U;
    nextResult = RIIC_RESULT_NACK;
    failAt = 1U;
    assert( Debug_Transmit( &debug, "RX" ) == VDI_NACK && locked == 0U );
    lcd.busResult = RIIC_RESULT_OK;
    writeCount = 0U;
    nextResult = RIIC_RESULT_TIMEOUT;
    assert( Debug_Transmit( &debug, "RX" ) == VDI_TIMEOUT && locked == 0U );
    lcd.busResult = RIIC_RESULT_OK;
    writeCount = 0U;
    nextResult = RIIC_RESULT_ARBITRATION_LOST;
    assert( Debug_Transmit( &debug, "RX" ) == VDI_ARBITRATION_LOST && locked == 0U );
    assert( failCount != 0U );
    return 0;
}
