/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include <stdarg.h>
#include "type.h"
#include "Kernel.h"
#include "Mutex.h"
#include "LCD.h"
#include "RIIC.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define LCD_RS          0x01U
#define LCD_EN          0x04U
#define LCD_BACKLIGHT   0x08U

#define LCD_CMD_CLEAR           0x01U
#define LCD_CMD_ENTRY_MODE      0x06U
#define LCD_CMD_DISPLAY_ON      0x0CU
#define LCD_CMD_DISPLAY_OFF     0x08U
#define LCD_CMD_FUNCTION_4BIT   0x28U
#define LCD_CMD_SET_DDRAM       0x80U

/* Loop iterations per microsecond at 120 MHz (conservative) */
#define LOOPS_PER_US            20UL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static const uint8 s_rowOffset[ LCD_ROWS ] = { 0x00U, 0x40U, 0x14U, 0x54U };

/*-------------------------------------------------------------------------------------------------
    LCD_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_CheckResult( uint32 result )
{
    if ( result != RIIC_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Constructor
-------------------------------------------------------------------------------------------------*/
void    LCD_Constructor( LCD * this, RIIC * riic, uint8 address7 )
{
    static const Mutex unlocked = MUTEX_INITIALIZER;

    this->vdi.Transmit  = NULL;
    this->vdi.Receive   = NULL;
    this->vdi.context   = this;
    this->riic          = NULL;
    this->mutex         = unlocked;
    this->busResult     = RIIC_RESULT_INVALID;
    this->address       = 0U;
    if ( address7 <= 0x7FU )
    {
        this->riic = riic;
        this->address = address7;
    }
}

