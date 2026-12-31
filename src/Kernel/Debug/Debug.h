#ifndef DEBUG_H
#define DEBUG_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "VDI.h"

struct LCD2004;
struct RIIC;
struct RLIN3;

/*-------------------------------------------------------------------------------------------------
    Debug_Class
-------------------------------------------------------------------------------------------------*/
typedef struct Debug
{
    VDI * device;
} Debug;

typedef void ( *Debug_ReceiveHandler )( const char *text );

/*-------------------------------------------------------------------------------------------------
    Debug_API
-------------------------------------------------------------------------------------------------*/
/* Shared application objects; construct them before use. */
Debug *Debug_GetInstance( void );
struct LCD2004 *Debug_GetDisplay( void );
struct RLIN3 *Debug_GetSerial( void );
struct RIIC *Debug_GetLcdBus( void );
/* Called once by Kernel_Constructor to configure application objects. */
void Debug_ConfigureApplication( void );
void Debug_TransmitApplication( const char *text );

/* Object and text pointers must be valid; a null device leaves the object uninitialized. */
void    Debug_Constructor   ( Debug *this , VDI  *device );
uint32  Debug_Transmit      ( Debug *this , const char *text );
uint32  Debug_Receive       ( Debug *this , char *text , uint32 size );

/* Configure the single debug thread before starting it; the Debug object and
   its device must outlive the thread. Text is valid only during the handler call. */
void    Kernel_DebugConfigure( Debug *debug , Debug_ReceiveHandler handler );
void    Kernel_Debug         ( void );

/* Configure before use; the LCD object must outlive the debug thread. */
void    Debug_DisplayConfigure( struct LCD2004 *display );
void    Debug_DisplayReceived ( const char *text );

#endif
