#ifndef THREAD_ENC_H
#define THREAD_ENC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "LCD2004.h"

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
/* Configure before starting the thread; the LCD object must outlive it. */
void ThreadENC_Configure( LCD2004 *lcd );
/* The accumulated count and partial notch survive a DeepSTOP wake. */
void ThreadENC( void );

#endif
