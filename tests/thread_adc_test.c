#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "ADC.h"
#include "Kernel.h"
#include "LCD.h"
#include "PORT.h"
#include "RIIC.h"
#include "ThreadADC.h"

#include "../src/APP/ThreadADC/ThreadADC.c"

static LCD display;
static jmp_buf exitThread;
static ADC_Callback completion;
static void *completionContext;
static uint16 sample;
static uint8 adcInitialized;
static uint8 adcStarted;
static uint8 displayLocked;
static uint8 delayedCompletion;
static uint8 failStage;
static uint8 supplyStage;
static uint32 destructorCalls;
static uint32 displays;
static uint8 repeatSample;
static uint32 waits;
static const char *expectedDisplay;

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void ) {
    longjmp( exitThread, 2 );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event *event ) {
    event->signaled = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event *event ) {
    event->signaled = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event *event ) {
    event->signaled = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event *event, uint32 timeout ) {
    assert( displayLocked == 0U && timeout == THREAD_ADC_TIMEOUT_TICKS );
    if ( failStage == 3U ) {
        return KERNEL_TIMEOUT;
    }
    if ( delayedCompletion != 0U ) {
        completion( sample, completionContext );
    }
    assert( event->signaled != 0U );
    event->signaled = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks ) {
    assert( ticks == THREAD_ADC_INTERVAL_TICKS );
    waits++;
    if ( ( repeatSample != 0U )
         && ( waits == 1U ) ) {
        sample = 0xFFFU;
        expectedDisplay = "THREAD ADC: 0xFFF";
        return KERNEL_OK;
    }
    longjmp( exitThread, 1 );
}

/*-------------------------------------------------------------------------------------------------
    PORT_Constructor
-------------------------------------------------------------------------------------------------*/
void PORT_Constructor( PORT *port, uint8 channel, uint8 pin, uint8 direction ) {
    assert( port == &threadAdcSupply && channel == 0U && pin == 1U && direction == PORT_OUTPUT );
    supplyStage = 1U;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Write
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Write( PORT *port, PORT_Level level ) {
    assert( port == &threadAdcSupply && level == PORT_LEVEL_HIGH && supplyStage == 1U );
    supplyStage = 2U;
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetMode
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetMode( PORT *port, PORT_Mode mode ) {
    assert( port == &threadAdcSupply && mode == PORT_MODE_GPIO && supplyStage == 2U );
    supplyStage = 3U;
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDirection
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetDirection( PORT *port, uint8 direction ) {
    assert( port == &threadAdcSupply && direction == PORT_OUTPUT && supplyStage == 3U );
    supplyStage = 4U;
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Constructor
-------------------------------------------------------------------------------------------------*/
void ADC_Constructor( ADC *adc, uint8 channel ) {
    assert( adc == &threadAdc && channel == 4U && displayLocked == 0U );
    assert( supplyStage == 4U && adcInitialized == 0U );
}

/*-------------------------------------------------------------------------------------------------
    ADC_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Initialize( ADC *adc, ADC_Callback callback, void *context ) {
    assert( adc == &threadAdc && displayLocked == 0U && context == &threadAdcEvent );
    if ( failStage == 1U ) {
        return ADC_RESULT_CLOCK_ERROR;
    }
    completion = callback;
    completionContext = context;
    adcInitialized = 1U;
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Start
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Start( ADC *adc ) {
    assert( adc == &threadAdc && adcInitialized != 0U && displayLocked == 0U );
    if ( failStage == 2U ) {
        return ADC_RESULT_INTERRUPT_ERROR;
    }
    adcStarted = 1U;
    if ( ( delayedCompletion == 0U )
         && ( failStage != 3U ) ) {
        completion( sample, completionContext );
    }
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Destructor
-------------------------------------------------------------------------------------------------*/
void ADC_Destructor( ADC *adc )
{
    assert( adc == &threadAdc && adcInitialized != 0U && displayLocked == 0U );
    destructorCalls++;
    if ( failStage == 4U )
    {
        Kernel_Fail( );
        return;
    }
    adcInitialized = 0U;
    adcStarted = 0U;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Suspend
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Suspend( LCD *lcd, void ( *operation )( void ) ) {
    assert( lcd == &display && displayLocked == 0U );
    displayLocked = 1U;
    operation( );
    assert( adcInitialized == 0U && adcStarted == 0U );
    displayLocked = 0U;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Debug_CPrintf
-------------------------------------------------------------------------------------------------*/
uint32 Debug_CPrintf( VDI *device, uint8 row, uint8 column, const char *format, ... ) {
    char formatted[ LCD_COLUMNS + 1U ];
    va_list arguments;

    va_start( arguments, format );
    vsnprintf( formatted, sizeof( formatted ), format, arguments );
    va_end( arguments );
    assert( device == &display.vdi && row == 2U && column == 0U && displayLocked == 0U );
    assert( strcmp( formatted, expectedDisplay ) == 0 );
    displays++;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ResetTest
-------------------------------------------------------------------------------------------------*/
static void ResetTest( void ) {
    completion = NULL;
    completionContext = NULL;
    adcInitialized = 0U;
    adcStarted = 0U;
    displayLocked = 0U;
    delayedCompletion = 0U;
    failStage = 0U;
    supplyStage = 0U;
    destructorCalls = 0U;
    displays = 0U;
    repeatSample = 0U;
    waits = 0U;
    ThreadADC_Configure( &display );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void ) {
    int result;

    ResetTest( );
    sample = 0U;
    expectedDisplay = "THREAD ADC: 0x000";
    result = setjmp( exitThread );
    if ( result == 0 ) {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 1 && displays == 1U && destructorCalls == 1U );

    ResetTest( );
    sample = 0U;
    repeatSample = 1U;
    expectedDisplay = "THREAD ADC: 0x000";
    result = setjmp( exitThread );
    if ( result == 0 ) {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 1 && displays == 2U && destructorCalls == 2U );

    ResetTest( );
    sample = 0xABCU;
    delayedCompletion = 1U;
    expectedDisplay = "THREAD ADC: 0xABC";
    result = setjmp( exitThread );
    if ( result == 0 ) {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 1 && displays == 1U && destructorCalls == 1U );

    ResetTest( );
    failStage = 1U;
    result = setjmp( exitThread );
    if ( result == 0 ) {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 2 && displays == 0U && destructorCalls == 0U );

    ResetTest( );
    failStage = 2U;
    result = setjmp( exitThread );
    if ( result == 0 ) {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 2 && displays == 0U && destructorCalls == 1U );

    ResetTest( );
    failStage = 3U;
    result = setjmp( exitThread );
    if ( result == 0 ) {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 2 && displays == 0U && destructorCalls == 0U );
    ResetTest( );
    failStage = 4U;
    result = setjmp( exitThread );
    if ( result == 0 )
    {
        ThreadADC( );
        assert( 0 );
    }
    assert( result == 2 && displays == 0U && destructorCalls == 1U && adcInitialized != 0U );
    return 0;
}
