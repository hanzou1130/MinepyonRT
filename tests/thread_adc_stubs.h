#ifndef THREAD_ADC_STUBS_H
#define THREAD_ADC_STUBS_H

static ADC_Callback adcCallback;
static void *adcContext;
static uint16 adcSample;

/*-------------------------------------------------------------------------------------------------
    PORT_Constructor
-------------------------------------------------------------------------------------------------*/
void PORT_Constructor( PORT *port, uint8 channel, uint8 pin, uint8 direction ) {
    assert( port == &threadAdcSupply && channel == 0U && pin == 1U && direction == PORT_OUTPUT );
}

/*-------------------------------------------------------------------------------------------------
    PORT_Write
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Write( PORT *port, PORT_Level level ) {
    assert( port == &threadAdcSupply && level == PORT_LEVEL_HIGH );
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetMode
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetMode( PORT *port, PORT_Mode mode ) {
    assert( port == &threadAdcSupply && mode == PORT_MODE_GPIO );
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDirection
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetDirection( PORT *port, uint8 direction ) {
    assert( port == &threadAdcSupply && direction == PORT_OUTPUT );
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Constructor
-------------------------------------------------------------------------------------------------*/
void ADC_Constructor( ADC *adc, uint8 channel ) {
    assert( adc == &threadAdc && channel == 4U );
}

/*-------------------------------------------------------------------------------------------------
    ADC_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Initialize( ADC *adc, ADC_Callback callback, void *context ) {
    assert( adc == &threadAdc && context == &threadAdcEvent );
    adcCallback = callback;
    adcContext = context;
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Start
-------------------------------------------------------------------------------------------------*/
uint32 ADC_Start( ADC *adc ) {
    assert( adc == &threadAdc );
    adcCallback( adcSample, adcContext );
    return ADC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ADC_Destructor
-------------------------------------------------------------------------------------------------*/
void ADC_Destructor( ADC *adc )
{
    assert( adc == &threadAdc );
}

#endif
