/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include <string.h>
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
    prototype
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_TransmitAt( VDI *this , uint8 x , uint8 y , const char *text );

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
    this->vdi.TransmitAt = LCD_TransmitAt;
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
    MutexLock( &this->mutex );
    LCD_SetCursorUnlocked( this , x , y );
    result = this->busResult;
    MutexUnlock( &this->mutex );

    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_Transmit
-------------------------------------------------------------------------------------------------*/
uint32  LCD_Transmit( LCD *this , const char *buffer )
{
    uint32 result;

    MutexLock( &this->mutex );
    LCD_TransmitUnlocked( this , buffer );
    result = this->busResult;
    MutexUnlock( &this->mutex );
    return LCD_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    LCD_TransmitAt
-------------------------------------------------------------------------------------------------*/
static uint32 LCD_TransmitAt( VDI *this , uint8 x , uint8 y , const char *text )
{
    LCD    *device = ( LCD * )this->context;
    uint32  result;

    if ( ( x >= LCD_ROWS )
         || ( y >= LCD_COLUMNS )
         || ( strlen( text ) > ( size_t )( LCD_COLUMNS - y ) ) )
    {
        LCD_CheckResult( RIIC_RESULT_INVALID );
        return VDI_IO_ERROR;
    }
    MutexLock( &device->mutex );
    LCD_SetCursorUnlocked( device , x , y );
    LCD_TransmitUnlocked( device , text );
    result = device->busResult;
    MutexUnlock( &device->mutex );
    return ( LCD_CheckResult( result ) == RIIC_RESULT_OK ) ? VDI_OK : VDI_IO_ERROR;
}
