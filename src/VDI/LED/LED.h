#ifndef LED_H
#define LED_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "PORT.h"

/*-------------------------------------------------------------------------------------------------
    LED
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    PORT base;
} LED;

/* Construction configures the selected pin for peripheral function 1;
   the caller must select a pin supporting the intended timer output.
   Boot or interrupt-enabled thread context only.
   PORT views must not outlive the LED object.
   PORT handles errors through Kernel_Fail; LED does not inspect PORT results. */

void LED_Constructor( LED *this, uint8 channel, uint8 pin );

/*-------------------------------------------------------------------------------------------------
    LED_AsPort
-------------------------------------------------------------------------------------------------*/
static inline PORT *LED_AsPort( LED *this )
{
    return &this->base;
}

/*-------------------------------------------------------------------------------------------------
    LED_AsPortConst
-------------------------------------------------------------------------------------------------*/
static inline const PORT *LED_AsPortConst( const LED *this )
{
    return &this->base;
}

#endif
