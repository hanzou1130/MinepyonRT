#ifndef LCD2004_H
#define LCD2004_H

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

#define LCD2004_COLUMNS     20U
#define LCD2004_ROWS        4U

/*-------------------------------------------------------------------------------------------------
    LCD2004_Class
-------------------------------------------------------------------------------------------------*/
typedef struct LCD2004
{
    VDI vdi;
    RIIC * riic;
    Mutex mutex;
    uint32 busResult;
    uint8 address;
} LCD2004;

/* Object and text pointers must be valid.
   The VDI transmit operation writes the first row without padding; receive is unsupported. */
/* PCF8574 backpack on the supplied RIIC object. An invalid address leaves the object unusable. */
void    LCD_Constructor  ( LCD2004 * this, RIIC * riic, uint8 address7 );
/* 4-bit mode. Calls on one object are serialized. */
uint32  LCD_Initialize   ( LCD2004 * this );
uint32  LCD_Clear        ( LCD2004 * this );
uint32  LCD_SetCursor    ( LCD2004 * this, uint8 row, uint8 column );
/* Writes the complete string without padding or truncation. */
uint32  LCD_Transmit     ( LCD2004 * this, uint8 row, const char *text );
/* Writes without padding or wrapping; invalid position is rejected. */
uint32  LCD_WriteStringAt( LCD2004 * this, uint8 row, uint8 column, const char *text );
/* Executes a valid operation with LCD access suspended, then releases the mutex.
   The operation must restore the external bus before returning and must not
   call LCD functions. Other threads wait until the operation returns. */
uint32  LCD_Suspend      ( LCD2004 * this, void ( *operation )( void ) );

#endif
