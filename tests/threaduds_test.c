#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "type.h"
#include "Kernel.h"
#include "LCD.h"
#include "SR04.h"
#include "ThreadUDS.h"

static jmp_buf exitPoint;
static LCD *expectedDisplay;
static uint32 ticks;
static uint32 sleepTicks;
static uint32 measureResult;
static uint32 displayResult;
static char output[ 32 ];
static uint32 displayCalls;
static uint32 waitsLeft;
static SR04 *configuredSensor;

void SR04_Constructor( SR04 *sensor )
{
    assert( sensor != NULL );
    configuredSensor = sensor;
}

uint32 SR04_Measure( SR04 *sensor, uint32 *distance )
{
    assert( sensor == configuredSensor && sensor != NULL );
    *distance = 123U;
    ticks += 20U;
    return measureResult;
}

uint32 Debug_CPrintf( VDI *device, uint8 row, uint8 column, const char *format, ... )
{
    va_list arguments;

    assert( device == &expectedDisplay->vdi && row == 1U && column == 0U );
    va_start( arguments, format );
    vsnprintf( output, sizeof( output ), format, arguments );
    va_end( arguments );
    displayCalls++;
    return displayResult;
}

uint32 Kernel_GetTicks( void )
{
    return ticks;
}

uint32 Kernel_Wait( uint32 duration )
{
    sleepTicks = duration;
    if ( waitsLeft != 0U )
    {
        waitsLeft--;
        return KERNEL_OK;
    }
    longjmp( exitPoint, 1 );
    return KERNEL_OK;
}

void Kernel_Fail( void )
{
    longjmp( exitPoint, 2 );
}

#include "../src/APP/ThreadUDS/ThreadUDS.c"

int main( void )
{
    LCD lcd;
    int result;

    expectedDisplay = &lcd;
    ThreadUDS_Configure( &lcd );
    ticks = 0U;
    measureResult = SR04_OK;
    waitsLeft = 1U;
    result = setjmp( exitPoint );
    if ( result == 0 )
    {
        ThreadUDS( );
    }
    assert( result == 1 && sleepTicks == 80U && displayCalls == 1U );
    assert( strcmp( output, "UDS: 123 cm         " ) == 0 );

    ticks = 0U;
    measureResult = SR04_TIMEOUT;
    result = setjmp( exitPoint );
    if ( result == 0 )
    {
        ThreadUDS( );
    }
    assert( result == 1 && sleepTicks == 80U );
    assert( strcmp( output, "UDS: --- cm         " ) == 0 );

    measureResult = SR04_ERROR;
    result = setjmp( exitPoint );
    if ( result == 0 )
    {
        ThreadUDS( );
    }
    assert( result == 2 );
    return 0;
}
