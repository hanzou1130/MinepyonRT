#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "ADC.h"
#include "CGC.h"
#include "ICU.h"
#include "Kernel.h"

static uint32 registers[ 0x50CU / 4U ];
static ICU_CCALLBACK registeredCallback;
static void *registeredContext;
static uint8 clockOk = 1U;
static uint8 interruptEnabled;
static uint8 failClear;
static uint8 failEnable;
static uint8 failDisable;
static uint32 lockDepth;
static uint32 failCount;
static uint32 callbackCount;
static uint16 callbackValue;
static void *callbackContext;
static ADC *waitingAdc;
static uint8 waitBehavior;
static uint32 waitCalls;
static uint8 stopWaitBehavior;
static uint32 stopWaitCalls;
static uint8 monitorStopReads;
static uint32 stopSettlingReads;

/*-------------------------------------------------------------------------------------------------
    Register32
-------------------------------------------------------------------------------------------------*/
static volatile uint32 *Register32( uint32 address )
{
    assert( address >= 0xFFF20000UL && address < 0xFFF2050CUL );
    assert( ( address & 3UL ) == 0UL );
    if ( ( address == 0xFFF20308UL )
         && ( monitorStopReads != 0U ) )
    {
        stopSettlingReads++;
    }
    return &registers[ ( address - 0xFFF20000UL ) / 4UL ];
}

