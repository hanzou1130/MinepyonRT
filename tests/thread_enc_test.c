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
    "ENC: 0 ",
    "ENC: 0 ",
    "ENC: -1 ",
    "ENC: -2 ",
    "ENC: -2 ",
    "ENC: -1 ",
    "ENC: 1 ",
    "ENC: 1 ",
    "ENC: 0 ",
    "ENC: -1 "
};
static const uint16 resumedEncoderCounts[ ] = { 4U, 0xFFFCU };
static const char *resumedExpectedMessages[ ] = { "ENC: -1 ", "ENC: 1 " };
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

void ENC_Constructor( ENC *encoder )
{
    observedEncoder = encoder;
}

void ENC_Destructor( ENC *encoder )
{
    assert( encoder == observedEncoder );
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
    assert( encoder == observedEncoder && initialCount == expectedInitialCount );
    initializeCalls++;
    return ENC_RESULT_OK;
}

uint32 ENC_Start( ENC *encoder )
{
    assert( encoder == observedEncoder );
    startCalls++;
    return ENC_RESULT_OK;
}

uint32 ENC_GetCount( ENC *encoder, uint16 *count )
{
    assert( encoder == observedEncoder );
    countCalls++;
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
    assert( lcd == &display && row == 3U && column == 0U );
    assert( countCalls <= activeSampleCount );
    assert( strcmp( formatted, activeExpectedMessages[ countCalls - 1U ] ) == 0 );
    return RIIC_RESULT_OK;
}

uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 10U );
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

    RunThreadENC( );

    assert( observedEncoder != NULL );
    assert( initializeCalls == 1U && startCalls == 1U );
    assert( countCalls == activeSampleCount );
    assert( waitCalls == countCalls );
    assert( destructorCalls == 1U && failCalls == 1U );
    assert( ThreadENC_Retention.magic == THREAD_ENC_RETENTION_MAGIC );
    assert( ThreadENC_Retention.counter == 4U );
    assert( ThreadENC_Retention.displayCount == -1 );
    assert( ThreadENC_Retention.countRemainder == 0 );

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
    assert( ThreadENC_Retention.counter == 0xFFFCU );
    assert( ThreadENC_Retention.displayCount == 1 );
    return 0;
}
