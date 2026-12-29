#include <assert.h>
#include <setjmp.h>
#include <string.h>

#include "type.h"
#include "Debug.h"
#include "Kernel.h"
#include "LCD2004.h"
#include "Mutex.h"
#include "RIIC.h"
#include "RLIN3.h"
#include "VDI.h"

#define main firmware_main
#include "../src/APP/main.c"
#undef main

static unsigned int serialCalls;
static unsigned int lcdCalls;
static unsigned int labelCalls;
static unsigned int riicWrites;
static unsigned int receiveCalls;
static unsigned int receivedDisplays;
static unsigned int createdThreads;
static Kernel_Thread createdEntries[ 5 ];
static uint8 createdPriorities[ 5 ];
static uint8 initializedAddress;
static uint8 lcdLocked;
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
static ICU_Callback buttonCallback;
static void * buttonContext;
static jmp_buf failJump;

uint32 Kernel_ArchLock( void )
{
    uint32 previous = mockPsw;
    mockPsw |= 0x20U;
    return previous;
}

void Kernel_ArchUnlock( uint32 psw )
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

ICU_Result ICU_GetRF( uint16 channel, uint8 *pending )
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
    assert( lcdLocked != 0U && peripheralsStopped == 0U );
    riicStops ++;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Resume
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Resume( RIIC * device )
{
    assert( device == &lcdBus );
    assert( lcdLocked != 0U && peripheralsStopped != 0U );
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
void LCD_Constructor( LCD2004 * device, RIIC * riic, uint8 address7 )
{
    assert( device == &lcd && riic == &lcdBus );
    initializedAddress = address7;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Initialize( LCD2004 * device )
{
    assert( device == &lcd && lcdLocked != 0U );
    if ( initializeResult != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
    return initializeResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Transmit
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Transmit( LCD2004 * device, uint8 row, const char * text )
{
    static const char * labels[ ] = { "MinepyonRT", "THREAD A: ", "THREAD B: " };

    assert( device == &lcd );
    assert( lcdLocked != 0U && labelCalls < 3U && row == labelCalls );
    assert( strcmp( text, labels[ labelCalls ] ) == 0 );
    labelCalls ++;
    if ( initializeResult != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
    return initializeResult;
}

/*-------------------------------------------------------------------------------------------------
    LCD_WriteStringAt
-------------------------------------------------------------------------------------------------*/
uint32 LCD_WriteStringAt( LCD2004 * device, uint8 row, uint8 column, const char * text )
{
    assert( device == &lcd );
    assert( lcdLocked != 0U && peripheralsStopped == 0U );
    if ( row == 3U && column == 0U &&
         ( strcmp( text, "DEEPSTOP" ) == 0 || strcmp( text, "WAKEUP  " ) == 0 ) )
    {
        assert( strcmp( text, buttonDisplays % 2U == 0U ? "DEEPSTOP" : "WAKEUP  " ) == 0 );
        buttonDisplays ++;
        return RIIC_RESULT_OK;
    }
    if ( row == 3U && column == 0U )
    {
        assert( expectedReceiveDisplay != NULL && strcmp( text, expectedReceiveDisplay ) == 0 );
        receivedDisplays ++;
        if ( lcdResult != RIIC_RESULT_OK )
        {
            KernelFail( );
        }
        return lcdResult;
    }
    assert( row == expectedRow && column == 10U );
    assert( expectedLcdText != NULL && strcmp( text, expectedLcdText ) == 0 );
    lcdCalls ++;
    if ( lcdResult != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
    return lcdResult;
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
    Debug_Constructor
-------------------------------------------------------------------------------------------------*/
void Debug_Constructor( Debug * object, VDI * device )
{
    assert( object == &UsbDebug && device == &usb.vdi );
}
/*-------------------------------------------------------------------------------------------------
    Debug_Transmit
-------------------------------------------------------------------------------------------------*/
uint32 Debug_Transmit( Debug * object, const char * text )
{
    assert( lcdLocked != 0U && peripheralsStopped == 0U );
    assert( object == &UsbDebug );
    assert( expectedSerial != NULL && strcmp( text, expectedSerial ) == 0 );
    serialCalls ++;
    if ( serialResult != VDI_OK )
    {
        KernelFail( );
    }
    return serialResult;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Stop
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Stop( RLIN3 * device )
{
    assert( device == & usb && lcdLocked != 0U && peripheralsStopped == 0U );
    assert( riicStops == serialStops + 1U );
    serialStops ++;
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Resume
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Resume( RLIN3 * device )
{
    assert( device == & usb && lcdLocked != 0U && peripheralsStopped != 0U );
    assert( timerResumes == serialResumes + 1U );
    serialResumes ++;
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_StopLedTimer
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_StopLedTimer( void )
{
    assert( lcdLocked != 0U && serialStops == timerStops + 1U );
    timerStops ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Deepstop
-------------------------------------------------------------------------------------------------*/
void Kernel_Deepstop( struct RLIN3 * serial, struct RIIC * riic )
{
    assert( serial == & usb && riic == &lcdBus );
    assert( lcdLocked != 0U && peripheralsStopped != 0U );
    assert( buttonSense == ICU_EXT_SENSE_FALLING_EDGE );
    assert( wakeArmed != 0U && mockPsw == 0U );
    wakeArmed = 0U;
    deepstopCalls++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wakeup
-------------------------------------------------------------------------------------------------*/
void Kernel_Wakeup( struct RLIN3 * serial, struct RIIC * riic )
{
    assert( serial == & usb && riic == &lcdBus );
    assert( Kernel_ResumeLedTimer( ) == KERNEL_OK );
    assert( RLIN3_Resume( serial ) == VDI_OK );
    assert( RIIC_Resume( riic ) == RIIC_RESULT_OK );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ResumeLedTimer
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ResumeLedTimer( void )
{
    assert( lcdLocked != 0U && peripheralsStopped != 0U );
    timerResumes ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Debug_Receive
-------------------------------------------------------------------------------------------------*/
uint32 Debug_Receive( Debug * object, char * text, uint32 size )
{
    assert( object == &UsbDebug && size == 80U );
    if ( receiveCalls ++ != 0U )
    {
        longjmp( failJump, 2 );
    }
    if ( receiveResult == VDI_OK )
    {
        assert( strlen( receivedText ) < size );
        memcpy( text, receivedText, strlen( receivedText ) + 1U );
    }
    else
    {
        KernelFail( );
    }
    return receiveResult;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex * mutex )
{
    assert( mutex == &lcdStartupMutex && lcdLocked == 0U );
    lcdLocked = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex * mutex )
{
    assert( mutex == &lcdStartupMutex && lcdLocked != 0U );
    lcdLocked = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Constructor
-------------------------------------------------------------------------------------------------*/
void Kernel_Constructor( Kernel_Event * event )
{
    Kernel_EventInit( event );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    assert( event == & buttonEvent );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    assert( event == & buttonEvent );
    buttonSignals ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeout )
{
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
INTP_Result INTP_Initialize( INTP * device )
{
    assert( device == & button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetSense
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetSense( INTP * device, ICU_ExternalSense sense )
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
INTP_Result INTP_SetCallback( INTP * device, ICU_Callback callback, void * context )
{
    assert( device == & button && callback == ButtonInterrupt && context == & buttonEvent );
    buttonCallback = callback;
    buttonContext = context;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Enable
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Enable( INTP * device )
{
    assert( device == & button && buttonCallback != NULL );
    return INTP_RESULT_OK;
}

INTP_Result INTP_Disable( INTP * device )
{
    assert( device == &button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Read
-------------------------------------------------------------------------------------------------*/
PORT_Result PORT_Read( PORT * port, PORT_Level * level )
{
    assert( port == INTP_AsPort( & button ) );
    * level = buttonLevel;
    return PORT_RESULT_OK;
}
/*-------------------------------------------------------------------------------------------------
    Kernel_Create
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Create( Kernel_Thread entry, uint8 priority )
{
    assert( createdThreads == 0U && entry == InitializeLcd && priority == 0U );
    createdEntries[ createdThreads ] = entry;
    createdPriorities[ createdThreads ] = priority;
    createdThreads ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_CreateDeferred
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_CreateDeferred( Kernel_Thread entry, uint8 priority )
{
    static Kernel_Thread entries[ ] = { InitializeLcd, ThreadA, ThreadB, ThreadC, ThreadINT };
    static const uint8 priorities[ ] = { 0U, 1U, 1U, 1U, 1U };

    assert( createdThreads > 0U && createdThreads < 5U && entry == entries[ createdThreads ] &&
            priority == priorities[ createdThreads ] );
    createdEntries[ createdThreads ] = entry;
    createdPriorities[ createdThreads ] = priority;
    createdThreads ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ReleaseDeferred
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ReleaseDeferred( void )
{
    assert( labelCalls == 3U && lcdLocked == 0U );
    return KERNEL_OK;
}
/*-------------------------------------------------------------------------------------------------
    KernelStart
-------------------------------------------------------------------------------------------------*/
uint32 KernelStart( void )
{
    longjmp( failJump, 4 );
    return KERNEL_OK;
}
/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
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
    counterA = 0x1234ABCCUL;
    counterB = 0xFFFFFFFEUL;
    expectedRow = 1U;
    expectedSerial = "THREAD A: 1234ABCD ";
    expectedLcdText = "1234ABCD ";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadA( );
        assert( 0 );
    }
    assert( counterA == 0x1234ABCDUL && counterB == 0xFFFFFFFEUL );
    assert( serialCalls == 1U && lcdCalls == 1U && failureSeen == 0 );
    assert( buttonDisplays == 0U && buttonSignals == 0U );

    peripheralsStopped = 1U;
    WriteLcd( 1U, 10U, "ignored" );
    WriteLcd( 2U, 10U, "ignored" );
    WriteLcd( 3U, 0U, "ignored" );
    assert( lcdCalls == 1U && receivedDisplays == 0U );
    peripheralsStopped = 0U;

    if ( setjmp( failJump ) == 0 )
    {
        ThreadINT( );
        assert( 0 );
    }
    assert( buttonDisplays == 4U && deepstopCalls == 2U );
    assert( debounceSignals == 1U && debounceWaits == 5U );
    assert( buttonSense == ICU_EXT_SENSE_BOTH_EDGE );
    assert( peripheralsStopped == 0U && buttonSignals == 4U && buttonLevel == PORT_LEVEL_HIGH && failureSeen == 0 );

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
    assert( buttonDisplays == 8U );
    assert( failureSeen == 1 );
    failureSeen = 0;
    buttonWaitFailure = 0U;

    expectedRow = 2U;
    expectedSerial = "THREAD B: FFFFFFFF\r\n";
    expectedLcdText = "FFFFFFFF";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadB( );
        assert( 0 );
    }
    assert( counterB == 0xFFFFFFFFUL && serialCalls == 2U && lcdCalls == 2U && failureSeen == 0 );

    counterA = 0xFFFFFFFFUL;
    expectedRow = 1U;
    expectedSerial = "THREAD A: 00000000 ";
    expectedLcdText = "00000000 ";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadA( );
        assert( 0 );
    }
    assert( counterA == 0U && serialCalls == 3U && lcdCalls == 3U && failureSeen == 0 );

    serialResult = VDI_TIMEOUT;
    expectedRow = 2U;
    expectedSerial = "THREAD B: 00000000\r\n";
    expectedLcdText = "00000000";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadB( );
        assert( 0 );
    }
    assert( serialCalls == 4U && lcdCalls == 3U && failureSeen == 1 );

    lcdLocked = 0U;
    serialResult = VDI_OK;
    lcdResult = RIIC_RESULT_NACK;
    failureSeen = 0;
    expectedSerial = "THREAD B: 00000001\r\n";
    expectedLcdText = "00000001";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadB( );
        assert( 0 );
    }
    assert( serialCalls == 5U && lcdCalls == 4U && failureSeen == 1 );

    lcdLocked = 0U;
    lcdResult = RIIC_RESULT_OK;
    sleepFailure = 1;
    failureSeen = 0;
    expectedSerial = "THREAD B: 00000002\r\n";
    expectedLcdText = "00000002";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadB( );
        assert( 0 );
    }
    assert( serialCalls == 6U && lcdCalls == 5U && failureSeen == 1 );

    failureSeen = 0;
    lcdResult = RIIC_RESULT_OK;
    receiveCalls = 0U;
    receivedText = "received";
    expectedReceiveDisplay = "received    ";
    receiveResult = VDI_OK;
    if ( setjmp( failJump ) == 0 )
    {
        ThreadC( );
        assert( 0 );
    }
    assert( failureSeen == 0 && receivedDisplays == 1U );

    receiveCalls = 0U;
    receivedText = "123456789012345";
    expectedReceiveDisplay = "123456789012";
    if ( setjmp( failJump ) == 0 )
    {
        ThreadC( );
        assert( 0 );
    }
    assert( failureSeen == 0 && receivedDisplays == 2U );

    receiveCalls = 0U;
    receiveResult = VDI_RECEIVE_ERROR;
    if ( setjmp( failJump ) == 0 )
    {
        ThreadC( );
        assert( 0 );
    }
    assert( failureSeen == 1 && receivedDisplays == 2U );

    failureSeen = 0;
    receiveCalls = 0U;
    receiveResult = VDI_INVALID;
    if ( setjmp( failJump ) == 0 )
    {
        ThreadC( );
        assert( 0 );
    }
    assert( failureSeen == 1 && receivedDisplays == 2U );

    failureSeen = 0;
    receiveCalls = 0U;
    receiveResult = VDI_OK;
    lcdResult = RIIC_RESULT_NACK;
    if ( setjmp( failJump ) == 0 )
    {
        ThreadC( );
        assert( 0 );
    }
    assert( failureSeen == 1 && receivedDisplays == 3U );

    lcdLocked = 0U;
    failureSeen = 0;
    if ( setjmp( failJump ) == 0 )
    {
        firmware_main( );
        assert( 0 );
    }
    assert( failureSeen == 0 && riicWrites == 0U && createdThreads == 5U );
    assert( createdEntries[ 0 ] == InitializeLcd && createdPriorities[ 0 ] == 0U );
    assert( createdEntries[ 1 ] == ThreadA && createdPriorities[ 1 ] == 1U );
    assert( createdEntries[ 2 ] == ThreadB && createdPriorities[ 2 ] == 1U );
    assert( createdEntries[ 3 ] == ThreadC && createdPriorities[ 3 ] == 1U );
    assert( createdEntries[ 4 ] == ThreadINT && createdPriorities[ 4 ] == 1U );
    buttonCallback( buttonContext );
    assert( buttonSignals == 5U );

    createdEntries[ 0 ]( );
    assert( initializedAddress == 0x27U && labelCalls == 3U && lcdLocked == 0U );

    initializeResult = RIIC_RESULT_NACK;
    failureSeen = 0;
    if ( setjmp( failJump ) == 0 )
    {
        createdEntries[ 0 ]( );
        assert( 0 );
    }
    assert( failureSeen == 1 && lcdLocked != 0U );
    return 0;
}
