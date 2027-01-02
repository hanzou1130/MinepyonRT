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
#include "../src/Kernel/Debug/Debug.c"
#include "../src/Kernel/Debug/DebugSetup.c"
#include "../src/Kernel/Interrupt.c"

static unsigned int serialCalls;
static unsigned int lcdCalls;
static unsigned int labelCalls;
static unsigned int riicWrites;
static unsigned int receiveCalls;
static unsigned int receivedDisplays;
static unsigned int createdThreads;
static uint8 configurationComplete;
static Thread createdEntries[ 6 ];
static uint8 createdPriorities[ 6 ];
static LCD * threadEncDisplay;
static void ( *monitorTransmitter )( const char *text );
static uint8 initializedAddress;
static uint8 lcdSuspended;
static unsigned int threadLabelCalls[ 2 ];
static int sleepFailure;
static int failureSeen;
static uint8 expectedRow;
static uint32 serialResult;
static uint32 lcdResult;
static uint32 initializeResult;
static const char * expectedSerial;
static const char * expectedLcdText;
static const char * receivedText;
static uint32 receiveResult;
static uint8 receiveFailReturns;
static PORT_Level buttonLevel = PORT_LEVEL_HIGH;
static unsigned int buttonDisplays;
static unsigned int buttonSignals;
static unsigned int deepstopCalls;
static ICU_ExternalSense buttonSense;
static uint8 interruptPending;
static uint8 wakeArmed;
static unsigned int wakeDisarms;
static uint32 mockPsw;
static unsigned int riicStops;
static unsigned int riicResumes;
static unsigned int serialStops;
static unsigned int serialResumes;
static unsigned int timerStops;
static unsigned int timerResumes;
static uint8 buttonWaits;
static uint8 buttonWaitFailure;
static uint8 debounceSignals;
static uint8 debounceWaits;
static const char * expectedReceiveDisplay;
static ICU_CCALLBACK buttonCallback;
static void * buttonContext;
static jmp_buf failJump;
static Profiler monitorMonitor;

#include "thread_adc_stubs.h"

uint32 Kernel_ArchDisable( void )
{
    uint32 previous = mockPsw;
    mockPsw |= 0x20U;
    return previous;
}

void Kernel_ArchRestore( uint32 psw )
{
    mockPsw = psw;
}

void STBC_ArmDeepstop( void )
{
    assert( ( mockPsw & 0x20U ) != 0U );
    wakeArmed = 1U;
}

void STBC_DisarmDeepstop( void )
{
    assert( ( mockPsw & 0x20U ) != 0U && wakeArmed != 0U );
    wakeArmed = 0U;
    wakeDisarms++;
}

uint8 STBC_WasDeepstopWakeup( void )
{
    return 0U;
}

