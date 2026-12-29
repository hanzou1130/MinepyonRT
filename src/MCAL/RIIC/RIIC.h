#ifndef RIIC_H
#define RIIC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/* The RIIC0_* API drives RIIC1: SDA = P9_0, SCL = P9_1 (7th alternative function) */
/*-------------------------------------------------------------------------------------------------
    RIIC_Result
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    RIIC_RESULT_OK = 0,
    RIIC_RESULT_NACK,
    RIIC_RESULT_ARBITRATION_LOST,
    RIIC_RESULT_TIMEOUT,
    RIIC_RESULT_INVALID
} RIIC_Result;

/* Initialize once before use. clockHz must be nonzero; the hardware specifies
   a maximum SCL of 400 kHz. SCL depends on the assumed 40 MHz clock. */
void        RIIC0_Initialize ( uint32 clockHz );
/* One writer; call from a running thread with interrupts enabled. The buffer
   must remain valid until return. A transfer timeout resets RIIC and requires
   bus recovery and reinitialization before another transfer. */
RIIC_Result RIIC0_Write      ( uint8 address7, const uint8 *data, uint16 size );
/* Stop waits for an active transfer. New writes during stopping or while stopped
   are errors. The bus must be free after the transfer. Resume restores the
   previous bitrate. Both functions require thread context with interrupts enabled. */
RIIC_Result RIIC0_Stop       ( void );
RIIC_Result RIIC0_Resume     ( void );

#endif
