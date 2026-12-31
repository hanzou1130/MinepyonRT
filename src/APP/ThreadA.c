/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stdio.h>
#include "type.h"
#include "Kernel.h"
#include "LCD2004.h"
#include "ThreadA.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define THREAD_A_INTERVAL_TICKS 200U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static volatile uint32 counterA;
static void ( *threadATransmit )( const char *text );
static LCD2004 *threadADisplay;

/*-------------------------------------------------------------------------------------------------
    ThreadA_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadA_Configure( void ( *transmit )( const char *text ), LCD2004 *lcd )
{
    threadATransmit = transmit;
    threadADisplay = lcd;
}

/*-------------------------------------------------------------------------------------------------
    ThreadA
-------------------------------------------------------------------------------------------------*/
void ThreadA( void )
{
    char message[ 20 ];

    LCD_Transmit( threadADisplay , 1U , "CNT: " );
    for ( ; ; )
    {
        counterA++;
        sprintf( message, "CNT: %08lX ", ( unsigned long )counterA );
        //  threadATransmit( message );
        LCD_WriteStringAt( threadADisplay, 1U, 6U, &message[ sizeof( "THREAD A: " ) - 1U ] );
        if ( Kernel_Wait( THREAD_A_INTERVAL_TICKS ) != KERNEL_OK )
        {
            Kernel_Fail( );
        }
    }
}
