/*-------------------------------------------------------------------------------------------------
    LAYER   :   VDI
    FILE    :   SR04.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   HC-SR04 Ultrasonic Sensor Driver
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "PORT.h"
#include "SR04.h"
#include "TAUJ.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define SR04_PORT                 8U
#define SR04_TRIGGER_PIN          12U
#define SR04_ECHO_PIN             11U
#define SR04_TIMER_UNIT           1U
#define SR04_CAPTURE_CHANNEL      2U
#define SR04_TIMEOUT_CHANNEL      3U
#define SR04_TRIGGER_US           10U
#define SR04_TIMEOUT_MS           40ULL
#define SR04_MEASURING            0xFFU
#define SR04_MIN_CAPTURE_TICKS    580UL
#define SR04_MAX_CAPTURE_TICKS    116000UL
#define SR04_TICKS_PER_CM         290UL

/*-------------------------------------------------------------------------------------------------
    SR04_Callback
-------------------------------------------------------------------------------------------------*/
static void SR04_Callback( void *context )
{
    SR04 *this = context;

    if ( this->result == SR04_MEASURING )
    {
        this->captureValue = TAUJ_GetReload( &this->capture );
        this->result = SR04_OK;
        Kernel_EventSignalFromISR( &this->event );
    }
}

/*-------------------------------------------------------------------------------------------------
    SR04_TimeoutCallback
-------------------------------------------------------------------------------------------------*/
static void SR04_TimeoutCallback( void *context )
{
    SR04 *this = context;

    if ( this->result == SR04_MEASURING )
    {
        this->result = SR04_TIMEOUT;
        Kernel_EventSignalFromISR( &this->event );
    }
}

/*-------------------------------------------------------------------------------------------------
    SR04_Trigger
-------------------------------------------------------------------------------------------------*/
static void SR04_Trigger( SR04 *this )
{
    PORT_Write      ( &this->trigger , PORT_LEVEL_HIGH );
    Kernel_Spinlock ( SR04_TRIGGER_US );
    PORT_Write      ( &this->trigger , PORT_LEVEL_LOW  );
}


/*-------------------------------------------------------------------------------------------------
    SR04_Constructor
-------------------------------------------------------------------------------------------------*/
void SR04_Constructor( SR04 *this )
{
    this->captureValue = 0UL;
    this->result = SR04_TIMEOUT;
    Kernel_EventInit          ( &this->event );
    PORT_Constructor          ( &this->trigger , SR04_PORT        , SR04_TRIGGER_PIN  , PORT_OUTPUT );
    PORT_Constructor          ( &this->echo    , SR04_PORT        , SR04_ECHO_PIN     , PORT_INPUT  );
    TAUJ_Constructor          ( &this->capture , SR04_TIMER_UNIT  , SR04_CAPTURE_CHANNEL );
    TAUJ_Constructor          ( &this->timeout , SR04_TIMER_UNIT  , SR04_TIMEOUT_CHANNEL );

    PORT_Write                ( &this->trigger , PORT_LEVEL_LOW );
    PORT_SetMode              ( &this->trigger , PORT_MODE_GPIO );
    PORT_SetDirection         ( &this->trigger , PORT_OUTPUT );
    PORT_SetInputBuffer       ( &this->echo    , 1U );
    PORT_SetBidirection       ( &this->echo    , 0U );
    PORT_SetDirection         ( &this->echo    , PORT_INPUT );
    PORT_SetMode              ( &this->echo    , PORT_MODE_GPIO );
    PORT_SetFunction          ( &this->echo    , ALT1 );
    PORT_SetMode              ( &this->echo    , PORT_MODE_PERIPHERAL );
    TAUJ_Initialize           ( &this->capture , 1ULL );
    TAUJ_InitializeTimeout    ( &this->timeout , SR04_TIMEOUT_MS );
    TAUJ_ConfigureHighCapture ( &this->capture );
    TAUJ_SetCallback          ( &this->capture , SR04_Callback , this );
    TAUJ_SetCallback          ( &this->timeout , SR04_TimeoutCallback , this );
}


/*-------------------------------------------------------------------------------------------------
    SR04_Measure
-------------------------------------------------------------------------------------------------*/
uint32  SR04_Measure( SR04 *this , uint32 *distanceCm )
{
    uint64  ticks;
    uint32  waitResult;

    this->result = SR04_MEASURING;
    TAUJ_StartInput( &this->capture );
    TAUJ_StartInput( &this->timeout );
    SR04_Trigger( this );
    waitResult = Kernel_EventWait( &this->event , KERNEL_EVENT_WAIT_FOREVER );

    TAUJ_Stop( &this->timeout );
    TAUJ_Stop( &this->capture );
    if ( waitResult != KERNEL_OK )
    {
        return SR04_ERROR;
    }
    if ( this->result == SR04_TIMEOUT )
    {
        return SR04_TIMEOUT;
    }
    ticks = ( uint64 )this->captureValue + 1ULL;
    if ( ( ticks < SR04_MIN_CAPTURE_TICKS ) || ( ticks > SR04_MAX_CAPTURE_TICKS ) )
    {
        return SR04_OUT_OF_RANGE;
    }
    *distanceCm = ( ( uint32 )ticks + SR04_TICKS_PER_CM / 2U ) / SR04_TICKS_PER_CM;
    return SR04_OK;
}
