#ifndef SR04_H
#define SR04_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel_Event.h"
#include "PORT.h"
#include "TAUJ.h"

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    SR04_OK,
    SR04_NOT_INITIALIZED,
    SR04_TIMEOUT,
    SR04_OUT_OF_RANGE,
    SR04_ERROR
};

/*-------------------------------------------------------------------------------------------------
    SR04
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    PORT trigger;
    PORT echo;
    TAUJ capture;
    TAUJ timeout;
    Kernel_Event event;
    volatile uint32 captureValue;
    volatile uint8 result;
} SR04;

/* TAUJ1 channels 2 and 3 and the configured pins are exclusively owned.
   Construct after MCAL startup. Measure blocks until the capture or 40 ms
   timeout interrupt and requires an interrupt-enabled kernel thread.
   If both are pending, the first serviced interrupt determines the result. */
void SR04_Constructor( SR04 *this );
uint32 SR04_Measure( SR04 *this, uint32 *distanceCm );

#endif
