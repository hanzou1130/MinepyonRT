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
static const uint8 s_rowOffset[ LCD2004_ROWS ] = { 0x00U, 0x40U, 0x14U, 0x54U };

/*-------------------------------------------------------------------------------------------------
    LCD_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_CheckResult( uint32 result )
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
    uint32 result;

    result = LCD_Transmit( ( LCD2004 * )this->context, 3U, text );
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
void LCD_Constructor( LCD2004 * this, RIIC * riic, uint8 address7 )
{
    static const Mutex unlocked = Mutex_INITIALIZER;

    this->vdi.Transmit = LCD_VDITransmit;
    this->vdi.Receive = NULL;
    this->vdi.context = this;
    this->riic = NULL;
    this->mutex = unlocked;
    this->busResult = RIIC_RESULT_INVALID;
    this->address = 0U;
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

    for ( n = us * LOOPS_PER_US; n > 0UL; n -- )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteBus
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteBus ( LCD2004 * this, uint8 value )
{
    if ( this->busResult == RIIC_RESULT_OK )
    {
        this->busResult = RIIC_Write( this->riic, this->address, & value, 1U );
    }
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteNibble
-------------------------------------------------------------------------------------------------*/
static void LCD_WriteNibble ( LCD2004 * this, uint8 nibble, uint8 rs )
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
static void LCD_WriteByte ( LCD2004 * this, uint8 value, uint8 rs )
{
    LCD_WriteNibble( this, ( uint8 )( value >> 4U ), rs );
    LCD_WriteNibble( this, ( uint8 )( value & 0x0FU ), rs );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Unlock
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_Unlock( LCD2004 * this, uint32 result )
{
    if ( MutexUnlock( & this->mutex ) != KERNEL_OK )
    {
        KernelFail( );
        return RIIC_RESULT_INVALID;
    }
    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_ClearUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_ClearUnlocked( LCD2004 * this )
{
    LCD_WriteByte( this, LCD_CMD_CLEAR, 0U );
    Delay_us( 3000U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursorUnlocked
-------------------------------------------------------------------------------------------------*/
static void LCD_SetCursorUnlocked( LCD2004 * this, uint8 row, uint8 column )
{
    if ( row >= LCD2004_ROWS )
    {
        row = 0U;
    }
    LCD_WriteByte( this, ( uint8 )( LCD_CMD_SET_DDRAM | ( s_rowOffset[ row ] + column ) ), 0U );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Initialize ( LCD2004 * this )
{
    if ( this->riic == NULL )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    if ( MutexLock( & this->mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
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
    return LCD_Unlock( this, this->busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Clear
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Clear ( LCD2004 * this )
{
    if ( MutexLock( & this->mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_ClearUnlocked( this );
    return LCD_Unlock( this, this->busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_SetCursor
-------------------------------------------------------------------------------------------------*/
uint32 LCD_SetCursor ( LCD2004 * this, uint8 row, uint8 column )
{
    if ( row >= LCD2004_ROWS || column >= LCD2004_COLUMNS )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    if ( MutexLock( & this->mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_SetCursorUnlocked( this, row, column );
    return LCD_Unlock( this, this->busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Transmit
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Transmit ( LCD2004 * this, uint8 row, const char * text )
{
    uint8 i;

    if ( row >= LCD2004_ROWS )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    if ( MutexLock( & this->mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }

    LCD_SetCursorUnlocked( this, row, 0U );

    for ( i = 0U ; i < LCD2004_COLUMNS ; i++ )
    {
        char c;

        c = ( * text != '\0' ) ? * text ++ : ' ';
        LCD_WriteByte( this, ( uint8 )c, LCD_RS );
    }
    return LCD_Unlock( this, this->busResult );
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteStringAt
-------------------------------------------------------------------------------------------------*/
uint32 LCD_WriteStringAt ( LCD2004 * this, uint8 row, uint8 column, const char * text )
{
    if ( row >= LCD2004_ROWS || column >= LCD2004_COLUMNS )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }

    if ( MutexLock( & this->mutex ) != KERNEL_OK )
    {
        return LCD_CheckResult( RIIC_RESULT_INVALID );
    }
    LCD_SetCursorUnlocked( this, row, column );
    while ( column < LCD2004_COLUMNS && *text != '\0' && this->busResult == RIIC_RESULT_OK )
    {
        LCD_WriteByte( this, ( uint8 ) *text ++ , LCD_RS );
        column++;
    }
    return LCD_Unlock( this, this->busResult );
}
