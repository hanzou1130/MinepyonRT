/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "Mutex.h"
#include "LCD2004.h"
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
static uint8 s_address;
static RIIC_Result s_busResult;
static Mutex s_mutex = Mutex_INITIALIZER;

static const uint8 s_rowOffset[ LCD2004_ROWS ] = { 0x00U, 0x40U, 0x14U, 0x54U };

/*-------------------------------------------------------------------------------------------------
    LCD_CheckResult
-------------------------------------------------------------------------------------------------*/
static RIIC_Result LCD_CheckResult( RIIC_Result result )
{
    if ( result != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    LCD_VDITransmit
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_VDITransmit( VDI * this, const char * text )
{
    RIIC_Result result;

    if ( this == NULL || text == NULL )
    {
        KernelFail( );
        return VDI_INVALID;
    }
    result = LCD_Transmit( 3U, text );
    switch ( result )
    {
        case RIIC_RESULT_OK:               return VDI_OK;
        case RIIC_RESULT_NACK:
            KernelFail( );
            return VDI_NACK;
        case RIIC_RESULT_ARBITRATION_LOST:
            KernelFail( );
            return VDI_ARBITRATION_LOST;
        case RIIC_RESULT_TIMEOUT:
            KernelFail( );
            return VDI_TIMEOUT;
        case RIIC_RESULT_INVALID:
            KernelFail( );
            return VDI_INVALID;
        default:
            KernelFail( );
            return VDI_IO_ERROR;
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_Constructor
-------------------------------------------------------------------------------------------------*/
void LCD_Constructor( LCD2004 * this )
{
    if ( this == NULL )
    {
        KernelFail( );
        return;
    }

    this->vdi.Transmit = LCD_VDITransmit;
    this->vdi.Receive = NULL;
    this->vdi.context = this;
}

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
    LCD_Unlock
-------------------------------------------------------------------------------------------------*/
static RIIC_Result LCD_Unlock( RIIC_Result result )
{
    if ( MutexUnlock( & s_mutex ) != KERNEL_OK )
    {
        KernelFail( );
        return RIIC_RESULT_INVALID;
    }
    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_ClearUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_ClearUnlocked( void )
{
    LCD_WriteByte( LCD_CMD_CLEAR, 0U );
    Delay_us( 3000U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursorUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_SetCursorUnlocked( uint8 row, uint8 column )
{
    if ( row >= LCD2004_ROWS )
    {
        row = 0U;
    }
    LCD_WriteByte( ( uint8 )( LCD_CMD_SET_DDRAM | ( s_rowOffset[ row ] + column ) ), 0U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Initialize
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_Initialize ( uint8 address7 )
{
    if ( MutexLock( & s_mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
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
    LCD_ClearUnlocked( );
    LCD_WriteByte( LCD_CMD_ENTRY_MODE, 0U );
    LCD_WriteByte( LCD_CMD_DISPLAY_ON, 0U );
    return LCD_Unlock( s_busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Clear
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_Clear ( void )
{
    if ( MutexLock( & s_mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_ClearUnlocked( );
    return LCD_Unlock( s_busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursor
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_SetCursor ( uint8 row, uint8 column )
{
    if ( row >= LCD2004_ROWS || column >= LCD2004_COLUMNS )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    if ( MutexLock( & s_mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_SetCursorUnlocked( row, column );
    return LCD_Unlock( s_busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Transmit
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_Transmit ( uint8 row, const char * text )
{
    uint8 i;

    if ( text == NULL || row >= LCD2004_ROWS )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    if ( MutexLock( & s_mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }

    LCD_SetCursorUnlocked( row, 0U );

    for ( i = 0U ; i < LCD2004_COLUMNS ; i++ )
    {
        char c;

        c = ( * text != '\0' ) ? * text ++ : ' ';
        LCD_WriteByte( ( uint8 )c, LCD_RS );
    }
    return LCD_Unlock( s_busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteStringAt
-------------------------------------------------------------------------------------------------*/
RIIC_Result LCD_WriteStringAt ( uint8 row, uint8 column, const char * text )
{
    if ( row >= LCD2004_ROWS || column >= LCD2004_COLUMNS || text == 0 )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }

    if ( MutexLock( & s_mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_SetCursorUnlocked( row, column );
    while ( column < LCD2004_COLUMNS && *text != '\0' && s_busResult == RIIC_RESULT_OK )
    {
        LCD_WriteByte( ( uint8 ) *text ++ , LCD_RS );
        column++;
    }
    return LCD_Unlock( s_busResult );
}
