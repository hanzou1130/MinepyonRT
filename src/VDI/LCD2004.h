#ifndef LCD2004_H
#define LCD2004_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "RIIC.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define LCD2004_COLUMNS     20U
#define LCD2004_ROWS        4U

typedef struct
{
    VDI vdi;
} LCD2004;

/* The VDI transmit operation writes and pads the fourth row; receive is unsupported. */
void        LCD_Constructor  ( LCD2004 * this );
/* PCF8574 backpack, 4-bit mode. Calls are serialized in thread context. */
RIIC_Result LCD_Initialize   ( uint8 address7 );
RIIC_Result LCD_Clear        ( void );
RIIC_Result LCD_SetCursor    ( uint8 row, uint8 column );
RIIC_Result LCD_Transmit     ( uint8 row, const char *text );
/* Writes without padding or wrapping; invalid position or null text is rejected. */
RIIC_Result LCD_WriteStringAt( uint8 row, uint8 column, const char *text );

#endif
