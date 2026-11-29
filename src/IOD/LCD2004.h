#ifndef LCD2004_H
#define LCD2004_H

#include "RIIC.h"

#define LCD2004_COLUMNS     20U
#define LCD2004_ROWS        4U

/* PCF8574 backpack, 4-bit mode */
RIIC_Result LCD_Initialize   ( uint8_t address7 );
RIIC_Result LCD_Clear        ( void );
RIIC_Result LCD_SetCursor    ( uint8_t row, uint8_t column );
RIIC_Result LCD_WriteString  ( uint8_t row, const char *text );

#endif
