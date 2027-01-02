#ifndef BME_H
#define BME_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "CSIH.h"

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    BME_OK ,
    BME_NOT_INITIALIZED ,
    BME_DEVICE_ERROR ,
    BME_CALIBRATION_ERROR ,
    BME_TIMEOUT ,
    BME_BUS_ERROR ,
    BME_KERNEL_ERROR
};

/*-------------------------------------------------------------------------------------------------
    BME
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    int32 temperature;
    uint32 pressure;
    uint32 humidity;
} BME_Sample;

typedef struct
{
    CSIH *bus;
    uint8 coefficients1[ 23 ];
    uint8 coefficients2[ 10 ];
    uint8 page;
    uint8 initialized;
    uint32 busResult;
} BME;

/* The bus must be initialized for 16-bit, MSB-first SPI mode 0 or 3.
   The BME object exclusively owns sensor access. Initialize and Measure
   require an interrupt-enabled kernel thread. Results use 0.01 deg C,
   Pa and 0.001 %RH. Measurements use 1x oversampling with gas disabled.
   busResult retains the last CSIH error. */
void BME_Constructor( BME *this , CSIH *bus );
uint32 BME_Initialize( BME *this );
uint32 BME_Measure( BME *this , BME_Sample *sample );

#endif
