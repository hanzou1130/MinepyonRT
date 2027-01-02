#ifndef THREAD_ENC_H
#define THREAD_ENC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "LCD.h"

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
/* Configure before starting the thread; the LCD object must outlive it. The count
   is sent through the transmitter each time it changes. */
void ThreadENC_Configure( LCD *lcd, void ( *transmit )( const char *text ) );
/* The accumulated count and partial notch survive a DeepSTOP wake. */
void ThreadENC( void );

#endif
