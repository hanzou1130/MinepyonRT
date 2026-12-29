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
typedef struct
{
    VDI vdi;
    RIIC * riic;
    Mutex mutex;
    uint32 busResult;
    uint8 address;
} LCD2004;

/* Object and text pointers must be valid.
   The VDI transmit operation writes and pads the fourth row; receive is unsupported. */
/* PCF8574 backpack on the supplied RIIC object. An invalid address leaves the object unusable. */
void        LCD_Constructor  ( LCD2004 * this, RIIC * riic, uint8 address7 );
/* 4-bit mode. Calls on one object are serialized. */
uint32 LCD_Initialize   ( LCD2004 * this );
uint32 LCD_Clear        ( LCD2004 * this );
uint32 LCD_SetCursor    ( LCD2004 * this, uint8 row, uint8 column );
uint32 LCD_Transmit     ( LCD2004 * this, uint8 row, const char *text );
/* Writes without padding or wrapping; invalid position is rejected. */
uint32 LCD_WriteStringAt( LCD2004 * this, uint8 row, uint8 column, const char *text );

#endif
