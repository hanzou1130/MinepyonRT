/*-------------------------------------------------------------------------------------------------
    LAYER   :   MCAL
    FILE    :   TAUJ.h
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   TAUJ Driver
-------------------------------------------------------------------------------------------------*/

#ifndef TAUJ_H
#define TAUJ_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "ICU.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define TAUJ_UNIT           4U
#define TAUJ_CHANNEL        4U

/*-------------------------------------------------------------------------------------------------
    TAUJ_Class
-------------------------------------------------------------------------------------------------*/
/* Object pointers must be valid. Units and channels are numbered 0 to 3.
   The caller assigns one object per unit/channel pair and configures output pins.
   Serialize operations on channels in the same unit and across units 0 and 2.
   Constructed objects must not be copied and must outlive registered callbacks.
   Initialization requires all channels in the selected unit to be stopped.
   Units 0 and 2 also require both units stopped while their shared clock is set.
   Units 1 and 3 require the CGC-configured 80 MHz peripheral clock.
   InitConfig is only for a new or destroyed object; construct and initialize
   before other operations. SetMode requires the channel to be stopped.
   SetReload writes the data register; capture modes may ignore writes.
   Callbacks run in interrupt context and follow ICU callback restrictions.
   Stop masks the interrupt; Start reenables it when a callback is registered.
   Operation failures invoke Kernel_Fail and do not return. */
typedef struct
{
    uint32 baseAddress;
    uint8 unit;
    uint8 channel;
    ICU_CCALLBACK callback;
    void *context;
} TAUJ;

/*-------------------------------------------------------------------------------------------------
    TAUJ_API
-------------------------------------------------------------------------------------------------*/
void        TAUJ_InitConfig ( TAUJ *this );
void        TAUJ_Constructor( TAUJ *this, uint8 unit, uint8 channel );
void        TAUJ_Destructor ( TAUJ *this );
void        TAUJ_Initialize ( TAUJ *this, uint64 periodMs );
void        TAUJ_Start      ( TAUJ *this );
void        TAUJ_Stop       ( TAUJ *this );
uint32      TAUJ_GetCounter ( TAUJ *this );
uint32      TAUJ_GetReload  ( TAUJ *this );
void        TAUJ_SetReload  ( TAUJ *this, uint32 reload );
void        TAUJ_SetMode    ( TAUJ *this, uint16 cmor, uint8 cmur );
uint8       TAUJ_IsRunning  ( TAUJ *this );
void        TAUJ_SetCallback( TAUJ *this, ICU_CCALLBACK callback, void *context );
void        TAUJ_HandleInterrupt( TAUJ *this );

#endif
