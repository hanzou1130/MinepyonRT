#include <assert.h>
#include <string.h>
#include "type.h"
#include "Kernel.h"
#include "LCD.h"
#include "Mutex.h"
#include "RIIC.h"

static LCD lcd;
static RIIC bus;
static uint8 writes[ 128 ];
static uint32 writeCount;
static uint32 failAt;
static uint32 failCount;
static uint32 locks;
static uint32 unlocks;
static uint8 locked;

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount++;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
void MutexLock( Mutex *mutex )
{
    assert( mutex == &lcd.mutex && locked == 0U );
    locked = 1U;
    locks++;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
void MutexUnlock( Mutex *mutex )
{
    assert( mutex == &lcd.mutex && locked != 0U );
    locked = 0U;
    unlocks++;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Write
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Write( RIIC *device , uint8 address , const uint8 *data , uint16 size )
{
    assert( device == &bus && address == 0x27U && size == 1U && locked != 0U );
    assert( writeCount < sizeof( writes ) );
    writes[ writeCount++ ] = *data;
    return writeCount == failAt ? RIIC_RESULT_NACK : RIIC_RESULT_OK;
}

#include "../src/VDI/LCD/LCD.c"
#include "../src/VDI/VDI.c"
#include "../src/Kernel/Debug/Debug.c"

static uint32 serialCalls;

/*-------------------------------------------------------------------------------------------------
    SerialTransmitAt
-------------------------------------------------------------------------------------------------*/
static uint32 SerialTransmitAt( VDI *device , uint8 x , uint8 y , const char *text )
{
    assert( device == &usb.vdi && x == 1U && y == 2U && strcmp( text , "N7" ) == 0 );
    serialCalls++;
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    WriteAt
-------------------------------------------------------------------------------------------------*/
static uint32 WriteAt( uint8 row , uint8 column , const char *text )
{
    return lcd.vdi.TransmitAt( &lcd.vdi , row , column , text );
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
    uint32 previousFailures;

    LCD_Constructor( &lcd , &bus , 0x27U );
    lcd.busResult = RIIC_RESULT_OK;
    assert( WriteAt( 1U , 0U , "T+025 H052 P0993    " ) == VDI_OK );
    assert( writeCount == 84U && ByteAt( 0U ) == 0xC0U );
    assert( ByteAt( 4U ) == 'T' && ByteAt( 80U ) == ' ' );
    assert( locks == 1U && unlocks == 1U && locked == 0U );

    writeCount = 0U;
    previousFailures = failCount;
    assert( WriteAt( 0U , 19U , "AB" ) == VDI_IO_ERROR );
    assert( WriteAt( 0U , 0U , "123456789012345678901" ) == VDI_IO_ERROR );
    assert( WriteAt( 4U , 0U , "A" ) == VDI_IO_ERROR );
    assert( LCD_SetCursor( &lcd , 0U , 20U ) == RIIC_RESULT_INVALID );
    assert( writeCount == 0U && failCount == previousFailures + 4U );

    failAt = 5U;
    assert( WriteAt( 0U , 0U , "A" ) == VDI_IO_ERROR );
    assert( writeCount == 5U && locked == 0U && locks == unlocks );
    assert( lcd.busResult == RIIC_RESULT_NACK );

    lcd.busResult = RIIC_RESULT_OK;
    writeCount = 0U;
    failAt = 1U;
    assert( LCD_Transmit( &lcd , "A" ) == RIIC_RESULT_NACK );
    assert( writeCount == 1U && locked == 0U && locks == unlocks );

    lcd.busResult = RIIC_RESULT_OK;
    writeCount = 0U;
    failAt = 0U;
    usb.vdi.TransmitAt = SerialTransmitAt;
    assert( Debug_CPrintf( &lcd.vdi , 1U , 2U , "N%u" , 7U ) == VDI_OK );
    assert( serialCalls == 1U && writeCount != 0U );
    writeCount = 0U;
    assert( Debug_CPrintf( &usb.vdi , 1U , 2U , "N%u" , 7U ) == VDI_OK );
    assert( serialCalls == 2U && writeCount == 0U );
    return 0;
}
