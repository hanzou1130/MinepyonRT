/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stdio.h>
#include "type.h"
#include "ADC.h"
#include "Kernel.h"
#include "LCD2004.h"
#include "PORT.h"
#include "ThreadADC.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define THREAD_ADC_CHANNEL          4U
#define THREAD_ADC_SUPPLY_PORT      0U
#define THREAD_ADC_SUPPLY_PIN       1U
#define THREAD_ADC_INTERVAL_TICKS   200U
#define THREAD_ADC_TIMEOUT_TICKS    20U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static ADC threadAdc;
static PORT threadAdcSupply;
static Kernel_Event threadAdcEvent;
static volatile uint16 threadAdcValue;
static LCD2004 *threadAdcDisplay;

/*-------------------------------------------------------------------------------------------------
    ThreadADC_Complete
-------------------------------------------------------------------------------------------------*/
static void ThreadADC_Complete( uint16 value, void *context )
{
    threadAdcValue = value;
    if ( Kernel_EventSignalFromISR( context ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadADC_Measure
-------------------------------------------------------------------------------------------------*/
static void ThreadADC_Measure( void )
{
    ADC_Constructor( &threadAdc, THREAD_ADC_CHANNEL );
    if ( Kernel_EventReset( &threadAdcEvent ) != KERNEL_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( ADC_Initialize( &threadAdc, ThreadADC_Complete, &threadAdcEvent ) != ADC_RESULT_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( ADC_Start( &threadAdc ) != ADC_RESULT_OK )
    {
        ADC_Destructor( &threadAdc );
        Kernel_Fail( );
        return;
    }
    if ( Kernel_EventWait( &threadAdcEvent, THREAD_ADC_TIMEOUT_TICKS ) != KERNEL_OK )
    {
        Kernel_Fail( );
        return;
    }
    ADC_Destructor( &threadAdc );
}

/*-------------------------------------------------------------------------------------------------
    ThreadADC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadADC_Configure( LCD2004 *lcd )
{
    threadAdcDisplay = lcd;
}

/*-------------------------------------------------------------------------------------------------
    ThreadADC
-------------------------------------------------------------------------------------------------*/
void ThreadADC( void )
{
    char message[ 20 ];

    Kernel_EventInit    ( &threadAdcEvent );
    PORT_Constructor    ( &threadAdcSupply , THREAD_ADC_SUPPLY_PORT , THREAD_ADC_SUPPLY_PIN , PORT_OUTPUT );
    PORT_Write          ( &threadAdcSupply , PORT_LEVEL_HIGH );
    PORT_SetMode        ( &threadAdcSupply , PORT_MODE_GPIO );
    PORT_SetDirection   ( &threadAdcSupply , PORT_OUTPUT );

    for ( ; ; )
    {
        LCD_Suspend( threadAdcDisplay, ThreadADC_Measure );
        sprintf( message, "ADC: %03d", threadAdcValue );
        LCD_WriteStringAt( threadAdcDisplay , 2U , 0U , message );
        Kernel_Wait( THREAD_ADC_INTERVAL_TICKS );
    }
}