#undef REG32
#define REG32( address ) ( *Register32( address ) )
#include "../src/MCAL/ADC/ADC.c"

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    lockDepth++;
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
    assert( lockDepth != 0U );
    lockDepth--;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks )
{
    uint32 failures = failCount;

    assert( ticks == 1U && lockDepth == 0U );
    assert( waitingAdc->state == ADC_STATE_STOPPING );
    if ( stopWaitBehavior != 0U )
    {
        assert( interruptEnabled == 0U && ( ADC_SGCR1 & ADC_SCAN_INTERRUPT ) == 0UL );
        if ( stopWaitBehavior == 3U )
        {
            assert( ADC_SGSTPCR1 == ADC_STOP_TRIGGER );
            return KERNEL_INVALID;
        }
        else if ( stopWaitBehavior == 1U )
        {
            assert( ADC_SGSTPCR1 == 0UL );
            ADC_SGSTR = ADC_SG1_ACTIVE;
            stopWaitBehavior = 2U;
        }
        else
        {
            assert( ADC_SGSTPCR1 == ADC_STOP_TRIGGER );
            ADC_SGSTR = 0UL;
            monitorStopReads = 1U;
            stopSettlingReads = 0U;
            stopWaitBehavior = 0U;
        }
        stopWaitCalls++;
        return KERNEL_OK;
    }
    assert( ADC_Start( waitingAdc ) == ADC_RESULT_BUSY );
    ADC_Destructor( waitingAdc );
    assert( failCount == failures + 1U && adcOwner == waitingAdc );
    assert( ADC_Deepstop( waitingAdc ) == ADC_RESULT_BUSY );
    assert( ADC_Wakeup( waitingAdc ) == ADC_RESULT_INVALID );
    waitCalls++;
    if ( waitBehavior == 1U )
    {
        return KERNEL_INVALID;
    }
    if ( waitBehavior == 2U )
    {
        ADC_DIR0 = ADC_WRITE_FLAG | 0x789U;
        registeredCallback( registeredContext );
    }
    else
    {
        assert( waitBehavior == 3U );
        ADC_SGSTR = 0UL;
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    CGC_ConfigureADCClock
-------------------------------------------------------------------------------------------------*/
uint8 CGC_ConfigureADCClock( void )
{
    assert( lockDepth != 0U );
    return clockOk;
}

/*-------------------------------------------------------------------------------------------------
    ICU_IsRegistered
-------------------------------------------------------------------------------------------------*/
uint8 ICU_IsRegistered( uint16 channel )
{
    assert( channel == 18U );
    return registeredCallback != NULL;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel , ICU_CCALLBACK callback , void *context )
{
    assert( channel == 18U );
    registeredCallback = callback;
    registeredContext = context;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel == 18U );
    if ( monitorStopReads != 0U )
    {
        assert( stopSettlingReads >= 8U );
        monitorStopReads = 0U;
    }
    return failClear != 0U ? ICU_RESULT_UNSUPPORTED : ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Enable( uint16 channel )
{
    assert( channel == 18U );
    if ( failEnable != 0U )
    {
        return ICU_RESULT_INVALID;
    }
    interruptEnabled = 1U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel == 18U );
    if ( failDisable != 0U )
    {
        return ICU_RESULT_INVALID;
    }
    interruptEnabled = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ConversionComplete
-------------------------------------------------------------------------------------------------*/
static void ConversionComplete( uint16 value , void *context )
{
    callbackValue = value;
    callbackContext = context;
    callbackCount++;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    ADC first;
    ADC second;
    uint32 token = 7U;

    ADC_Constructor( &first , 36U );
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_INVALID );
    ADC_Constructor( &first , 2U );
    assert( ADC_Initialize( &first , NULL , &token ) == ADC_RESULT_INVALID );
    assert( ADC_Start( &first ) == ADC_RESULT_INVALID );
    assert( ADC_Deepstop( &first ) == ADC_RESULT_INVALID );
    assert( ADC_Wakeup( &first ) == ADC_RESULT_INVALID );
    clockOk = 0U;
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_CLOCK_ERROR );
    clockOk = 1U;
    ADC_SGCR2 = ADC_HARDWARE_TRIGGER;
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_BUSY );
    ADC_SGCR2 = 0U;
    registeredCallback = ADC_Interrupt;
    registeredContext = NULL;
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_BUSY );
    registeredCallback = NULL;
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_OK );
    assert( ADC_VCR0 == 2U && ADC_SGCR1 == ADC_SCAN_INTERRUPT );
    assert( ADC_SGVCSP1 == 0U && ADC_SGVCEP1 == 0U && ADC_SGMCYCR1 == 0U );
    assert( ADC_SMPCR == ADC_SAMPLE_CYCLES && ADC_ADCR == 0U );
    ADC_Constructor( &second , 35U );
    assert( ADC_Initialize( &second , ConversionComplete , &token ) == ADC_RESULT_BUSY );
    failEnable = 1U;
    assert( ADC_Start( &first ) == ADC_RESULT_INTERRUPT_ERROR );
    assert( first.busy == 0U && ADC_SGSTCR1 == 0U );
    failEnable = 0U;
    assert( ADC_Start( &first ) == ADC_RESULT_OK );
    assert( interruptEnabled != 0U && ADC_SGSTCR1 == 1U );
    assert( ADC_Start( &first ) == ADC_RESULT_BUSY );
    ADC_Destructor( &second );
    assert( adcOwner == &first && interruptEnabled != 0U );
    waitingAdc = &first;
    stopWaitBehavior = 1U;
    ADC_Destructor( &first );
    assert( stopWaitCalls == 2U && adcOwner == NULL && registeredCallback == NULL );
    assert( first.busy == 0U && interruptEnabled == 0U && ADC_SGCR1 == 0UL );
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_OK );
    assert( ADC_Start( &first ) == ADC_RESULT_OK );
    ADC_SGSTPCR1 = 0UL;
    ADC_SGSTR = ADC_SG1_ACTIVE;
    stopWaitBehavior = 2U;
    ADC_Destructor( &first );
    assert( stopWaitCalls == 3U && adcOwner == NULL && registeredCallback == NULL );
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_OK );
    assert( ADC_Start( &first ) == ADC_RESULT_OK );
    ADC_DIR0 = ADC_WRITE_FLAG | 0xABCU;
    registeredCallback( registeredContext );
    assert( callbackCount == 1U && callbackValue == 0xABCU && callbackContext == &token );
    assert( first.busy == 0U );
    failClear = 1U;
    assert( ADC_Start( &first ) == ADC_RESULT_INTERRUPT_ERROR );
    failClear = 0U;
    failDisable = 1U;
    assert( ADC_Deepstop( &first ) == ADC_RESULT_INTERRUPT_ERROR );
    assert( first.state == ADC_STATE_READY && interruptEnabled != 0U );
    failDisable = 0U;
    failClear = 1U;
    assert( ADC_Deepstop( &first ) == ADC_RESULT_INTERRUPT_ERROR );
    assert( first.state == ADC_STATE_READY && interruptEnabled == 0U );
    failClear = 0U;
    assert( ADC_Deepstop( &first ) == ADC_RESULT_OK );
    assert( interruptEnabled == 0U && registeredCallback != NULL );
    assert( first.callback == ConversionComplete && first.context == &token );
    assert( ADC_Start( &first ) == ADC_RESULT_BUSY );
    assert( ADC_Initialize( &second , ConversionComplete , NULL ) == ADC_RESULT_BUSY );
    assert( ADC_Deepstop( &first ) == ADC_RESULT_BUSY );
    ADC_SGSTR = 0x4000UL;
    assert( ADC_Wakeup( &first ) == ADC_RESULT_BUSY );
    ADC_SGSTR = 0UL;
    ADC_SGCR2 = ADC_HARDWARE_TRIGGER;
    assert( ADC_Wakeup( &first ) == ADC_RESULT_BUSY );
    ADC_SGCR2 = 0UL;
    clockOk = 0U;
    assert( ADC_Wakeup( &first ) == ADC_RESULT_CLOCK_ERROR );
    clockOk = 1U;
    failClear = 1U;
    assert( ADC_Wakeup( &first ) == ADC_RESULT_INTERRUPT_ERROR );
    failClear = 0U;
    ADC_VCR0 = 0UL;
    ADC_SMPCR = 0UL;
    assert( ADC_Wakeup( &first ) == ADC_RESULT_OK );
    assert( ADC_VCR0 == 2U && ADC_SMPCR == ADC_SAMPLE_CYCLES );
    assert( ADC_Wakeup( &first ) == ADC_RESULT_INVALID );
    assert( ADC_Start( &first ) == ADC_RESULT_OK );
    waitingAdc = &first;
    waitBehavior = 1U;
    assert( ADC_Deepstop( &first ) == ADC_RESULT_INVALID );
    assert( first.busy != 0U && first.state == ADC_STATE_READY && waitCalls == 1U );
    waitBehavior = 2U;
    assert( ADC_Deepstop( &first ) == ADC_RESULT_OK );
    assert( callbackCount == 2U && callbackValue == 0x789U && callbackContext == &token );
    assert( first.busy == 0U && waitCalls == 2U && interruptEnabled == 0U );
    assert( ADC_Wakeup( &first ) == ADC_RESULT_OK );
    ADC_SGSTR = 0x4000UL;
    waitBehavior = 3U;
    assert( ADC_Deepstop( &first ) == ADC_RESULT_OK && waitCalls == 3U );
    failDisable = 1U;
    ADC_Destructor( &first );
    assert( adcOwner == &first && registeredCallback != NULL );
    failDisable = 0U;
    ADC_Destructor( &first );
    assert( registeredCallback == NULL && interruptEnabled == 0U );
    assert( ADC_Initialize( &first , ConversionComplete , &token ) == ADC_RESULT_OK );
    ADC_Destructor( &first );
    assert( adcOwner == NULL && registeredCallback == NULL && interruptEnabled == 0U );

    assert( ADC_Initialize( &second , ConversionComplete , NULL ) == ADC_RESULT_OK );
    assert( ADC_Start( &second ) == ADC_RESULT_OK );
    ADC_DIR0 = ADC_WRITE_FLAG | 0xABFU;
    registeredCallback( registeredContext );
    assert( callbackCount == 3U && callbackValue == 0xABCU && callbackContext == NULL );
    assert( ADC_Start( &second ) == ADC_RESULT_OK );
    ADC_DIR0 = 0U;
    registeredCallback( registeredContext );
    assert( failCount == 5U && callbackCount == 3U );
    assert( lockDepth == 0U );
    waitingAdc = &second;
    ADC_SGSTR = ADC_SG1_ACTIVE;
    stopWaitBehavior = 3U;
    ADC_Destructor( &second );
    assert( failCount == 6U && adcOwner == &second && registeredCallback != NULL );
    assert( second.state == ADC_STATE_STOPPING && lockDepth == 0U );
    return 0;
}