uint32 ICU_GetRF( uint16 channel, uint8 *pending )
{
    assert( channel == BUTTON_ICU_CHANNEL && wakeArmed != 0U && ( mockPsw & 0x20U ) != 0U );
    *pending = interruptPending;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Constructor
-------------------------------------------------------------------------------------------------*/
void RIIC_Constructor( RIIC * device, uint8 unit )
{
    assert( device == &lcdBus && unit == UNIT1 );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Initialize( RIIC * device, uint32 clockHz )
{
    assert( device == &lcdBus && clockHz == 555556UL );
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Stop
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Stop( RIIC * device )
{
    assert( device == &lcdBus );
    assert( peripheralsStopped == 0U );
    riicStops ++;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Wakeup
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Wakeup( RIIC * device )
{
    assert( device == &lcdBus );
    assert( peripheralsStopped != 0U );
    assert( serialResumes == riicResumes + 1U );
    riicResumes ++;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Write
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Write( RIIC * device, uint8 address7, const uint8 * data, uint16 size )
{
    assert( device == &lcdBus );
    ( void )address7;
    ( void )data;
    ( void )size;
    riicWrites ++;
    return RIIC_RESULT_NACK;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Constructor
-------------------------------------------------------------------------------------------------*/
void LCD_Constructor( LCD * device, RIIC * riic, uint8 address7 )
{
    assert( device == &debugLcd && riic == &lcdBus );
    initializedAddress = address7;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Initialize( LCD * device )
{
    assert( device == &debugLcd );
    if ( initializeResult != RIIC_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return initializeResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Transmit
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Transmit( LCD * device, uint8 row, const char * text )
{
    static const char * labels[ ] = { "MinepyonRT", "THREAD A: " };

    assert( device == &debugLcd );
    assert( lcdSuspended == 0U && row < 2U );
    assert( strcmp( text, labels[ row ] ) == 0 );
    if ( row != 0U )
    {
        assert( row == expectedRow );
        threadLabelCalls[ row - 1U ]++;
        return RIIC_RESULT_OK;
    }
    labelCalls++;
    if ( initializeResult != RIIC_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return initializeResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Cprintf
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Cprintf( LCD * device, uint8 row, uint8 column, const char * format, ... )
{
    char formatted[ LCD_COLUMNS + 1U ];
    va_list arguments;

    va_start( arguments, format );
    vsnprintf( formatted, sizeof( formatted ), format, arguments );
    va_end( arguments );

    assert( device == &debugLcd );
    assert( lcdSuspended == 0U && peripheralsStopped == 0U );
    if ( row == 0U && column == 0U &&
         ( strcmp( formatted, "DEEPSTOP" ) == 0 || strcmp( formatted, "WAKEUP  " ) == 0 ) )
    {
        assert( strcmp( formatted, buttonDisplays % 2U == 0U ? "DEEPSTOP" : "WAKEUP  " ) == 0 );
        buttonDisplays ++;
        return RIIC_RESULT_OK;
    }
    if ( row == 2U && column == 0U
         && ( expectedReceiveDisplay != NULL )
         && ( strcmp( formatted, expectedReceiveDisplay ) == 0 ) )
    {
        assert( strcmp( format, "%-12.12s" ) == 0 );
        receivedDisplays ++;
        if ( lcdResult != RIIC_RESULT_OK )
        {
            Kernel_Fail( );
        }
        return lcdResult;
    }
    assert( row == expectedRow && column == ( row == 1U ? 10U : 0U ) );
    if ( row == 1U )
    {
        assert( threadLabelCalls[ 0 ] != 0U );
    }
    assert( expectedLcdText != NULL && strcmp( formatted, expectedLcdText ) == 0 );
    lcdCalls ++;
    if ( lcdResult != RIIC_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return lcdResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Suspend
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Suspend( LCD *device, void ( *operation )( void ) )
{
    assert( device == &debugLcd && lcdSuspended == 0U );
    lcdSuspended = 1U;
    operation( );
    assert( device == &debugLcd && lcdSuspended != 0U && peripheralsStopped == 0U );
    lcdSuspended = 0U;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 200U );
    if ( sleepFailure != 0 )
    {
        return KERNEL_INVALID;
    }
    longjmp( failJump, 2 );
    return KERNEL_OK;
}
/*-------------------------------------------------------------------------------------------------
    RLIN3_Constructor
-------------------------------------------------------------------------------------------------*/
void RLIN3_Constructor( RLIN3 * device, uint8 unit )
{
    assert( device == &usb && unit == UNIT0 );
}
/*-------------------------------------------------------------------------------------------------
    VDI_Transmit
-------------------------------------------------------------------------------------------------*/
uint32 VDI_Transmit( VDI * device, const char * text )
{
    assert( peripheralsStopped == 0U );
    assert( device == &usb.vdi );
    assert( expectedSerial != NULL && strcmp( text, expectedSerial ) == 0 );
    serialCalls ++;
    if ( serialResult != VDI_OK )
    {
        Kernel_Fail( );
    }
    return serialResult;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Stop
-------------------------------------------------------------------------------------------------*/
void    RLIN3_Stop( RLIN3 * device )
{
    assert( device == & usb && peripheralsStopped == 0U );
    assert( riicStops == serialStops + 1U );
    serialStops ++;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Resume
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Resume( RLIN3 * device )
{
    assert( device == & usb && peripheralsStopped != 0U );
    assert( timerResumes == serialResumes + 1U );
    serialResumes ++;
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Stop
-------------------------------------------------------------------------------------------------*/
void    Profiler_Stop( Profiler *this )
{
    assert( serialStops == timerStops + 1U );
    timerStops ++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Deepstop
-------------------------------------------------------------------------------------------------*/
void Kernel_Deepstop( void )
{
    assert( peripheralsStopped != 0U );
    assert( ThreadINT_PeripheralsStopped( ) != 0U );
    assert( lcdSuspended != 0U );
    assert( buttonSense == ICU_EXT_SENSE_FALLING_EDGE );
    assert( wakeArmed != 0U && mockPsw == 0U );
    Debug_TransmitApplication( "suppressed" );
    wakeArmed = 0U;
    deepstopCalls++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wakeup
-------------------------------------------------------------------------------------------------*/
void Kernel_Wakeup( void )
{
    Profiler_Wakeup( &monitorMonitor );
    RLIN3_Resume( &usb );
    RIIC_Wakeup( &lcdBus );
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Wakeup
-------------------------------------------------------------------------------------------------*/
void Profiler_Wakeup( Profiler *this )
{
    assert( peripheralsStopped != 0U );
    timerResumes ++;
}

/*-------------------------------------------------------------------------------------------------
    VDI_Receive
-------------------------------------------------------------------------------------------------*/
uint32 VDI_Receive( VDI * device, char * text, uint32 size )
{
    assert( device == &usb.vdi && size == 80U );
    if ( receiveCalls ++ != 0U )
    {
        longjmp( failJump, 2 );
    }
    if ( receiveResult == VDI_OK )
    {
        assert( strlen( receivedText ) < size );
        memcpy( text, receivedText, strlen( receivedText ) + 1U );
    }
    else if ( receiveFailReturns == 0U )
    {
        Kernel_Fail( );
    }
    return receiveResult;
}

/*-------------------------------------------------------------------------------------------------
    UnexpectedReceive
-------------------------------------------------------------------------------------------------*/
/*-------------------------------------------------------------------------------------------------
    Kernel_Constructor
-------------------------------------------------------------------------------------------------*/
void Kernel_Constructor( Kernel_Event * event )
{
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
    assert( createdThreads == 0U );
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
    Profiler_Configure( &monitorMonitor , transmit , ThreadENC_Report );
    configurationComplete = 1U;
    assert( Kernel_CreateThread( Kernel_Debug, 1U, "Kernel_Debug" ) == KERNEL_OK );
    assert( Kernel_CreateThread( Profiler_Run, 1U, "Profiler_Run" ) == KERNEL_OK );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Configure( LCD *display )
{
    threadEncDisplay = display;
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Report
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Report( void ( *transmit )( const char *text ) )
{
    assert( 0 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    assert( event == &buttonEvent || event == &threadAdcEvent );
    event->signaled = 0U;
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
    assert( event == & buttonEvent );
    buttonSignals ++;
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
    assert( event == & buttonEvent );
    if ( timeout == BUTTON_DEBOUNCE_TICKS )
    {
        debounceWaits ++;
        if ( debounceSignals == 0U )
        {
            debounceSignals ++;
            return KERNEL_OK;
        }
        return KERNEL_TIMEOUT;
    }
    assert( timeout == KERNEL_EVENT_WAIT_FOREVER );
    if ( buttonWaitFailure != 0U )
    {
        return KERNEL_INVALID;
    }
    if ( buttonWaits < 4U )
    {
        buttonLevel = ( buttonWaits % 2U == 0U ) ? PORT_LEVEL_LOW : PORT_LEVEL_HIGH;
        buttonWaits ++;
        ButtonInterrupt( & buttonEvent );
        return KERNEL_OK;
    }
    longjmp( failJump, 2 );
    return KERNEL_TIMEOUT;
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
}

/*-------------------------------------------------------------------------------------------------
    INTP_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 INTP_Initialize( INTP * device )
{
    assert( device == & button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetSense
-------------------------------------------------------------------------------------------------*/
uint32 INTP_SetSense( INTP * device, ICU_ExternalSense sense )
{
    assert( device == &button );
    assert( sense == ICU_EXT_SENSE_BOTH_EDGE || sense == ICU_EXT_SENSE_FALLING_EDGE );
    if ( sense == ICU_EXT_SENSE_FALLING_EDGE )
    {
        assert( wakeArmed != 0U && ( mockPsw & 0x20U ) != 0U );
    }
    buttonSense = sense;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 INTP_SetCallback( INTP * device, ICU_CCALLBACK callback, void * context )
{
    assert( device == & button && callback == ButtonInterrupt && context == & buttonEvent );
    buttonCallback = callback;
    buttonContext = context;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Enable
-------------------------------------------------------------------------------------------------*/
uint32 INTP_Enable( INTP * device )
{
    assert( device == & button && buttonCallback != NULL );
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
    assert( port == INTP_AsPort( & button ) );
    * level = buttonLevel;
    return PORT_RESULT_OK;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_CreateThread
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_CreateThread( Thread entry, uint8 priority, const char *name )
{
    static Thread entries[ ] = { Kernel_Debug, Profiler_Run, ThreadA, ThreadADC, ThreadINT, ThreadENC };
    static const uint8 priorities[ ] = { 1U, 1U, 1U, 1U, 1U, 1U };

    assert( configurationComplete != 0U && createdThreads < 6U && entry == entries[ createdThreads ] &&
            priority == priorities[ createdThreads ] && name != NULL );
    createdEntries[ createdThreads ] = entry;
    createdPriorities[ createdThreads ] = priority;
    createdThreads ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Profiler_Configure
-------------------------------------------------------------------------------------------------*/
void Profiler_Configure( Profiler *this , void ( *transmit )( const char *text ) ,
                         void ( *report )( void ( *transmit )( const char *text ) ) )
{
    assert( report == ThreadENC_Report );
    monitorTransmitter = transmit;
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

/*-------------------------------------------------------------------------------------------------
    Kernel_Start
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Start( void )
{
    LCD_Transmit( &debugLcd, 0U, "MinepyonRT" );
    longjmp( failJump, 4 );
    return KERNEL_OK;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failureSeen = 1;
    longjmp( failJump, 1 );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    Kernel_Constructor( & buttonEvent );
    Debug_Constructor( &usbDebug, &usb.vdi );
    Kernel_DebugConfigure( &usbDebug );
    ThreadA_Configure( Debug_TransmitApplication, &debugLcd );
    ThreadADC_Configure( &debugLcd );
    ThreadINT_Configure( &debugLcd, ThreadINT_EnterDeepstop );
    expectedSerial = "RLIN3";
    Debug_Constructor( &usbDebug, NULL );
    Debug_TransmitApplication( expectedSerial );
    assert( serialCalls == 1U );
    serialCalls = 0U;
    Debug_Constructor( &usbDebug, &usb.vdi );
    counterA = 0x1234ABCCUL;
    adcSample = 0xABCU;
    expectedRow = 1U;
    expectedSerial = "THREAD A: 1234ABCD ";
    expectedLcdText = "1234ABCD ";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadA( );
        assert( 0 );
    }
    assert( counterA == 0x1234ABCDUL );
    assert( serialCalls == 1U && lcdCalls == 1U && failureSeen == 0 );
    assert( threadLabelCalls[ 0 ] == 1U && threadLabelCalls[ 1 ] == 0U );
    assert( buttonDisplays == 0U && buttonSignals == 0U );

    if ( setjmp( failJump ) == 0 )
    {
        ThreadINT( );
        assert( 0 );
    }
    assert( buttonDisplays == 0U && deepstopCalls == 2U );
    assert( debounceSignals == 1U && debounceWaits == 5U );
    assert( buttonSense == ICU_EXT_SENSE_BOTH_EDGE );
    assert( ThreadINT_PeripheralsStopped( ) == 0U && buttonSignals == 4U &&
            buttonLevel == PORT_LEVEL_HIGH && failureSeen == 0 );
    assert( lcdSuspended == 0U );

    buttonLevel = PORT_LEVEL_LOW;
    buttonEvent.signaled = 1U;
    UpdateButton( );
    assert( deepstopCalls == 2U && wakeDisarms == 1U && wakeArmed == 0U );
    buttonEvent.signaled = 0U;
    previousButtonLevel = PORT_LEVEL_HIGH;
    interruptPending = 1U;
    UpdateButton( );
    assert( deepstopCalls == 2U && wakeDisarms == 2U && wakeArmed == 0U );
    interruptPending = 0U;

    buttonWaitFailure = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        ThreadINT( );
        assert( 0 );
    }
    assert( buttonDisplays == 0U );
    assert( failureSeen == 1 );
    failureSeen = 0;
    buttonWaitFailure = 0U;

    expectedRow = 2U;
    expectedLcdText = "THREAD ADC: 0xABC";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadADC( );
        assert( 0 );
    }
    assert( threadAdcValue == 0xABCU && serialCalls == 1U && lcdCalls == 2U && failureSeen == 0 );
    assert( threadLabelCalls[ 0 ] == 1U && threadLabelCalls[ 1 ] == 0U );

    counterA = 0xFFFFFFFFUL;
    expectedRow = 1U;
    expectedSerial = "THREAD A: 00000000 ";
    expectedLcdText = "00000000 ";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadA( );
        assert( 0 );
    }
    assert( counterA == 0U && serialCalls == 2U && lcdCalls == 3U && failureSeen == 0 );

    serialResult = VDI_TIMEOUT;
    expectedRow = 2U;
    adcSample = 0U;
    expectedLcdText = "THREAD ADC: 0x000";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadADC( );
        assert( 0 );
    }
    assert( serialCalls == 2U && lcdCalls == 4U && failureSeen == 0 );

    serialResult = VDI_OK;
    lcdResult = RIIC_RESULT_NACK;
    failureSeen = 0;
    adcSample = 1U;
    expectedLcdText = "THREAD ADC: 0x001";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadADC( );
        assert( 0 );
    }
    assert( serialCalls == 2U && lcdCalls == 5U && failureSeen == 1 );

    lcdResult = RIIC_RESULT_OK;
    sleepFailure = 1;
    failureSeen = 0;
    adcSample = 2U;
    expectedLcdText = "THREAD ADC: 0x002";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadADC( );
        assert( 0 );
    }
    assert( serialCalls == 2U && lcdCalls == 6U && failureSeen == 1 );

    failureSeen = 0;
    lcdResult = RIIC_RESULT_OK;
    receiveCalls = 0U;
    receivedText = "received";
    expectedReceiveDisplay = "received    ";
    receiveResult = VDI_OK;
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Debug( );
        assert( 0 );
    }
    assert( failureSeen == 0 && receivedDisplays == 1U );

    receiveCalls = 0U;
    receivedText = "123456789012345";
    expectedReceiveDisplay = "123456789012";
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Debug( );
        assert( 0 );
    }
    assert( failureSeen == 0 && receivedDisplays == 2U );

    receiveCalls = 0U;
    receiveResult = VDI_RECEIVE_ERROR;
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Debug( );
        assert( 0 );
    }
    assert( failureSeen == 1 && receivedDisplays == 2U );

    failureSeen = 0;
    receiveCalls = 0U;
    receiveResult = VDI_INVALID;
    receiveFailReturns = 1U;
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Debug( );
        assert( 0 );
    }
    assert( failureSeen == 1 && receivedDisplays == 2U );

    failureSeen = 0;
    receiveCalls = 0U;
    receiveResult = VDI_OK;
    receiveFailReturns = 0U;
    lcdResult = RIIC_RESULT_NACK;
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Debug( );
        assert( 0 );
    }
    assert( failureSeen == 1 && receivedDisplays == 3U );

    failureSeen = 0;
    threadATransmit = NULL;
    threadADisplay = NULL;
    threadAdcDisplay = NULL;
    buttonDisplay = NULL;
    buttonDeepstop = NULL;
    createdThreads = 0U;
    Kernel_Constructor( &buttonEvent );
    if ( setjmp( failJump ) == 0 )
    {
        firmware_main( );
        assert( 0 );
    }
    assert( failureSeen == 0 && riicWrites == 0U && createdThreads == 6U );
    assert( threadATransmit == Debug_TransmitApplication && threadADisplay == &debugLcd );
    assert( threadAdcDisplay == &debugLcd );
    assert( threadEncDisplay == &debugLcd );
    assert( buttonDisplay == &debugLcd && buttonDeepstop == ThreadINT_EnterDeepstop );
    assert( createdEntries[ 0 ] == Kernel_Debug && createdPriorities[ 0 ] == 1U );
    assert( createdEntries[ 1 ] == Profiler_Run && createdPriorities[ 1 ] == 1U );
    assert( createdEntries[ 2 ] == ThreadA && createdPriorities[ 2 ] == 1U );
    assert( createdEntries[ 3 ] == ThreadADC && createdPriorities[ 3 ] == 1U );
    assert( createdEntries[ 4 ] == ThreadINT && createdPriorities[ 4 ] == 1U );
    assert( createdEntries[ 5 ] == ThreadENC && createdPriorities[ 5 ] == 1U );
    assert( monitorTransmitter == Debug_TransmitApplication );
    receiveCalls = 0U;
    lcdResult = RIIC_RESULT_OK;
    receivedText = "after setup";
    expectedReceiveDisplay = "after setup ";
    if ( setjmp( failJump ) == 0 )
    {
        createdEntries[ 0 ]( );
        assert( 0 );
    }
    assert( failureSeen == 0 && receivedDisplays == 4U );
    buttonCallback( buttonContext );
    assert( buttonSignals == 5U );

    assert( initializedAddress == 0x27U && labelCalls == 1U );

    initializeResult = RIIC_RESULT_NACK;
    failureSeen = 0;
    createdThreads = 0U;
    if ( setjmp( failJump ) == 0 )
    {
        Kernel_Constructor( &buttonEvent );
        assert( 0 );
    }
    assert( failureSeen == 1 );
    return 0;
}
