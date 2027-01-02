#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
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
static uint8 rejectLock;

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
uint32 MutexLock( Mutex *mutex )
{
    assert( mutex == &lcd.mutex && locked == 0U );
    if ( rejectLock != 0U )
    {
        return MUTEX_INVALID;
    }
    locked = 1U;
    locks++;
    return MUTEX_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( mutex == &lcd.mutex && locked != 0U );
    locked = 0U;
    unlocks++;
    return MUTEX_OK;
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

/*-------------------------------------------------------------------------------------------------
    CheckFormat
-------------------------------------------------------------------------------------------------*/
static void CheckFormat( const char *expected , const char *format , ... )
{
    char buffer[ LCD_COLUMNS + 1U ];
    va_list arguments;
    uint32 result;

    va_start( arguments , format );
    result = LCD_Format( buffer , LCD_COLUMNS , format , arguments );
    va_end( arguments );
    assert( result == RIIC_RESULT_OK );
    assert( strcmp( buffer , expected ) == 0 );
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
    static const char *signedFormats[] =
    {
        "%d" , "%+04d" , "% 8.5d" , "%08d" , "%-8d" , "%.0d" , "%.20d"
    };
    static const int signedValues[] = { 0 , 1 , -1 , 99 , -2147483647 - 1 , 2147483647 };
    static const char *unsignedFormats[] = { "%u" , "%10.6u" , "%020u" };
    static const unsigned int unsignedValues[] = { 0U , 1U , 999U , 0xFFFFFFFFU };
    char expected[ 64 ];
    uint32 previousFailures;
    uint32 i;
    uint32 j;

    for ( i = 0U ; i < sizeof( signedFormats ) / sizeof( signedFormats[ 0 ] ) ; i++ )
    {
        for ( j = 0U ; j < sizeof( signedValues ) / sizeof( signedValues[ 0 ] ) ; j++ )
        {
            if ( snprintf( expected , sizeof( expected ) , signedFormats[ i ] , signedValues[ j ] )
                 <= ( int )LCD_COLUMNS )
            {
                CheckFormat( expected , signedFormats[ i ] , signedValues[ j ] );
            }
        }
    }
    for ( i = 0U ; i < sizeof( unsignedFormats ) / sizeof( unsignedFormats[ 0 ] ) ; i++ )
    {
        for ( j = 0U ; j < sizeof( unsignedValues ) / sizeof( unsignedValues[ 0 ] ) ; j++ )
        {
            if ( snprintf( expected , sizeof( expected ) , unsignedFormats[ i ] , unsignedValues[ j ] )
                 <= ( int )LCD_COLUMNS )
            {
                CheckFormat( expected , unsignedFormats[ i ] , unsignedValues[ j ] );
            }
        }
    }

    CheckFormat( "T+025 H052 P0993    " , "T%+04ld H%03lu P%04lu    " ,
                 25L , 52UL , 993UL );
    CheckFormat( "hello       " , "%-12.12s" , "hello" );
    CheckFormat( "abcdefghijkl" , "%-12.12s" , "abcdefghijklmnop" );
    CheckFormat( "-2147483648" , "%ld" , -2147483647L - 1L );
    CheckFormat( " -0025" , "%6.4d" , -25 );
    CheckFormat( "    " , "%4.0u" , 0U );
    CheckFormat( "  7%" , "%3d%%" , 7 );

    LCD_Constructor( &lcd , &bus , 0x27U );
    lcd.busResult = RIIC_RESULT_OK;
    assert( LCD_Cprintf( &lcd , 1U , 0U , "%s" , "T+025 H052 P0993    " ) == RIIC_RESULT_OK );
    assert( writeCount == 84U && ByteAt( 0U ) == 0xC0U );
    assert( ByteAt( 4U ) == 'T' && ByteAt( 80U ) == ' ' );
    assert( locks == 1U && unlocks == 1U && locked == 0U );

    writeCount = 0U;
    previousFailures = failCount;
    assert( LCD_Cprintf( &lcd , 0U , 19U , "%s" , "AB" ) == RIIC_RESULT_INVALID );
    assert( LCD_Cprintf( &lcd , 0U , 0U , "%s" , "123456789012345678901" ) == RIIC_RESULT_INVALID );
    assert( LCD_Cprintf( &lcd , 4U , 0U , "%s" , "A" ) == RIIC_RESULT_INVALID );
    assert( LCD_SetCursor( &lcd , 0U , 20U ) == RIIC_RESULT_INVALID );
    assert( LCD_Cprintf( &lcd , 0U , 0U , "%f" , 1.0 ) == RIIC_RESULT_INVALID );
    assert( LCD_Cprintf( &lcd , 0U , 0U , "%*d" , 3 , 1 ) == RIIC_RESULT_INVALID );
    assert( writeCount == 0U && failCount == previousFailures + 6U );

    failAt = 5U;
    assert( LCD_Cprintf( &lcd , 0U , 0U , "%s" , "A" ) == RIIC_RESULT_NACK );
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
    rejectLock = 1U;
    previousFailures = failCount;
    assert( LCD_Cprintf( &lcd , 0U , 0U , "%s" , "A" ) == RIIC_RESULT_INVALID );
    assert( failCount == previousFailures + 1U && writeCount == 0U && locked == 0U );
    return 0;
}
