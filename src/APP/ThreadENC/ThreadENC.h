#ifndef THREAD_ENC_H
#define THREAD_ENC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "LCD.h"

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
/* Configure before starting the thread; the LCD object must outlive it. */
void ThreadENC_Configure( LCD *lcd );
/* Send the latest measured count through the supplied transmitter, if available. */
void ThreadENC_Report( void ( *transmit )( const char *text ) );
/* The accumulated count and partial notch survive a DeepSTOP wake. */
void ThreadENC( void );

#endif
