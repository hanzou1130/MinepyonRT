/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "Debug.h"
#include "Kernel.h"
#include "LCD2004.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "ThreadINT.h"

/*-------------------------------------------------------------------------------------------------
    Debug_TransmitApplication
-------------------------------------------------------------------------------------------------*/
void Debug_TransmitApplication( const char *text )
{
    if ( ThreadINT_PeripheralsStopped( ) == 0U )
    {
        Debug_Transmit( Debug_GetInstance( ), text );
    }
}

/*-------------------------------------------------------------------------------------------------
    Debug_ConfigureApplication
-------------------------------------------------------------------------------------------------*/
void Debug_ConfigureApplication( void )
{
    LCD2004 *lcd = Debug_GetDisplay( );
    Debug *usbDebug = Debug_GetInstance( );
    RLIN3 *usb = Debug_GetSerial( );
    RIIC *lcdBus = Debug_GetLcdBus( );

    Debug_DisplayConfigure( lcd );
    Kernel_Configure( usb, usbDebug, lcdBus, lcd, Debug_TransmitApplication,
                      Debug_DisplayReceived, ThreadINT_EnterDeepstop );
}
