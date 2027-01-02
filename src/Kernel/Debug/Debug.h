#ifndef DEBUG_H
#define DEBUG_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "VDI.h"

struct LCD;
struct RIIC;
struct RLIN3;

/*-------------------------------------------------------------------------------------------------
    Debug_Class
-------------------------------------------------------------------------------------------------*/
typedef struct Debug
{
    VDI * device;
} Debug;

/*-------------------------------------------------------------------------------------------------
    Debug_API
-------------------------------------------------------------------------------------------------*/
/* Shared application objects; construct them before use. */
Debug *Debug_GetInstance( void );
struct LCD *Debug_GetDisplay( void );
struct RLIN3 *Debug_GetSerial( void );
struct RIIC *Debug_GetLcdBus( void );
/* Called once by Kernel_Constructor to configure application objects. */
void Debug_ConfigureApplication( void );
void Debug_TransmitApplication( const char *text );

/* Object and text pointers must be valid; a null device leaves the object uninitialized. */
void    Debug_Constructor   ( Debug *this , VDI  *device );
uint32  Debug_Transmit      ( Debug *this , const char *text );
uint32  Debug_Receive       ( Debug *this , char *text , uint32 size );
/* x is the row and y is the column. The formatted text must fit in 79 characters.
   Output to other devices is also mirrored to the serial port. */
uint32  Debug_CPrintf       ( VDI *device , uint8 x , uint8 y , const char *format , ... );

/* Configure the single debug thread before starting it; the Debug object and
   its device must outlive the thread. */
void    Kernel_DebugConfigure( Debug *debug );
void    Kernel_Debug         ( void );

#endif
