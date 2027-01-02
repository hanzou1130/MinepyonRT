#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "type.h"
#include "Debug.h"
#include "Kernel.h"
#include "LCD.h"
#include "MCAL.h"
#include "Profiler.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "VDI.h"

#define main firmware_main
#include "../src/APP/main.c"
#undef main
#include "../src/APP/ThreadA.c"
#include "../src/APP/ThreadADC/ThreadADC.c"
#include "../src/APP/ThreadINT/ThreadINT.c"
#include "../src/Kernel/Debug/DebugSetup.c"
#include "../src/Kernel/Interrupt.c"

static jmp_buf startupJump;
static Thread created[ 6 ];
static uint8 priorities[ 6 ];
static uint8 createdCount;
static uint8 initialized;
static uint8 labelCount;
static uint8 eventInitialized;
static uint8 intpStage;
static uint8 interruptSignals;
static uint8 startEntered;
static ICU_CCALLBACK buttonCallback;
static void * buttonContext;
static Profiler kernelProfiler;
static LCD debugLcd;
static Debug usbDebug;
static RLIN3 usb;
static RIIC lcdBus;

#include "thread_adc_stubs.h"

uint32 Kernel_ArchDisable( void )
{
    return 0U;
}

void Kernel_ArchRestore( uint32 psw )
{
    ( void )psw;
}

void STBC_ArmDeepstop( void )
{
}

void STBC_DisarmDeepstop( void )
{
}

uint8 STBC_WasDeepstopWakeup( void )
{
    return 0U;
}

uint32 ICU_GetRF( uint16 channel, uint8 *pending )
{
    assert( channel == BUTTON_ICU_CHANNEL );
    *pending = 0U;
    return ICU_RESULT_OK;
}

void RIIC_Constructor( RIIC * device, uint8 unit )
{
    assert( device == & lcdBus && unit == UNIT1 );
}

uint32 RIIC_Initialize( RIIC * device, uint32 clockHz )
{
    assert( device == & lcdBus && clockHz == I2C_CLOCK_HZ );
    return RIIC_RESULT_OK;
}

void RLIN3_Constructor( RLIN3 * device, uint8 unit )
{
    assert( device == & usb && unit == UNIT0 );
}

void Debug_Constructor( Debug * object, VDI * device )
{
    assert( object == &usbDebug && device == & usb.vdi );
}

Debug *Debug_GetInstance( void )
{
    return &usbDebug;
}

LCD *Debug_GetDisplay( void )
{
    return &debugLcd;
}

RLIN3 *Debug_GetSerial( void )
{
    return &usb;
}

RIIC *Debug_GetLcdBus( void )
{
    return &lcdBus;
}

uint32 VDI_Transmit( VDI * device, const char * text )
{
    assert( device == &usb.vdi && text != NULL );
    return VDI_OK;
}

uint32 Debug_Receive( Debug * object, char * text, uint32 size )
{
    ( void )object;
    ( void )text;
    ( void )size;
    return VDI_OK;
}

void LCD_Constructor( LCD * device, RIIC * riic, uint8 address )
{
    assert( device == &debugLcd && riic == & lcdBus && address == LCD_ADDRESS );
}

uint32 LCD_Initialize( LCD * device )
{
    assert( device == &debugLcd );
    initialized = 1U;
    return RIIC_RESULT_OK;
}

uint32 LCD_Transmit( LCD * device, uint8 row, const char * text )
{
    static const char * labels[ ] = { "MinepyonRT", "THREAD A: " };
    assert( device == &debugLcd && initialized != 0U && row == labelCount );
    assert( labelCount < 2U && strcmp( text, labels[ labelCount ] ) == 0 );
    labelCount ++;
    return RIIC_RESULT_OK;
}

