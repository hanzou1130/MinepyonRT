/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "LCD2004.h"
#include "RIIC.h"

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
static uint8 s_address;
static RIIC_Result s_busResult;

static const uint8 s_rowOffset[ LCD2004_ROWS ] = { 0x00U, 0x40U, 0x14U, 0x54U };

/*-------------------------------------------------------------------------------------------------
    Delay_us
-------------------------------------------------------------------------------------------------*/
static void Delay_us ( uint32 us )
{
    volatile uint32 n;

    for ( n = us * LOOPS_PER_US; n > 0UL; n -- )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteBus
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteBus ( uint8 value )
{
    if ( s_busResult == RIIC_RESULT_OK )
    {
        s_busResult = RIIC0_Write( s_address, & value, 1U );
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteNibble
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteNibble ( uint8 nibble, uint8 rs )
{
    uint8 base;

    base = ( uint8 )( ( nibble << 4U ) | LCD_BACKLIGHT | rs );

    LCD_WriteBus( ( uint8 )( base | LCD_EN ) );
    Delay_us( 2U );
    LCD_WriteBus( base );
    Delay_us( 50U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteByte
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteByte ( uint8 value, uint8 rs )
{
    LCD_WriteNibble( ( uint8 )( value >> 4U ), rs );
    LCD_WriteNibble( ( uint8 )( value & 0x0FU ), rs );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Initialize
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_Initialize ( uint8 address7 )
{
    s_address = address7;
    s_busResult = RIIC_RESULT_OK;

    Delay_us( 50000U );

    LCD_WriteNibble( 0x3U, 0U );
    Delay_us( 5000U );
    LCD_WriteNibble( 0x3U, 0U );
    Delay_us( 200U );
    LCD_WriteNibble( 0x3U, 0U );
    Delay_us( 200U );
    LCD_WriteNibble( 0x2U, 0U );

    LCD_WriteByte( LCD_CMD_FUNCTION_4BIT, 0U );
    LCD_WriteByte( LCD_CMD_DISPLAY_OFF, 0U );
    ( void )LCD_Clear( );
    LCD_WriteByte( LCD_CMD_ENTRY_MODE, 0U );
    LCD_WriteByte( LCD_CMD_DISPLAY_ON, 0U );
    return s_busResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Clear
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_Clear ( void )
{
    LCD_WriteByte( LCD_CMD_CLEAR, 0U );
    Delay_us( 3000U );
    return s_busResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursor
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_SetCursor ( uint8 row, uint8 column )
{
    if ( row >= LCD2004_ROWS )
    {
        row = 0U;
    }

    LCD_WriteByte( ( uint8 )( LCD_CMD_SET_DDRAM | ( s_rowOffset[ row ] + column ) ), 0U );
    return s_busResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteString
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_WriteString ( uint8 row, const char * text )
{
    uint8 i;

    ( void )LCD_SetCursor( row, 0U );

    for ( i = 0U; i < LCD2004_COLUMNS; i ++ )
    {
        char c;

        c = ( * text != '\0' ) ? * text ++ : ' ';
        LCD_WriteByte( ( uint8 )c, LCD_RS );
    }
    return s_busResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteStringAt
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_WriteStringAt ( uint8 row, uint8 column, const char * text )
{
    if ( row >= LCD2004_ROWS || column >= LCD2004_COLUMNS || text == 0 )
    {
        return RIIC_RESULT_INVALID;
    }

    ( void )LCD_SetCursor( row, column );
    while ( column < LCD2004_COLUMNS && * text != '\0' && s_busResult == RIIC_RESULT_OK )
    {
        LCD_WriteByte( ( uint8 ) * text ++ , LCD_RS );
        column ++;
    }
    return s_busResult;
}
