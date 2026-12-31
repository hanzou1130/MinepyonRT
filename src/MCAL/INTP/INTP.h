#ifndef INTP_H
#define INTP_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "PORT.h"
#include "ICU.h"

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    INTP_RESULT_OK,
    INTP_RESULT_INVALID,
    INTP_RESULT_BUSY,
    INTP_RESULT_ERROR
};

/*-------------------------------------------------------------------------------------------------
    INTP
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    PORT                base;
    uint8               intpChannel;
    uint16              icuChannel;
    ICU_ExternalSense   sense;
    ICU_CCALLBACK       callback;
    void *              context;
    uint8               enabled;
} INTP;

/* Object and callback pointers must be valid. Construct, initialize, set
   sense/callback, then enable. Call order is the caller's responsibility.
   Do not copy active objects or select the same
   INTP signal on multiple pins. Serialize operations per object.
   Callbacks run in interrupt context and must not block, use floating point,
   or enable nested interrupts. */

void        INTP_InitConfig ( INTP * this );
void        INTP_Constructor( INTP * this, uint8 port, uint8 pin, uint8 intpChannel, uint16 icuChannel );
uint32      INTP_Initialize ( INTP * this );
uint32      INTP_SetSense   ( INTP * this, ICU_ExternalSense sense );
uint32      INTP_SetCallback( INTP * this, ICU_CCALLBACK callback, void * context );
uint32      INTP_Enable     ( INTP * this );
uint32      INTP_Disable    ( INTP * this );

/*-------------------------------------------------------------------------------------------------
    INTP_AsPort
-------------------------------------------------------------------------------------------------*/
static inline PORT * INTP_AsPort( INTP * this )
{
    return & this->base;
}

/*-------------------------------------------------------------------------------------------------
    INTP_AsPortConst
-------------------------------------------------------------------------------------------------*/
static inline const PORT * INTP_AsPortConst( const INTP * this )
{
    return & this->base;
}

#endif
