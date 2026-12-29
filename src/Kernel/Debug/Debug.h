#ifndef DEBUG_H
#define DEBUG_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    Debug_Class
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    VDI * device;
} Debug;

/*-------------------------------------------------------------------------------------------------
    Debug_API
-------------------------------------------------------------------------------------------------*/
/* Object and text pointers must be valid; a null device leaves the object uninitialized. */
void    Debug_Constructor   ( Debug * this, VDI * device );
uint32  Debug_Transmit      ( Debug * this, const char * text );
uint32  Debug_Receive       ( Debug * this, char * text, uint32 size );

#endif
