/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "Debug.h"
#include "Kernel.h"
#include "LCD.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "ThreadINT.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    Debug_TransmitApplication
-------------------------------------------------------------------------------------------------*/
void Debug_TransmitApplication( const char *text )
{
    if ( ThreadINT_PeripheralsStopped( ) == 0U )
    {
        VDI_Transmit( &Debug_GetSerial( )->vdi, text );
    }
}

/*-------------------------------------------------------------------------------------------------
    Debug_ConfigureApplication
-------------------------------------------------------------------------------------------------*/
void Debug_ConfigureApplication( void )
{
    LCD *lcd = Debug_GetDisplay( );
    Debug *usbDebug = Debug_GetInstance( );
    RLIN3 *usb = Debug_GetSerial( );
    RIIC *lcdBus = Debug_GetLcdBus( );

    Kernel_Configure( usb, usbDebug, lcdBus, lcd, Debug_TransmitApplication,
                      ThreadINT_EnterDeepstop );
}
