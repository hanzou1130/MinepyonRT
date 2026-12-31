/*-------------------------------------------------------------------------------------------------
    LAYER   :   APP
    FILE    :   ThreadINT.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Button interrupt thread
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "ThreadINT.h"
#include "ICU.h"
#include "INTP.h"
#include "Kernel.h"
#include "LCD2004.h"
#include "PORT.h"
#include "RIIC.h"
#include "STBC.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define BUTTON_PORT             8U
#define BUTTON_PIN              2U
#define BUTTON_INTP_CHANNEL     6U
#define BUTTON_ICU_CHANNEL      128U
#define BUTTON_DEBOUNCE_TICKS   20U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
Kernel_Event buttonEvent;
static INTP button;
static PORT_Level previousButtonLevel = PORT_LEVEL_HIGH;
static LCD2004 *buttonDisplay;
static void ( *buttonDeepstop )( void );
static uint8 peripheralsStopped;

/*-------------------------------------------------------------------------------------------------
    ThreadINT_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadINT_Configure( LCD2004 *lcd, void ( *deepstop )( void ) )
{
    buttonDisplay = lcd;
    buttonDeepstop = deepstop;
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT_PeripheralsStopped
-------------------------------------------------------------------------------------------------*/
uint8 ThreadINT_PeripheralsStopped( void )
{
    return peripheralsStopped;
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT_EnterDeepstop
-------------------------------------------------------------------------------------------------*/
void ThreadINT_EnterDeepstop( void )
{
    peripheralsStopped = 1U;
    Kernel_Deepstop( );
    peripheralsStopped = 0U;
}

/*-------------------------------------------------------------------------------------------------
    ButtonInterrupt
-------------------------------------------------------------------------------------------------*/
static void ButtonInterrupt( void *context )
{
    if ( Kernel_EventSignalFromISR( ( Kernel_Event * )context ) != KERNEL_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    EnterButtonDeepstop
-------------------------------------------------------------------------------------------------*/
static void EnterButtonDeepstop( void )
{
    uint8 pending;
    uint8 armed;

    Kernel_DI( );
    /* Latch wake events before changing the interrupt sense. */
    STBC_ArmDeepstop( );
    if ( ICU_GetRF( BUTTON_ICU_CHANNEL, &pending ) != ICU_RESULT_OK )
    {
        Kernel_Fail( );
    }
    armed = ( uint8 )( ( pending == 0U )
                       && ( buttonEvent.signaled == 0U ) );
    if ( armed != 0U )
    {
        if ( ( INTP_Disable( &button ) != INTP_RESULT_OK )
             || ( INTP_SetSense( &button, ICU_EXT_SENSE_FALLING_EDGE ) != INTP_RESULT_OK )
             || ( INTP_Enable( &button ) != INTP_RESULT_OK ) )
        {
            Kernel_Fail( );
        }
    }
    else
    {
        STBC_DisarmDeepstop( );
    }
    Kernel_EI( );
    if ( armed != 0U )
    {
        buttonDeepstop( );
        if ( ( INTP_Disable( &button ) != INTP_RESULT_OK )
             || ( INTP_SetSense( &button, ICU_EXT_SENSE_BOTH_EDGE ) != INTP_RESULT_OK )
             || ( INTP_Enable( &button ) != INTP_RESULT_OK ) )
        {
            Kernel_Fail( );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    UpdateButton
-------------------------------------------------------------------------------------------------*/
static void UpdateButton( void )
{
    PORT_Level level;

    if ( PORT_Read( INTP_AsPort( &button ), &level ) != PORT_RESULT_OK )
    {
        return;
    }
    if ( ( level == PORT_LEVEL_LOW )
         && ( previousButtonLevel == PORT_LEVEL_HIGH ) )
    {
        if ( LCD_Suspend( buttonDisplay, EnterButtonDeepstop ) != RIIC_RESULT_OK )
        {
            Kernel_Fail( );
        }
    }
    previousButtonLevel = level;
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT
-------------------------------------------------------------------------------------------------*/
void ThreadINT( void )
{
    uint32 result;

    INTP_Constructor( &button, BUTTON_PORT, BUTTON_PIN, BUTTON_INTP_CHANNEL, BUTTON_ICU_CHANNEL );
    INTP_Initialize( &button );
    INTP_SetSense( &button, ICU_EXT_SENSE_BOTH_EDGE );
    INTP_SetCallback( &button, ButtonInterrupt, &buttonEvent );
    if ( PORT_Read( INTP_AsPort( &button ), &previousButtonLevel ) != PORT_RESULT_OK )
    {
        Kernel_Fail( );
    }
    INTP_Enable( &button );

    for ( ; ; )
    {
        if ( Kernel_EventWait( &buttonEvent, KERNEL_EVENT_WAIT_FOREVER ) != KERNEL_OK )
        {
            Kernel_Fail( );
        }
        do
        {
            result = Kernel_EventWait( &buttonEvent, BUTTON_DEBOUNCE_TICKS );
            if ( ( result != KERNEL_OK )
                 && ( result != KERNEL_TIMEOUT ) )
            {
                Kernel_Fail( );
            }
        } while ( result == KERNEL_OK );
        UpdateButton( );
    }
}
