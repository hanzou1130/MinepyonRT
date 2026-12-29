/*-------------------------------------------------------------------------------------------------
    LAYER   :   APP
    FILE    :   Main.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   MCAL
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stdio.h>
#include    "type.h"
#include    "LCD2004.h"
#include    "MCAL.h"
#include    "ICU.h"
#include    "INTP.h"
#include    "PORT.h"
#include    "RIIC.h"
#include    "RLIN3.h"
#include    "STBC.h"
#include    "Kernel.h"
#include    "Mutex.h"
#include    "Debug.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define DEBUG_INTERVAL_TICKS    200U

#define BUTTON_PORT             8U
#define BUTTON_PIN              2U
#define BUTTON_INTP_CHANNEL     6U
#define BUTTON_ICU_CHANNEL      128U
#define BUTTON_DEBOUNCE_TICKS   20U
#define LCD_RECEIVE_COLUMNS     12U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static volatile uint32 counterA;
static volatile uint32 counterB;
static RLIN3    usb;
static RIIC     lcdBus;
static LCD2004  lcd;
static Debug    UsbDebug;
static INTP     button;
/* cstart.asm passes this event to Kernel_Constructor before main. */
Kernel_Event buttonEvent;
static Mutex lcdStartupMutex = Mutex_INITIALIZER;
static uint8 peripheralsStopped;
static PORT_Level previousButtonLevel = PORT_LEVEL_HIGH;