/*-------------------------------------------------------------------------------------------------
    Delay_us
-------------------------------------------------------------------------------------------------*/
static void Delay_us ( uint32 us )
{
    volatile uint32 n;

    for ( n = us * LOOPS_PER_US ; n > 0UL ; n -- )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteBus
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteBus ( LCD * this, uint8 value )
{
    if ( this->busResult == RIIC_RESULT_OK )
    {
        this->busResult = RIIC_Write( this->riic, this->address, & value, 1U );
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteNibble
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteNibble ( LCD * this, uint8 nibble, uint8 rs )
{
    uint8 base;

    base = ( uint8 )( ( nibble << 4U ) | LCD_BACKLIGHT | rs );

    LCD_WriteBus( this, ( uint8 )( base | LCD_EN ) );
    Delay_us( 2U );
    LCD_WriteBus( this, base );
    Delay_us( 50U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteByte
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteByte ( LCD * this, uint8 value, uint8 rs )
{
    LCD_WriteNibble( this, ( uint8 )( value >> 4U ), rs );
    LCD_WriteNibble( this, ( uint8 )( value & 0x0FU ), rs );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Suspend
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Suspend( LCD *this, void ( *operation )( void ) )
{
    MutexLock( &this->mutex );
    operation( );
    MutexUnlock( &this->mutex );
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    LCD_ClearUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_ClearUnlocked( LCD * this )
{
    LCD_WriteByte( this, LCD_CMD_CLEAR, 0U );
    Delay_us( 3000U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursorUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_SetCursorUnlocked( LCD * this, uint8 row, uint8 column )
{
    LCD_WriteByte( this, ( uint8 )( LCD_CMD_SET_DDRAM | ( s_rowOffset[ row ] + column ) ), 0U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_TransmitUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_TransmitUnlocked( LCD *this , const char *buffer )
{
    const char *bp;

    for ( bp = buffer ; *bp != '\0' ; bp++ )
    {
        LCD_WriteByte( this , *bp , LCD_RS );
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_Append
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_Append( char *buffer , uint8 *length , uint8 limit , char value )
{
    if ( *length >= limit )
    {
        return RIIC_RESULT_INVALID;
    }
    buffer[ *length ] = value;
    ( *length )++;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Format
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_Format( char *buffer , uint8 limit , const char *format , va_list args )
{
    uint8 length = 0U;
    uint8 left;
    uint8 zero;
    uint8 plus;
    uint8 space;
    uint8 width;
    uint8 precision;
    uint8 hasPrecision;
    uint8 longValue;
    uint8 digits;
    uint8 zeros;
    uint8 padding;
    uint8 textLength;
    uint8 i;
    char conversion;
    char sign;
    char number[ 20 ];
    const char *text;
    int64 signedValue;
    uint64 magnitude;

    while ( *format != '\0' )
    {
        if ( *format != '%' )
        {
            if ( LCD_Append( buffer , &length , limit , *format++ ) != RIIC_RESULT_OK )
            {
                return RIIC_RESULT_INVALID;
            }
            continue;
        }
        format++;
        if ( *format == '%' )
        {
            if ( LCD_Append( buffer , &length , limit , *format++ ) != RIIC_RESULT_OK )
            {
                return RIIC_RESULT_INVALID;
            }
            continue;
        }
        left = 0U;
        zero = 0U;
        plus = 0U;
        space = 0U;
        while ( ( *format == '-' )
                || ( *format == '0' )
                || ( *format == '+' )
                || ( *format == ' ' ) )
        {
            left |= ( uint8 )( *format == '-' );
            zero |= ( uint8 )( *format == '0' );
            plus |= ( uint8 )( *format == '+' );
            space |= ( uint8 )( *format == ' ' );
            format++;
        }
        width = 0U;
        while ( ( *format >= '0' )
                && ( *format <= '9' ) )
        {
            if ( width > LCD_COLUMNS / 10U )
            {
                return RIIC_RESULT_INVALID;
            }
            width = ( uint8 )( width * 10U + ( uint8 )( *format++ - '0' ) );
            if ( width > LCD_COLUMNS )
            {
                return RIIC_RESULT_INVALID;
            }
        }
        precision = 0U;
        hasPrecision = ( uint8 )( *format == '.' );
        if ( hasPrecision != 0U )
        {
            format++;
            while ( ( *format >= '0' )
                    && ( *format <= '9' ) )
            {
                if ( precision > LCD_COLUMNS / 10U )
                {
                    return RIIC_RESULT_INVALID;
                }
                precision = ( uint8 )( precision * 10U + ( uint8 )( *format++ - '0' ) );
                if ( precision > LCD_COLUMNS )
                {
                    return RIIC_RESULT_INVALID;
                }
            }
        }
        longValue = ( uint8 )( *format == 'l' );
        if ( longValue != 0U )
        {
            format++;
        }
        conversion = *format;
        if ( conversion == '\0' )
        {
            return RIIC_RESULT_INVALID;
        }
        format++;
        sign = '\0';
        digits = 0U;
        zeros = 0U;
        text = number;
        textLength = 0U;
        if ( conversion == 's' )
        {
            if ( ( longValue != 0U )
                 || ( plus != 0U )
                 || ( space != 0U )
                 || ( zero != 0U ) )
            {
                return RIIC_RESULT_INVALID;
            }
            text = va_arg( args , const char * );
            while ( ( ( hasPrecision == 0U )
                      || ( textLength < precision ) )
                    && ( text[ textLength ] != '\0' ) )
            {
                if ( textLength >= LCD_COLUMNS )
                {
                    return RIIC_RESULT_INVALID;
                }
                textLength++;
            }
        }
        else if ( ( conversion == 'd' )
                  || ( conversion == 'i' )
                  || ( conversion == 'u' ) )
        {
            if ( conversion == 'u' )
            {
                if ( ( plus != 0U )
                     || ( space != 0U ) )
                {
                    return RIIC_RESULT_INVALID;
                }
                magnitude = longValue != 0U ? ( uint64 )va_arg( args , unsigned long )
                                            : ( uint64 )va_arg( args , unsigned int );
            }
            else
            {
                signedValue = longValue != 0U ? ( int64 )va_arg( args , long )
                                              : ( int64 )va_arg( args , int );
                if ( signedValue < 0 )
                {
                    sign = '-';
                    magnitude = ( uint64 )( -( signedValue + 1 ) ) + 1U;
                }
                else
                {
                    sign = plus != 0U ? '+' : ( space != 0U ? ' ' : '\0' );
                    magnitude = ( uint64 )signedValue;
                }
            }
            if ( ( magnitude != 0U )
                 || ( hasPrecision == 0U )
                 || ( precision != 0U ) )
            {
                do
                {
                    number[ digits++ ] = ( char )( '0' + ( magnitude % 10U ) );
                    magnitude /= 10U;
                } while ( magnitude != 0U );
            }
            textLength = digits;
            if ( ( hasPrecision != 0U )
                 && ( precision > digits ) )
            {
                zeros = ( uint8 )( precision - digits );
            }
        }
        else
        {
            return RIIC_RESULT_INVALID;
        }
        padding = ( uint8 )( textLength + zeros + ( sign != '\0' ? 1U : 0U ) );
        padding = width > padding ? ( uint8 )( width - padding ) : 0U;
        if ( ( zero != 0U )
             && ( left == 0U )
             && ( hasPrecision == 0U ) )
        {
            zeros = padding;
            padding = 0U;
        }
        if ( left == 0U )
        {
            for ( i = 0U ; i < padding ; i++ )
            {
                if ( LCD_Append( buffer , &length , limit , ' ' ) != RIIC_RESULT_OK )
                {
                    return RIIC_RESULT_INVALID;
                }
            }
        }
        if ( ( sign != '\0' )
             && ( LCD_Append( buffer , &length , limit , sign ) != RIIC_RESULT_OK ) )
        {
            return RIIC_RESULT_INVALID;
        }
        for ( i = 0U ; i < zeros ; i++ )
        {
            if ( LCD_Append( buffer , &length , limit , '0' ) != RIIC_RESULT_OK )
            {
                return RIIC_RESULT_INVALID;
            }
        }
        for ( i = 0U ; i < textLength ; i++ )
        {
            char character = conversion == 's' ? text[ i ] : number[ textLength - i - 1U ];

            if ( LCD_Append( buffer , &length , limit , character ) != RIIC_RESULT_OK )
            {
                return RIIC_RESULT_INVALID;
            }
        }
        if ( left != 0U )
        {
            for ( i = 0U ; i < padding ; i++ )
            {
                if ( LCD_Append( buffer , &length , limit , ' ' ) != RIIC_RESULT_OK )
                {
                    return RIIC_RESULT_INVALID;
                }
            }
        }
    }
    buffer[ length ] = '\0';
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Initialize ( LCD * this )
{
    uint32 result;

    if ( this->riic == NULL )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    MutexLock( &this->mutex );
    this->busResult = RIIC_RESULT_OK;

    Delay_us( 50000U );

    LCD_WriteNibble( this, 0x3U, 0U );
    Delay_us( 5000U );
    LCD_WriteNibble( this, 0x3U, 0U );
    Delay_us( 200U );
    LCD_WriteNibble( this, 0x3U, 0U );
    Delay_us( 200U );
    LCD_WriteNibble( this, 0x2U, 0U );

    LCD_WriteByte( this, LCD_CMD_FUNCTION_4BIT, 0U );
    LCD_WriteByte( this, LCD_CMD_DISPLAY_OFF, 0U );
    LCD_ClearUnlocked( this );
    LCD_WriteByte( this, LCD_CMD_ENTRY_MODE, 0U );
    LCD_WriteByte( this, LCD_CMD_DISPLAY_ON, 0U );
    result = this->busResult;
    MutexUnlock( &this->mutex );
    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Clear
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Clear ( LCD * this )
{
    uint32 result;

    MutexLock( &this->mutex );
    LCD_ClearUnlocked( this );
    result = this->busResult;
    MutexUnlock( &this->mutex );
    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursor
-------------------------------------------------------------------------------------------------*/
uint32 LCD_SetCursor ( LCD *this , uint8 x , uint8 y )
{
    uint32  result;

    if ( ( x >= LCD_ROWS )
         || ( y >= LCD_COLUMNS ) )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    if ( MutexLock( &this->mutex ) != MUTEX_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_SetCursorUnlocked( this , x , y );
    result = this->busResult;
    if ( MutexUnlock( &this->mutex ) != MUTEX_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }

    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Transmit
-------------------------------------------------------------------------------------------------*/
uint32  LCD_Transmit( LCD *this , const char *buffer )
{
    uint32 result;

    if ( MutexLock( &this->mutex ) != MUTEX_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_TransmitUnlocked( this , buffer );
    result = this->busResult;
    if ( MutexUnlock( &this->mutex ) != MUTEX_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Cprintf
-------------------------------------------------------------------------------------------------*/
uint32  LCD_Cprintf( LCD *this , uint8 x , uint8 y , const char* format , ... )
{
    char    buffer[ LCD_COLUMNS + 1U ];
    va_list arg;
    uint32 result;

    if ( ( x >= LCD_ROWS )
         || ( y >= LCD_COLUMNS ) )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    va_start    ( arg    , format );
    result = LCD_Format( buffer , ( uint8 )( LCD_COLUMNS - y ) , format , arg );
    va_end      ( arg );
    if ( result != RIIC_RESULT_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }

    if ( MutexLock( &this->mutex ) != MUTEX_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_SetCursorUnlocked( this , x , y );
    LCD_TransmitUnlocked( this , buffer );
    result = this->busResult;
    if ( MutexUnlock( &this->mutex ) != MUTEX_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    return LCD_CheckResult( result );
}
