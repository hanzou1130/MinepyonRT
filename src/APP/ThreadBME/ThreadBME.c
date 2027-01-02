/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "BME.h"
#include "CSIH.h"
#include "Kernel.h"
#include "LCD.h"
#include "Mutex.h"
#include "PORT.h"
#include "ThreadBME.h"
#include "ThreadINT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define THREAD_BME_INTERVAL_TICKS 1000U
#define THREAD_BME_LCD_ROW        1U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
/* The starter kit uses 5 V EVCC; BME680 VDDIO is limited to 3.6 V. */
static const CSIH_Pins threadBmePins =
{
    { 11U , 3U , ALT1 } ,
    { 11U , 2U , ALT1 } ,
    { 11U , 4U , ALT1 } ,
    { 9U , 2U , ALT2 }
};
static const CSIH_Config threadBmeConfig = { 1000000UL , CSIH_MODE0 , 16U , CSIH_MSB_FIRST };
static CSIH threadBmeBus;
static BME threadBmeSensor;
static Mutex threadBmeMutex;
static LCD *threadBmeDisplay;
static uint8 threadBmeStarted;

/*-------------------------------------------------------------------------------------------------
    ThreadBME_Initialize
-------------------------------------------------------------------------------------------------*/
static uint32 ThreadBME_Initialize( void )
{
    uint32 result;

    result = CSIH_Initialize( &threadBmeBus , &threadBmeConfig );
    if ( result != CSIH_RESULT_OK )
    {
        return result;
    }
    result = BME_Initialize( &threadBmeSensor );
    if ( result != BME_OK )
    {
        CSIH_Destructor( &threadBmeBus );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    ThreadBME_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadBME_Configure( LCD *lcd )
{
    threadBmeDisplay = lcd;
    threadBmeStarted = 0U;
    Mutex_Constructor( &threadBmeMutex );
    CSIH_Constructor( &threadBmeBus , 2U , &threadBmePins , 2U );
    BME_Constructor( &threadBmeSensor , &threadBmeBus );
}

/*-------------------------------------------------------------------------------------------------
    ThreadBME_Deepstop
-------------------------------------------------------------------------------------------------*/
void ThreadBME_Deepstop( void )
{
    uint32 result;

    if ( MutexLock( &threadBmeMutex ) != MUTEX_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( threadBmeStarted != 0U )
    {
        CSIH_Destructor( &threadBmeBus );
    }
    ThreadINT_EnterDeepstop( );
    if ( threadBmeStarted != 0U )
    {
        result = ThreadBME_Initialize( );
        if ( result != BME_OK )
        {
            MutexUnlock( &threadBmeMutex );
            Kernel_Fail( );
            return;
        }
    }
    if ( MutexUnlock( &threadBmeMutex ) != MUTEX_OK )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadBME
-------------------------------------------------------------------------------------------------*/
void ThreadBME( void )
{
    BME_Sample sample;
    uint32 result;
    uint32 started;
    uint32 elapsed;
    int32 temperature;

    if ( MutexLock( &threadBmeMutex ) != MUTEX_OK )
    {
        Kernel_Fail( );
        return;
    }
    result = ThreadBME_Initialize( );
    if ( result == BME_OK )
    {
        threadBmeStarted = 1U;
    }
    if ( MutexUnlock( &threadBmeMutex ) != MUTEX_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( result != BME_OK )
    {
        Kernel_Fail( );
        return;
    }
    for ( ; ; )
    {
        started = Kernel_GetTicks( );
        if ( MutexLock( &threadBmeMutex ) != MUTEX_OK )
        {
            Kernel_Fail( );
            return;
        }
        result = BME_Measure( &threadBmeSensor , &sample );
        if ( MutexUnlock( &threadBmeMutex ) != MUTEX_OK )
        {
            Kernel_Fail( );
            return;
        }
        if ( result != BME_OK )
        {
            Kernel_Fail( );
            return;
        }
        temperature = ( sample.temperature + ( sample.temperature < 0 ? -50 : 50 ) ) / 100;
        if ( LCD_Cprintf( threadBmeDisplay , THREAD_BME_LCD_ROW , 0U ,
                          "T%+04ld H%03lu P%04lu    " , ( long )temperature ,
                          ( unsigned long )( ( sample.humidity + 500U ) / 1000U ) ,
                          ( unsigned long )( ( sample.pressure + 50U ) / 100U ) ) != 0U )
        {
            Kernel_Fail( );
            return;
        }
        elapsed = Kernel_GetTicks( ) - started;
        if ( ( elapsed < THREAD_BME_INTERVAL_TICKS )
             && ( Kernel_Wait( THREAD_BME_INTERVAL_TICKS - elapsed ) != KERNEL_OK ) )
        {
            Kernel_Fail( );
            return;
        }
    }
}
