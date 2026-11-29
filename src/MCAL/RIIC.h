#ifndef RIIC_H
#define RIIC_H

#include <stdint.h>

/* The RIIC0_* API drives RIIC1: SDA = P9_0, SCL = P9_1 (7th alternative function) */
typedef enum
{
    RIIC_RESULT_OK = 0,
    RIIC_RESULT_NACK,
    RIIC_RESULT_ARBITRATION_LOST,
    RIIC_RESULT_TIMEOUT
} RIIC_Result;

/* clockHz must be nonzero; SCL depends on the assumed 40 MHz clock and bus timing. */
void        RIIC0_Initialize ( uint32_t clockHz );
RIIC_Result RIIC0_Write      ( uint8_t address7, const uint8_t *data, uint16_t size );

#endif
