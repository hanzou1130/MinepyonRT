#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "type.h"
#include "BME.h"
#include "CSIH.h"
#include "Kernel.h"
#include "LCD.h"
#include "Mutex.h"
#include "ThreadBME.h"
#include "ThreadINT.h"

static jmp_buf exitPoint;
static uint32 ticks;
static uint32 busInitializations;
static uint32 sensorInitializations;
static uint32 busDestructions;
static uint32 deepstops;
static uint32 sleepTicks;
static uint8 locked;
static uint8 busActive;
static uint8 failSensorInitialization;
static LCD *expectedDisplay;

/*-------------------------------------------------------------------------------------------------
    Mutex_Constructor
-------------------------------------------------------------------------------------------------*/
void Mutex_Constructor( Mutex *mutex )
{
    assert( mutex != NULL );
    locked = 0U;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    assert( mutex != NULL && locked == 0U );
    locked = 1U;
    return MUTEX_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( mutex != NULL && locked != 0U );
    locked = 0U;
    return MUTEX_OK;
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Constructor
-------------------------------------------------------------------------------------------------*/
void CSIH_Constructor( CSIH *bus , uint8 unit , const CSIH_Pins *pins , uint8 chipSelect )
{
    assert( bus != NULL && unit == 2U && chipSelect == 2U );
    assert( pins->sck.channel == 11U && pins->sck.pin == 3U && pins->sck.functionNo == ALT1 );
    assert( pins->so.channel == 11U && pins->so.pin == 2U && pins->so.functionNo == ALT1 );
    assert( pins->si.channel == 11U && pins->si.pin == 4U && pins->si.functionNo == ALT1 );
    assert( pins->cs.channel == 9U && pins->cs.pin == 2U && pins->cs.functionNo == ALT2 );
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 CSIH_Initialize( CSIH *bus , const CSIH_Config *config )
{
    assert( bus != NULL && locked != 0U && busActive == 0U );
    assert( config->clockHz == 1000000UL && config->mode == CSIH_MODE0 );
    assert( config->dataBits == 16U && config->bitOrder == CSIH_MSB_FIRST );
    busActive = 1U;
    busInitializations++;
    return CSIH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    CSIH_Destructor
-------------------------------------------------------------------------------------------------*/
void CSIH_Destructor( CSIH *bus )
{
    assert( bus != NULL && locked != 0U && busActive != 0U );
    busActive = 0U;
    busDestructions++;
}

/*-------------------------------------------------------------------------------------------------
    BME_Constructor
-------------------------------------------------------------------------------------------------*/
void BME_Constructor( BME *sensor , CSIH *bus )
{
    assert( sensor != NULL && bus != NULL );
}

/*-------------------------------------------------------------------------------------------------
    BME_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 BME_Initialize( BME *sensor )
{
    assert( sensor != NULL && locked != 0U && busActive != 0U );
    sensorInitializations++;
    return failSensorInitialization != 0U ? BME_DEVICE_ERROR : BME_OK;
}

/*-------------------------------------------------------------------------------------------------
    BME_Measure
-------------------------------------------------------------------------------------------------*/
uint32 BME_Measure( BME *sensor , BME_Sample *sample )
{
    assert( sensor != NULL && locked != 0U && busActive != 0U );
    sample->temperature = 2516;
    sample->pressure = 99265UL;
    sample->humidity = 51661UL;
    ticks += 20U;
    return BME_OK;
}

/*-------------------------------------------------------------------------------------------------
    LCD_Cprintf
-------------------------------------------------------------------------------------------------*/
uint32 LCD_Cprintf( LCD *display , uint8 row , uint8 column , const char *format , ... )
{
    char text[ 64 ];
    va_list arguments;

    assert( display == expectedDisplay && row == 1U && column == 0U && locked == 0U );
    va_start( arguments , format );
    vsnprintf( text , sizeof( text ) , format , arguments );
    va_end( arguments );
    assert( strcmp( text , "T+025 H052 P0993    " ) == 0 );
    assert( strlen( text ) == LCD_COLUMNS );
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    return ticks;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 duration )
{
    assert( locked == 0U );
    sleepTicks = duration;
    longjmp( exitPoint , 1 );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    longjmp( exitPoint , 2 );
}

/*-------------------------------------------------------------------------------------------------
    ThreadINT_EnterDeepstop
-------------------------------------------------------------------------------------------------*/
void ThreadINT_EnterDeepstop( void )
{
    assert( locked != 0U && busActive == 0U );
    deepstops++;
}

#include "../src/APP/ThreadBME/ThreadBME.c"

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    LCD display;
    int exitCode;

    expectedDisplay = &display;
    ThreadBME_Configure( &display );
    ThreadBME_Deepstop( );
    assert( deepstops == 1U && busInitializations == 0U && busDestructions == 0U );

    ticks = 0xFFFFFFF0UL;
    exitCode = setjmp( exitPoint );
    if ( exitCode == 0 )
    {
        ThreadBME( );
        assert( 0 );
    }
    assert( exitCode == 1 );
    assert( busInitializations == 1U && sensorInitializations == 1U && busActive != 0U );
    assert( sleepTicks == 980U && locked == 0U );

    ThreadBME_Deepstop( );
    assert( deepstops == 2U && busDestructions == 1U && busInitializations == 2U );
    assert( sensorInitializations == 2U && busActive != 0U && locked == 0U );

    failSensorInitialization = 1U;
    exitCode = setjmp( exitPoint );
    if ( exitCode == 0 )
    {
        ThreadBME_Deepstop( );
        assert( 0 );
    }
    assert( exitCode == 2 );
    assert( deepstops == 3U && busDestructions == 3U && busActive == 0U && locked == 0U );
    return 0;
}
