#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "type.h"
#include "ENC.h"
#include "Kernel.h"
#include "LCD.h"
#include "ThreadENC.h"

#include "../src/APP/ThreadENC/ThreadENC.c"

volatile ThreadENC_RetentionState ThreadENC_Retention;

static jmp_buf threadJump;
static ENC *observedEncoder;
static LCD display;
static const uint16 firstEncoderCounts[ ] = { 1U, 2U, 4U, 8U, 7U, 4U, 0xFFFCU, 0xFFFFU, 0U, 4U };
static const char *firstExpectedMessages[ ] = {
    "ENC: +0 ",
    "ENC: +0 ",
    "ENC: -1 ",
    "ENC: -2 ",
    "ENC: -2 ",
    "ENC: -1 ",
    "ENC: +1 ",
    "ENC: +1 ",
    "ENC: +0 ",
    "ENC: -1 "
};
static const uint16 resumedEncoderCounts[ ] = { 4U, 0xFFFCU };
static const char *resumedExpectedMessages[ ] = { "ENC: -1 ", "ENC: +1 " };
static const uint16 *activeEncoderCounts;
static const char **activeExpectedMessages;
static uint32 activeSampleCount;
static uint16 expectedInitialCount;
static uint8 deepstopWakeup;
static uint32 initializeCalls;
static uint32 startCalls;
static uint32 countCalls;
static uint32 destructorCalls;
static uint32 waitCalls;
static uint32 failCalls;
static uint32 initializeResult;
static uint32 startResult;
static uint32 lcdResult;
static uint32 lcdCalls;
static uint32 blueOnCalls;
static uint8 encoderRunning;
static uint8 ledOn;
static uint8 ledModeSet;
static uint8 ledDirectionSet;
static uint8 failCountRead;
static PORT *observedLed;
static char reportedCount[ 24 ];

/*-------------------------------------------------------------------------------------------------
    CaptureReport
-------------------------------------------------------------------------------------------------*/
static void CaptureReport( const char *text )
{
    assert( strlen( text ) < sizeof( reportedCount ) );
    strcpy( reportedCount , text );
}

void PORT_Constructor( PORT *port , uint8 channel , uint8 pin , uint8 direction )
{
    assert( channel == 11U && pin == 5U && direction == PORT_OUTPUT );
    observedLed = port;
    ledModeSet = 0U;
    ledDirectionSet = 0U;
}

uint32 PORT_Write( PORT *port , PORT_Level level )
{
    assert( port == observedLed );
    if ( level == PORT_LEVEL_HIGH )
    {
        assert( encoderRunning != 0U && ledModeSet != 0U && ledDirectionSet != 0U );
        blueOnCalls++;
        ledOn = 1U;
    }
    else
    {
        ledOn = 0U;
    }
    return PORT_RESULT_OK;
}

uint32 PORT_SetMode( PORT *port , PORT_Mode mode )
{
    assert( port == observedLed && mode == PORT_MODE_GPIO && ledOn == 0U );
    ledModeSet = 1U;
    return PORT_RESULT_OK;
}

uint32 PORT_SetDirection( PORT *port , uint8 direction )
{
    assert( port == observedLed && direction == PORT_OUTPUT && ledModeSet != 0U && ledOn == 0U );
    ledDirectionSet = 1U;
    return PORT_RESULT_OK;
}

void ENC_Constructor( ENC *encoder )
{
    observedEncoder = encoder;
}

void ENC_Destructor( ENC *encoder )
{
    assert( encoder == observedEncoder && ledOn == 0U );
    encoderRunning = 0U;
    destructorCalls++;
}

uint32 Kernel_DI( void )
{
    return 0U;
}

void Kernel_EI( void )
{
}

uint32 ENC_Initialize( ENC *encoder, uint16 initialCount )
{
    assert( encoder == observedEncoder && initialCount == expectedInitialCount && ledOn == 0U );
    initializeCalls++;
    return initializeResult;
}

uint32 ENC_Start( ENC *encoder )
{
    assert( encoder == observedEncoder && ledOn == 0U );
    startCalls++;
    if ( startResult == ENC_RESULT_OK )
    {
        encoderRunning = 1U;
    }
    return startResult;
}

uint32 ENC_GetCount( ENC *encoder, uint16 *count )
{
    assert( encoder == observedEncoder && encoderRunning != 0U && ledOn != 0U );
    countCalls++;
    if ( failCountRead != 0U )
    {
        return ENC_RESULT_INVALID;
    }
    if ( countCalls <= activeSampleCount )
    {
        *count = activeEncoderCounts[ countCalls - 1U ];
        return ENC_RESULT_OK;
    }
    return ENC_RESULT_INVALID;
}

uint32 LCD_Cprintf( LCD *lcd, uint8 row, uint8 column, const char *format, ... )
{
    char formatted[ LCD_COLUMNS + 1U ];
    va_list arguments;

    va_start( arguments, format );
    vsnprintf( formatted, sizeof( formatted ), format, arguments );
    va_end( arguments );
    assert( lcd == &display && row == 3U && column == 0U && ledOn != 0U );
    assert( countCalls <= activeSampleCount );
    assert( strcmp( formatted, activeExpectedMessages[ countCalls - 1U ] ) == 0 );
    lcdCalls++;
    return lcdResult;
}

uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 10U && ledOn != 0U );
    waitCalls++;
    return waitCalls < activeSampleCount
        ? KERNEL_OK
        : KERNEL_TIMEOUT;
}

uint8 STBC_WasDeepstopWakeup( void )
{
    return deepstopWakeup;
}

void Kernel_Fail( void )
{
    assert( ledOn == 0U );
    failCalls++;
    longjmp( threadJump, 1 );
}

/*-------------------------------------------------------------------------------------------------
    RunThreadENC
-------------------------------------------------------------------------------------------------*/
static void RunThreadENC( void )
{
    if ( setjmp( threadJump ) == 0 )
    {
        ThreadENC( );
        assert( 0 );
    }
}

int main( void )
{
    activeEncoderCounts = firstEncoderCounts;
    activeExpectedMessages = firstExpectedMessages;
    activeSampleCount = ( uint32 )( sizeof( firstEncoderCounts ) / sizeof( firstEncoderCounts[ 0 ] ) );
    expectedInitialCount = 0U;
    ThreadENC_Retention.magic = THREAD_ENC_RETENTION_MAGIC;
    ThreadENC_Retention.counter = 123U;
    ThreadENC_Retention.displayCount = 99;
    ThreadENC_Retention.countRemainder = 0;
    ThreadENC_Retention.checksum = ThreadENC_RetentionChecksum( 123U, 99, 0 );
    ThreadENC_Configure( &display );
    ThreadENC_Report( CaptureReport );
    assert( reportedCount[ 0 ] == '\0' );

    RunThreadENC( );

    assert( observedEncoder != NULL );
    assert( initializeCalls == 1U && startCalls == 1U );
    assert( countCalls == activeSampleCount );
    assert( waitCalls == countCalls );
    assert( lcdCalls == 7U );
    assert( destructorCalls == 1U && failCalls == 1U );
    assert( blueOnCalls == 1U && ledOn == 0U );
    assert( ThreadENC_Retention.magic == THREAD_ENC_RETENTION_MAGIC );
    assert( ThreadENC_Retention.counter == 4U );
    assert( ThreadENC_Retention.displayCount == -1 );
    assert( ThreadENC_Retention.countRemainder == 0 );
    ThreadENC_Report( CaptureReport );
    assert( strcmp( reportedCount , "ENC: -1\r\n" ) == 0 );

    activeEncoderCounts = resumedEncoderCounts;
    activeExpectedMessages = resumedExpectedMessages;
    activeSampleCount = ( uint32 )( sizeof( resumedEncoderCounts ) / sizeof( resumedEncoderCounts[ 0 ] ) );
    expectedInitialCount = 4U;
    deepstopWakeup = 1U;
    countCalls = 0U;
    waitCalls = 0U;
    RunThreadENC( );

    assert( initializeCalls == 2U && startCalls == 2U );
    assert( countCalls == activeSampleCount && waitCalls == countCalls );
    assert( destructorCalls == 2U && failCalls == 2U );
    assert( blueOnCalls == 2U && ledOn == 0U );
    assert( ThreadENC_Retention.counter == 0xFFFCU );
    assert( ThreadENC_Retention.displayCount == 1 );
    ThreadENC_Report( CaptureReport );
    assert( strcmp( reportedCount , "ENC: +1\r\n" ) == 0 );

    expectedInitialCount = 0xFFFCU;
    initializeResult = ENC_RESULT_BUSY;
    RunThreadENC( );
    assert( initializeCalls == 3U && startCalls == 2U && destructorCalls == 2U );
    assert( blueOnCalls == 2U && ledOn == 0U );

    initializeResult = ENC_RESULT_OK;
    startResult = ENC_RESULT_BUSY;
    RunThreadENC( );
    assert( initializeCalls == 4U && startCalls == 3U && destructorCalls == 3U );
    assert( blueOnCalls == 2U && ledOn == 0U );

    startResult = ENC_RESULT_OK;
    failCountRead = 1U;
    RunThreadENC( );
    assert( initializeCalls == 5U && startCalls == 4U && destructorCalls == 4U );
    assert( blueOnCalls == 3U && ledOn == 0U && failCalls == 5U );

    failCountRead = 0U;
    countCalls = 0U;
    waitCalls = 0U;
    lcdResult = RIIC_RESULT_TIMEOUT;
    RunThreadENC( );
    assert( initializeCalls == 6U && startCalls == 5U && destructorCalls == 5U );
    assert( blueOnCalls == 4U && ledOn == 0U && failCalls == 6U && waitCalls == 0U );

    ThreadENC_SaveRetention( 0U , 0 , 0 );
    ThreadENC_Report( CaptureReport );
    assert( strcmp( reportedCount , "ENC: +0\r\n" ) == 0 );
    ThreadENC_SaveRetention( 0U , 2147483647L , 0 );
    ThreadENC_Report( CaptureReport );
    assert( strcmp( reportedCount , "ENC: +2147483647\r\n" ) == 0 );
    ThreadENC_SaveRetention( 0U , -2147483647L - 1L , 0 );
    ThreadENC_Report( CaptureReport );
    assert( strcmp( reportedCount , "ENC: -2147483648\r\n" ) == 0 );
    return 0;
}
