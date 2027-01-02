#ifndef LCD_H
#define LCD_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Mutex.h"
#include "RIIC.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define LCD_ADDRESS         0x27U

#define LCD_COLUMNS     20U
#define LCD_ROWS        4U

/*-------------------------------------------------------------------------------------------------
    LCD_Class
-------------------------------------------------------------------------------------------------*/
typedef struct LCD
{
    VDI vdi;
    RIIC * riic;
    Mutex mutex;
    uint32 busResult;
    uint8 address;
} LCD;

/* Object and text pointers must be valid.
   The VDI transmit operation writes the first row without padding; receive is unsupported. */
/* PCF8574 backpack on the supplied RIIC object. An invalid address leaves the object unusable. */
void    LCD_Constructor  ( LCD * this, RIIC * riic, uint8 address7 );
/* 4-bit mode. Calls on one object are serialized. */
uint32  LCD_Initialize   ( LCD * this );
uint32  LCD_Suspend      ( LCD * this, void ( *operation )( void ) );

uint32  LCD_Clear        ( LCD * this );
uint32  LCD_SetCursor    ( LCD * this, uint8 row, uint8 column );
/* Writes the complete string without padding or truncation. */
uint32  LCD_Transmit     ( LCD * this , const char *buffer );
/* Supports d, i, u and s conversions, %% and the -, +, space and 0 flags,
   decimal width and precision up to 20, and the l modifier for integers.
   Dynamic width/precision and other conversions are rejected. Output must
   fit in the remaining columns; invalid positions are rejected. */
uint32  LCD_Cprintf     ( LCD * this, uint8 row, uint8 column, const char *format, ... );
/* Executes a valid operation with LCD access suspended, then releases the mutex.
   The operation must restore the external bus before returning and must not
   call LCD functions. Other threads wait until the operation returns. */

#endif