uint32 LCD_Cprintf( LCD * device, uint8 row, uint8 column, const char * format, ... )
{
    char formatted[ LCD_COLUMNS + 1U ];
    va_list arguments;

    va_start( arguments, format );
    vsnprintf( formatted, sizeof( formatted ), format, arguments );
    va_end( arguments );

    assert( device == &debugLcd && initialized != 0U );
    if ( row == 1U )
    {
        assert( startEntered != 0U && column == 10U && labelCount == row + 1U );
        assert( strcmp( formatted, "00000001 " ) == 0 );
        return RIIC_RESULT_OK;
    }
    if ( row == 2U )
    {
        assert( startEntered != 0U && column == 0U && labelCount == 2U );
        assert( strcmp( formatted, "THREAD ADC: 0x000" ) == 0 );
        return RIIC_RESULT_OK;
    }
    assert( 0 );
    return RIIC_RESULT_INVALID;
}

void Kernel_Constructor( Kernel_Event * event )
{
    assert( initialized == 0U );
    Kernel_EventInit( event );
    Debug_ConfigureApplication( );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Configure
-------------------------------------------------------------------------------------------------*/
void Kernel_Configure( RLIN3 *serial, Debug *debug, RIIC *bus, LCD *display,
                       void ( *transmit )( const char *text ), Thread deepstop )
{
    assert( serial == &usb && debug == &usbDebug && bus == &lcdBus && display == &debugLcd );
    assert( transmit == Debug_TransmitApplication && deepstop == ThreadINT_EnterDeepstop );
    RLIN3_Constructor( serial, UNIT0 );
    Debug_Constructor( debug, &serial->vdi );
    Kernel_DebugConfigure( debug );
    RIIC_Constructor( bus, UNIT1 );
    LCD_Constructor( display, bus, LCD_ADDRESS );
    LCD_Initialize( display );
    ThreadA_Configure( transmit, display );
    ThreadADC_Configure( display );
    ThreadENC_Configure( display );
    ThreadINT_Configure( display, deepstop );
    Profiler_Configure( &kernelProfiler , transmit , ThreadENC_Report );
    assert( Kernel_CreateThread( Kernel_Debug, 1U, "Kernel_Debug" ) == KERNEL_OK );
    assert( Kernel_CreateThread( Profiler_Run, 1U, "Profiler_Run" ) == KERNEL_OK );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    if ( event == &threadAdcEvent )
    {
        event->signaled = 0U;
        return;
    }
    assert( event == & buttonEvent );
    eventInitialized = 1U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event *event )
{
    assert( event == &threadAdcEvent );
    event->signaled = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    if ( event == &threadAdcEvent )
    {
        event->signaled = 1U;
        return KERNEL_OK;
    }
    assert( event == & buttonEvent && eventInitialized != 0U );
    interruptSignals ++;
    event->signaled = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeout )
{
    if ( event == &threadAdcEvent )
    {
        assert( timeout == THREAD_ADC_TIMEOUT_TICKS && event->signaled != 0U );
        event->signaled = 0U;
        return KERNEL_OK;
    }
    assert( event == & buttonEvent && timeout == KERNEL_EVENT_WAIT_FOREVER );
    assert( intpStage == 5U && initialized != 0U && event->signaled != 0U );
    longjmp( startupJump, 2 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Constructor
-------------------------------------------------------------------------------------------------*/
void INTP_Constructor( INTP * device, uint8 port, uint8 pin, uint8 channel, uint16 icu )
{
    assert( device == & button && port == 8U && pin == 2U && channel == 6U && icu == 128U );
    assert( eventInitialized != 0U && intpStage == 0U );
    intpStage = 1U;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 INTP_Initialize( INTP * device )
{
    assert( device == & button && intpStage == 1U );
    intpStage = 2U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetSense
-------------------------------------------------------------------------------------------------*/
uint32 INTP_SetSense( INTP * device, ICU_ExternalSense sense )
{
    assert( device == & button && sense == ICU_EXT_SENSE_BOTH_EDGE && intpStage == 2U );
    intpStage = 3U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 INTP_SetCallback( INTP * device, ICU_CCALLBACK callback, void * context )
{
    assert( device == & button && callback == ButtonInterrupt && intpStage == 3U );
    assert( context == & buttonEvent );
    buttonCallback = callback;
    buttonContext = context;
    intpStage = 4U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Enable
-------------------------------------------------------------------------------------------------*/
uint32 INTP_Enable( INTP * device )
{
    assert( device == & button && intpStage == 4U && buttonCallback != NULL );
    intpStage = 5U;
    buttonCallback( buttonContext );
    return INTP_RESULT_OK;
}

uint32 INTP_Disable( INTP * device )
{
    assert( device == &button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Read
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Read( PORT * port, PORT_Level * level )
{
    assert( port == INTP_AsPort( & button ) && ( intpStage == 4U || intpStage == 5U ) );
    * level = PORT_LEVEL_HIGH;
    return PORT_RESULT_OK;
}

uint32 Kernel_CreateThread( Thread entry, uint8 priority, const char *name )
{
    assert( createdCount < 6U );
    assert( priority == 1U && name != NULL );
    created[ createdCount ] = entry;
    priorities[ createdCount ] = priority;
    createdCount ++;
    return KERNEL_OK;
}

uint32 Kernel_Start( void )
{
    assert( initialized != 0U && labelCount == 0U && intpStage == 0U && startEntered == 0U );
    LCD_Transmit( &debugLcd, 0U, "MinepyonRT" );
    startEntered = 1U;
    longjmp( startupJump, 1 );
}

uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 200U );
    longjmp( startupJump, 3 );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Suspend
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Suspend( LCD *device, void ( *operation )( void ) )
{
    assert( device == &debugLcd );
    operation( );
    return RIIC_RESULT_OK;
}

void Kernel_Deepstop( void )
{
}

void Kernel_Wakeup( void )
{
}

uint32 Profiler_Resume( Profiler *this )
{
    return KERNEL_OK;
}

uint32 RLIN3_Resume( RLIN3 * device )
{
    assert( device == & usb );
    return VDI_OK;
}

uint32 RIIC_Wakeup( RIIC * device )
{
    assert( device == & lcdBus );
    return RIIC_RESULT_OK;
}

void Kernel_Fail( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_DebugConfigure
-------------------------------------------------------------------------------------------------*/
void Kernel_DebugConfigure( Debug * debug )
{
    assert( debug == &usbDebug );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Debug
-------------------------------------------------------------------------------------------------*/
void Kernel_Debug( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Configure( LCD *display )
{
    assert( display == &debugLcd );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Report
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Report( void ( *transmit )( const char *text ) )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Configure
-------------------------------------------------------------------------------------------------*/
void Profiler_Configure( Profiler *this , void ( *transmit )( const char *text ) ,
                         void ( *report )( void ( *transmit )( const char *text ) ) )
{
    assert( transmit == Debug_TransmitApplication );
    assert( report == ThreadENC_Report );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Run
-------------------------------------------------------------------------------------------------*/
void Profiler_Run( void )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC
-------------------------------------------------------------------------------------------------*/
void ThreadENC( void )
{
    assert( 0 );
}

int main( void )
{
    Kernel_Constructor( & buttonEvent );
    if ( setjmp( startupJump ) == 0 )
    {
        firmware_main( );
    }
    assert( createdCount == 6U );
    assert( created[ 0 ] == Kernel_Debug && priorities[ 0 ] == 1U );
    assert( created[ 1 ] == Profiler_Run && priorities[ 1 ] == 1U );
    assert( created[ 2 ] == ThreadA && priorities[ 2 ] == 1U );
    assert( created[ 3 ] == ThreadADC && priorities[ 3 ] == 1U );
    assert( created[ 4 ] == ThreadINT && priorities[ 4 ] == 1U );
    assert( created[ 5 ] == ThreadENC && priorities[ 5 ] == 1U );
    assert( initialized != 0U && labelCount == 1U && startEntered != 0U );
    if ( setjmp( startupJump ) == 0 )
    {
        created[ 2 ]( );
        assert( 0 );
    }
    assert( labelCount == 2U );
    if ( setjmp( startupJump ) == 0 )
    {
        created[ 3 ]( );
        assert( 0 );
    }
    assert( labelCount == 2U );
    if ( setjmp( startupJump ) == 0 )
    {
        created[ 4 ]( );
        assert( 0 );
    }
    assert( intpStage == 5U && interruptSignals == 1U );
    return 0;
}
