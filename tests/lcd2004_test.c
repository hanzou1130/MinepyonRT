#include <assert.h>
#include "type.h"

#include "../src/IOD/LCD2004.c"

static uint8 writes[ 128 ];
static uint32 writeCount;
static RIIC_Result nextResult;
static uint32 failAt;

RIIC_Result RIIC0_Write( uint8 address7, const uint8 * data, uint16 size )
{
    assert( address7 == 0x27U );
    assert( size == 1U );
    assert( writeCount < sizeof( writes ) );
    writes[ writeCount ++  ] = * data;
    return writeCount == failAt ? nextResult : RIIC_RESULT_OK;
}

static uint8 ByteAt( uint32 offset )
{
    return ( uint8 )( ( writes[ offset ] & 0xF0U ) | ( writes[ offset + 2U ] >> 4U ) );
}

int main( void )
{
    s_address = 0x27U;
    s_busResult = RIIC_RESULT_OK;
    nextResult = RIIC_RESULT_OK;
    failAt = 0U;

    assert( LCD_WriteStringAt( 1U, 10U, "AB" ) == RIIC_RESULT_OK );
    assert( writeCount == 12U );
    assert( ByteAt( 0U ) == 0xCAU );
    assert( ByteAt( 4U ) == 'A' && ByteAt( 8U ) == 'B' );
    assert( ( writes[ 0 ] & LCD_RS ) == 0U && ( writes[ 4 ] & LCD_RS ) != 0U );

    writeCount = 0U;
    assert( LCD_WriteStringAt( 2U, 19U, "AB" ) == RIIC_RESULT_OK );
    assert( writeCount == 8U );
    assert( ByteAt( 0U ) == 0xA7U && ByteAt( 4U ) == 'A' );

    writeCount = 0U;
    assert( LCD_WriteStringAt( 4U, 0U, "A" ) == RIIC_RESULT_INVALID );
    assert( LCD_WriteStringAt( 0U, 20U, "A" ) == RIIC_RESULT_INVALID );
    assert( LCD_WriteStringAt( 0U, 0U, 0 ) == RIIC_RESULT_INVALID );
    assert( writeCount == 0U );

    assert( LCD_WriteString( 0U, "A" ) == RIIC_RESULT_OK );
    assert( writeCount == 84U );
    assert( ByteAt( 0U ) == 0x80U && ByteAt( 4U ) == 'A' );
    assert( ByteAt( 8U ) == ' ' && ByteAt( 80U ) == ' ' );

    writeCount = 0U;
    nextResult = RIIC_RESULT_NACK;
    failAt = 5U;
    assert( LCD_WriteStringAt( 0U, 0U, "A" ) == RIIC_RESULT_NACK );
    assert( writeCount == 5U );
    return 0;
}
