#ifndef THREAD_INT_H
#define THREAD_INT_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "LCD.h"

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
/* Startup integration: cstart.asm passes this event to Kernel_Constructor. */
extern Kernel_Event buttonEvent;

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
/* Configure valid dependencies before starting ThreadINT.
   The handler runs with LCD suspended; restore buses before returning. */
void ThreadINT_Configure( LCD *lcd, void ( *deepstop )( void ) );
uint8 ThreadINT_PeripheralsStopped( void );
void ThreadINT_EnterDeepstop( void );
void ThreadINT( void );

#endif
