#ifndef THREAD_ADC_H
#define THREAD_ADC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "LCD2004.h"

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
/* Starter Kit V3 POT1: connect J11 pins 1-2 and 3-4; J12 pins 3-4 supply AV0REF.
   Configure before starting the thread; dependencies must outlive it. */
void ThreadADC_Configure( LCD2004 *lcd );
void ThreadADC( void );

#endif
