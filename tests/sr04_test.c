#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "PORT.h"
#include "SR04.h"
#include "TAUJ.h"

static uint64 captureTicks;
static uint32 callbackCount;
static uint8 scenario;
static uint8 triggerHigh;
static uint8 captureRunning;
static uint8 timeoutRunning;
static uint8 triggerInitialized;
static uint8 echoInitialized;
static uint8 timerInitialized;
static uint8 timeoutInitialized;
static uint8 captureConfigured;
static ICU_CCALLBACK captureCallback;
static void *captureContext;
static ICU_CCALLBACK timeoutCallback;
static void *timeoutContext;
static uint32 signalCount;

enum
{
    CAPTURE_ONLY,
    TIMEOUT_ONLY,
    CAPTURE_THEN_TIMEOUT,
    TIMEOUT_THEN_CAPTURE,
    DUPLICATE_CAPTURE,
    CAPTURE_DURING_TRIGGER
};

void Kernel_EventInit( Kernel_Event *event )
{
    event->signaled = 0U;
}

uint32 Kernel_EventSignalFromISR( Kernel_Event *event )
{
    event->signaled = 1U;
    signalCount++;
    return KERNEL_OK;
}

uint32 Kernel_EventWait( Kernel_Event *event, uint32 timeoutTicks )
{
    assert( timeoutTicks == KERNEL_EVENT_WAIT_FOREVER );
    assert( event->signaled != 0U && signalCount == 1U );
    event->signaled = 0U;
    signalCount = 0U;
    return KERNEL_OK;
}

void PORT_Constructor( PORT *port, uint8 channel, uint8 pin, uint8 dir )
{
    port->channel = channel;
    port->pin = pin;
    port->dir = dir;
}

uint32 PORT_Write( PORT *port, PORT_Level level )
{
    assert( port->channel == 8U && port->pin == 12U );
    if ( level == PORT_LEVEL_HIGH )
    {
        assert( captureRunning != 0U && timeoutRunning != 0U );
        triggerHigh = 1U;
    }
    else if ( triggerHigh != 0U )
    {
        triggerHigh = 0U;
        if ( ( scenario == TIMEOUT_ONLY )
             || ( scenario == TIMEOUT_THEN_CAPTURE ) )
        {
            timeoutCallback( timeoutContext );
        }
        if ( ( scenario == CAPTURE_ONLY )
             || ( scenario == CAPTURE_THEN_TIMEOUT )
             || ( scenario == TIMEOUT_THEN_CAPTURE )
             || ( scenario == DUPLICATE_CAPTURE ) )
        {
            captureCallback( captureContext );
            callbackCount++;
            if ( scenario == DUPLICATE_CAPTURE )
            {
                captureTicks = 580ULL;
                captureCallback( captureContext );
                callbackCount++;
            }
        }
        if ( ( scenario == CAPTURE_THEN_TIMEOUT )
             || ( scenario == CAPTURE_DURING_TRIGGER ) )
        {
            timeoutCallback( timeoutContext );
        }
    }
    else
    {
        triggerInitialized = 1U;
    }
    return PORT_RESULT_OK;
}

uint32 PORT_SetMode( PORT *port, PORT_Mode mode )
{
    assert( port != NULL );
    assert( mode == PORT_MODE_GPIO || ( port->pin == 11U && mode == PORT_MODE_PERIPHERAL ) );
    if ( mode == PORT_MODE_PERIPHERAL )
    {
        echoInitialized = 1U;
    }
    return PORT_RESULT_OK;
}

uint32 PORT_SetDirection( PORT *port, uint8 dir )
{
    assert( port->dir == dir );
    return PORT_RESULT_OK;
}

uint32 PORT_SetInputBuffer( PORT *port, uint8 enabled )
{
    assert( port->pin == 11U && enabled == 1U );
    return PORT_RESULT_OK;
}

uint32 PORT_SetBidirection( PORT *port, uint8 enabled )
{
    assert( port->pin == 11U && enabled == 0U );
    return PORT_RESULT_OK;
}

uint32 PORT_SetFunction( PORT *port, uint8 function )
{
    assert( port->pin == 11U && function == ALT1 );
    return PORT_RESULT_OK;
}

void TAUJ_Constructor( TAUJ *timer, uint8 unit, uint8 channel )
{
    assert( unit == 1U && ( channel == 2U || channel == 3U ) );
    timer->unit = unit;
    timer->channel = channel;
}

