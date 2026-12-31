/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "type.h"
#include    "LED.h"
#include    "PORT.h"

/*-------------------------------------------------------------------------------------------------
    LED_Constructor
-------------------------------------------------------------------------------------------------*/
void LED_Constructor( LED *this, uint8 channel, uint8 pin )
{
    PORT *port = LED_AsPort( this );

    PORT_Constructor    ( port , channel , pin , PORT_OUTPUT );
    PORT_SetOpenDrain   ( port , 0U );
    PORT_Write          ( port , PORT_LEVEL_LOW );
    PORT_SetMode        ( port , PORT_MODE_GPIO );
    PORT_SetInputBuffer ( port , 0U );
    PORT_SetBidirection ( port , 0U );
    PORT_SetFunction    ( port , ALT1 );
    PORT_SetDirection   ( port , PORT_OUTPUT );
    PORT_SetMode        ( port , PORT_MODE_PERIPHERAL );
}
