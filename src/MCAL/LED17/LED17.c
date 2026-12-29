/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "LED17.h"
#include    "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define LED17_PORT          8U
#define LED17_PIN           5U
#define LED17_FUNCTION      1U

/*-------------------------------------------------------------------------------------------------
    LED17_Initialize
-------------------------------------------------------------------------------------------------*/
LED17_Result LED17_Initialize( void )
{
    PORT port;

    PORT_Constructor( &port, LED17_PORT, LED17_PIN, PORT_OUTPUT );
    if ( PORT_SetOpenDrain( &port, 0U ) != PORT_RESULT_OK ||
         PORT_Write( &port, PORT_LEVEL_LOW ) != PORT_RESULT_OK ||
         PORT_SetMode( &port, PORT_MODE_GPIO ) != PORT_RESULT_OK ||
         PORT_SetInputBuffer( &port, 0U ) != PORT_RESULT_OK ||
         PORT_SetBidirection( &port, 0U ) != PORT_RESULT_OK ||
         PORT_SetFunction( &port, LED17_FUNCTION ) != PORT_RESULT_OK ||
         PORT_SetDirection( &port, PORT_OUTPUT ) != PORT_RESULT_OK ||
         PORT_SetMode( &port, PORT_MODE_PERIPHERAL ) != PORT_RESULT_OK )
    {
        return LED17_RESULT_ERROR;
    }
    return LED17_RESULT_OK;
}