void TAUJ_InitializeTimeout( TAUJ *timer , uint64 period )
{
    assert( timer->unit == 1U && timer->channel == 3U && period == 40ULL );
    assert( captureRunning == 0U && timeoutRunning == 0U );
    timeoutInitialized = 1U;
}

void TAUJ_Initialize( TAUJ *timer, uint64 period )
{
    assert( timer->unit == 1U && period == 1ULL && captureRunning == 0U );
    timerInitialized = 1U;
}

void TAUJ_ConfigureHighCapture( TAUJ *timer )
{
    assert( timer->channel == 2U && timerInitialized != 0U );
    captureConfigured = 1U;
}

void TAUJ_SetCallback( TAUJ *timer , ICU_CCALLBACK callback , void *context )
{
    if ( timer->channel == 2U )
    {
        assert( captureConfigured != 0U );
        captureCallback = callback;
        captureContext = context;
    }
    else
    {
        assert( timer->channel == 3U && timeoutInitialized != 0U );
        timeoutCallback = callback;
        timeoutContext = context;
    }
}

void TAUJ_StartInput( TAUJ *timer )
{
    if ( timer->channel == 2U )
    {
        assert( captureConfigured != 0U && captureRunning == 0U );
        assert( captureCallback != NULL && captureContext != NULL );
        captureRunning = 1U;
        callbackCount = 0U;
    }
    else
    {
        assert( timer->channel == 3U && timeoutInitialized != 0U && timeoutRunning == 0U );
        assert( captureRunning != 0U && triggerHigh == 0U );
        assert( timeoutCallback != NULL && timeoutContext != NULL );
        timeoutRunning = 1U;
    }
}

void TAUJ_Stop( TAUJ *timer )
{
    if ( timer->channel == 2U )
    {
        assert( captureRunning != 0U );
        captureRunning = 0U;
    }
    else
    {
        assert( timer->channel == 3U && timeoutRunning != 0U );
        timeoutRunning = 0U;
    }
}

void Kernel_Spinlock( uint32 us )
{
    assert( us == 10U );
    assert( triggerHigh != 0U && captureRunning != 0U );
    if ( scenario == CAPTURE_DURING_TRIGGER )
    {
        captureCallback( captureContext );
        callbackCount++;
    }
}

uint32 TAUJ_GetReload( TAUJ *timer )
{
    assert( timer->channel == 2U && captureRunning != 0U );
    return ( uint32 )( captureTicks - 1ULL );
}

#include "../src/VDI/SR04/SR04.c"

int main( void )
{
    SR04 sensor;
    uint32 distance = 1234U;

    SR04_Constructor( &sensor );
    assert( triggerInitialized != 0U && echoInitialized != 0U && timerInitialized != 0U );
    assert( timeoutInitialized != 0U );
    assert( captureConfigured != 0U && captureCallback != NULL && captureContext == &sensor );
    assert( timeoutCallback != NULL && timeoutContext == &sensor );
    captureTicks = 29000ULL;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK );
    assert( distance == 100U && captureRunning == 0U && timeoutRunning == 0U );
    assert( callbackCount == 1U );
    captureTicks = 580ULL;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK && distance == 2U );
    captureTicks = 116000ULL;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK && distance == 400U );
    captureTicks = 579ULL;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OUT_OF_RANGE );
    captureTicks = 116001ULL;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OUT_OF_RANGE );
    captureTicks = 0x100000000ULL;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OUT_OF_RANGE );
    captureTicks = 29000ULL;
    scenario = DUPLICATE_CAPTURE;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK && distance == 100U );
    assert( callbackCount == 2U );
    scenario = TIMEOUT_ONLY;
    distance = 1234U;
    assert( SR04_Measure( &sensor, &distance ) == SR04_TIMEOUT );
    assert( distance == 1234U && captureRunning == 0U && timeoutRunning == 0U && callbackCount == 0U );
    captureTicks = 29000ULL;
    scenario = CAPTURE_THEN_TIMEOUT;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK && distance == 100U );
    scenario = TIMEOUT_THEN_CAPTURE;
    assert( SR04_Measure( &sensor, &distance ) == SR04_TIMEOUT );
    scenario = CAPTURE_DURING_TRIGGER;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK && distance == 100U );
    scenario = CAPTURE_ONLY;
    assert( SR04_Measure( &sensor, &distance ) == SR04_OK && distance == 100U );
    return 0;
}