/*-------------------------------------------------------------------------------------------------
    ButtonInterrupt
-------------------------------------------------------------------------------------------------*/
static void ButtonInterrupt( void * context )
{
    if ( Kernel_EventSignalFromISR( ( Kernel_Event * )context ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    UpdateButton
-------------------------------------------------------------------------------------------------*/
static void UpdateButton( void )
{
    PORT_Level level;
    uint32 psw;
    uint8 pending;
    uint8 armed;

    if ( PORT_Read( INTP_AsPort( & button ), & level ) != PORT_RESULT_OK )
    {
        return;
    }
    if ( MutexLock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
        return;
    }
    if ( level == PORT_LEVEL_LOW && previousButtonLevel == PORT_LEVEL_HIGH )
    {
        LCD_WriteStringAt( &lcd , 3 , 0 , "DEEPSTOP" );
        psw = Kernel_ArchLock( );
        /* Latch wake events before changing the interrupt sense. */
        STBC_ArmDeepstop( );
        if ( ICU_GetRF( BUTTON_ICU_CHANNEL, &pending ) != ICU_RESULT_OK )
        {
            KernelFail( );
        }
        armed = ( uint8 )( pending == 0U && buttonEvent.signaled == 0U );
        if ( armed != 0U )
        {
            if ( INTP_Disable( &button ) != INTP_RESULT_OK ||
                 INTP_SetSense( &button, ICU_EXT_SENSE_FALLING_EDGE ) != INTP_RESULT_OK ||
                 INTP_Enable( &button ) != INTP_RESULT_OK )
            {
                KernelFail( );
            }
        }
        else
        {
            STBC_DisarmDeepstop( );
        }
        Kernel_ArchUnlock( psw );
        if ( armed != 0U )
        {
            peripheralsStopped = 1U;
            Kernel_Deepstop( &usb, &lcdBus );
            if ( INTP_Disable( &button ) != INTP_RESULT_OK ||
                 INTP_SetSense( &button, ICU_EXT_SENSE_BOTH_EDGE ) != INTP_RESULT_OK ||
                 INTP_Enable( &button ) != INTP_RESULT_OK )
            {
                KernelFail( );
            }
            peripheralsStopped = 0U;
        }
        LCD_WriteStringAt( &lcd , 3 , 0 , "WAKEUP  " );
    }
    previousButtonLevel = level;
    if ( MutexUnlock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    WriteLcd
-------------------------------------------------------------------------------------------------*/
static void WriteLcd( uint8 row, uint8 column, const char * text )
{
    if ( MutexLock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
        return;
    }
    if ( peripheralsStopped == 0U )
    {
        LCD_WriteStringAt( &lcd, row, column, text );
    }
    if ( MutexUnlock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    TransmitDebug
-------------------------------------------------------------------------------------------------*/
static void TransmitDebug( const char * text )
{
    if ( MutexLock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
        return;
    }
    if ( peripheralsStopped == 0U )
    {
        Debug_Transmit( & UsbDebug, text );
    }
    if ( MutexUnlock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    InitializeLcd
-------------------------------------------------------------------------------------------------*/
static void InitializeLcd( void )
{
    if ( MutexLock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
    }
    LCD_Initialize( & lcd );
    LCD_Transmit( & lcd, 0U, "MinepyonRT" );
    LCD_Transmit( & lcd, 1U, "THREAD A: " );
    LCD_Transmit( & lcd, 2U, "THREAD B: " );
    if ( STBC_WasDeepstopWakeup( ) != 0U )
    {
        LCD_WriteStringAt( & lcd , 3 , 0 , "WAKEUP  " );
    }
    if ( MutexUnlock( & lcdStartupMutex ) != KERNEL_OK )
    {
        KernelFail( );
    }
    if ( Kernel_ReleaseDeferred( ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadA
-------------------------------------------------------------------------------------------------*/
static void ThreadA( void )
{
    char message[ 20 ];

    for ( ; ; )
    {
        counterA++;
        sprintf( message, "THREAD A: %08lX ", ( unsigned long )counterA );
        TransmitDebug( message );
        WriteLcd( 1U, 10U, & message[ sizeof( "THREAD A: " ) - 1U ] );
        if ( Kernel_Wait( DEBUG_INTERVAL_TICKS ) != KERNEL_OK )
        {
            KernelFail( );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadB
-------------------------------------------------------------------------------------------------*/
static void ThreadB( void )
{
    char message[ ] = "THREAD B: 00000000\r\n";

    for ( ; ; )
    {
        counterB ++;
        sprintf( message, "THREAD B: %08lX\r\n", ( unsigned long )counterB );
        TransmitDebug( message );
        message[ sizeof( "THREAD B: 00000000" ) - 1U ] = '\0';
        WriteLcd( 2U, 10U, & message[ sizeof( "THREAD B: " ) - 1U ] );
        if ( Kernel_Wait( DEBUG_INTERVAL_TICKS ) != KERNEL_OK )
        {
            KernelFail( );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadC
-------------------------------------------------------------------------------------------------*/
static void ThreadC( void )
{
    char    message[ 80 ];
    char    display[ LCD_RECEIVE_COLUMNS + 1U ];
    uint32  i;

    for ( ; ; )
    {
        Debug_Receive   ( &UsbDebug , message , sizeof( message ) );
        for ( i = 0U; i < LCD_RECEIVE_COLUMNS && message[ i ] != '\0'; i ++ )
        {
            display[ i ] = message[ i ];
        }
        for ( ; i < LCD_RECEIVE_COLUMNS; i ++ )
        {
            display[ i ] = ' ';
        }
        display[ LCD_RECEIVE_COLUMNS ] = '\0';
        WriteLcd( 3U, 0U, display );
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT
-------------------------------------------------------------------------------------------------*/
static void ThreadINT( void )
{
    uint32 result;

    INTP_Constructor( &button , BUTTON_PORT , BUTTON_PIN , BUTTON_INTP_CHANNEL , BUTTON_ICU_CHANNEL );
    INTP_Initialize ( &button );
    INTP_SetSense   ( &button , ICU_EXT_SENSE_BOTH_EDGE );
    INTP_SetCallback( &button , ButtonInterrupt , &buttonEvent );
    if ( PORT_Read( INTP_AsPort( &button ), &previousButtonLevel ) != PORT_RESULT_OK )
    {
        KernelFail( );
    }
    INTP_Enable     ( &button );

    for ( ; ; )
    {
        if ( Kernel_EventWait( & buttonEvent, KERNEL_EVENT_WAIT_FOREVER ) != KERNEL_OK )
        {
            KernelFail( );
        }
        do
        {
            result = Kernel_EventWait( & buttonEvent, BUTTON_DEBOUNCE_TICKS );
            if ( result != KERNEL_OK && result != KERNEL_TIMEOUT )
            {
                KernelFail( );
            }
        } while ( result == KERNEL_OK );
        UpdateButton( );
    }
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
void    main( void )
{
    RLIN3_Constructor   ( &usb      , UNIT0 );
    Debug_Constructor   ( &UsbDebug , &usb.vdi );
    RIIC_Constructor    ( &lcdBus   , UNIT1 );
    LCD_Constructor     ( &lcd      , &lcdBus , LCD_ADDRESS );

    Kernel_Create       ( InitializeLcd, 0U );
    Kernel_CreateDeferred( ThreadA   , 1U );
    Kernel_CreateDeferred( ThreadB   , 1U );
    Kernel_CreateDeferred( ThreadC   , 1U );
    Kernel_CreateDeferred( ThreadINT , 1U );
    KernelStart         ( );

    for ( ; ; )
    {
    }
 }
