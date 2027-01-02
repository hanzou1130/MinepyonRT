#ifndef ENC_H
#define ENC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "PORT.h"

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    ENC_RESULT_OK,
    ENC_RESULT_INVALID,
    ENC_RESULT_BUSY,
    ENC_RESULT_PORT_ERROR
};

/*-------------------------------------------------------------------------------------------------
    ENC
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    PORT e0;
    PORT e1;
    uint8 filterControl;
    uint8 filterEnable;
    uint8 initialized;
    Kernel_Event changed;
} ENC;

/* ENCA0 is exclusively owned by one initialized object. Construct before use
   and do not copy an initialized object. This driver configures P10_9/P10_10
   for quadrature counting and enables their digital input filters. The filter
   timing is shared with the other ENCA0 inputs; preserve exclusive ownership
   of that configuration while this object is initialized. The caller must
   initialize CGC first so CKSCLK_IPERI1 is available. The counter is 16-bit
   and wraps naturally. Output pointers must be valid. Serialize operations
   on the object. ENC_WaitChange blocks the calling thread until the counter
   moves, using the compare 0 interrupt (INTENCA0I0). Changes that occur
   between waits are reported by the next wait. */
void        ENC_Constructor( ENC *this );
void        ENC_Destructor ( ENC *this );
uint32      ENC_Initialize ( ENC *this, uint16 initialCount );
uint32      ENC_Start      ( ENC *this );
uint32      ENC_Stop       ( ENC *this );
uint32      ENC_SetCount   ( ENC *this, uint16 count );
uint32      ENC_GetCount   ( ENC *this, uint16 *count );
uint32      ENC_IsRunning  ( ENC *this, uint8 *running );
uint32      ENC_WaitChange ( ENC *this );

#endif
