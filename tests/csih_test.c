#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "CGC.h"
#include "CSIH.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "PORT.h"

static union
{
    uint32 words[ 0x1080U / 4U ];
    uint8 bytes[ 0x1080U ];
} hardware[ CSIH_UNIT_COUNT ];
static uint32 portHardware[ 0x4C40U / 4U ];
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
static void *contexts[ ICU_CHANNEL_MAX ];
static uint8 enabled[ ICU_CHANNEL_MAX ];
static uint8 pending[ ICU_CHANNEL_MAX ];
static Mutex *locks[ 8 ];
static uint8 lockCount;
static uint32 interruptDepth;
static uint32 failCount;
static uint32 signalCount;
static uint32 registerAccesses;
static uint8 threadContext = 1U;
static uint8 resetFailure;
static uint8 waitScenario;
static uint32 expectedTimeout;
static volatile uint32 csiClockActive = 1UL;
static CSIH *waitingDevice;
static uint16 expectedTransmit[ 4 ];
static const uintptr bases[ 4 ] =
{
    0xFFD80000UL , 0xFFD82000UL , 0xFFD84000UL , 0xFFD86000UL
};
static const uint16 channels[ 4 ] = { 29U , 116U , 132U , 158U };
static const CSIH_Pins testPins =
{
    { 11U , 3U , ALT1 } ,
    { 11U , 2U , ALT1 } ,
    { 11U , 4U , ALT1 } ,
    { 9U , 0U , ALT3 }
};

/*-------------------------------------------------------------------------------------------------
    Register
-------------------------------------------------------------------------------------------------*/
static volatile uint8 *Register( uintptr address , uint8 width )
{
    uint8 i;
    uintptr offset;

    registerAccesses++;
    assert( ( address % width ) == 0U );
    if ( ( address >= 0xFFC10000UL )
         && ( address + width <= 0xFFC14C40UL ) )
    {
        return ( volatile uint8 * )portHardware + address - 0xFFC10000UL;
    }
    for ( i = 0U ; i < 4U ; i++ )
    {
        if ( ( address >= bases[ i ] )
             && ( address + width <= bases[ i ] + 0x1080UL ) )
        {
            offset = address - bases[ i ];
            assert( ( ( width == 1U ) && ( offset == 0UL ) )
                    || ( ( width == 2U )
                         && ( ( offset == 0x14UL ) || ( offset == 0x1014UL )
                              || ( offset == 0x1040UL ) || ( offset == 0x1068UL ) ) )
                    || ( ( width == 4U )
                         && ( ( offset == 4UL ) || ( offset == 0x10UL )
                              || ( offset == 0x1008UL )
                              || ( ( offset >= 0x1044UL ) && ( offset <= 0x1060UL ) ) ) ) );
            if ( ( offset == 0UL ) && ( hardware[ i ].bytes[ 0 ] == 0U ) )
            {
                hardware[ i ].words[ 1 ] = 0x10UL;
            }
            return &hardware[ i ].bytes[ offset ];
        }
    }
    assert( 0 );
    return NULL;
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address )  ( *Register( address , 1U ) )
#define REG16( address ) ( *( volatile uint16 * )Register( address , 2U ) )
#define REG32( address ) ( *( volatile uint32 * )Register( address , 4U ) )
#undef CKSC_ICSIS_ACT
#define CKSC_ICSIS_ACT csiClockActive
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/CSIH/CSIH.c"

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    interruptDepth++;
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
    assert( interruptDepth != 0U );
    interruptDepth--;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsThreadContext
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsThreadContext( void )
{
    return ( uint8 )( ( threadContext != 0U ) && ( interruptDepth == 0U ) );
}

/*-------------------------------------------------------------------------------------------------
    Mutex_Constructor
-------------------------------------------------------------------------------------------------*/
void Mutex_Constructor( Mutex *mutex )
{
    static const Mutex unlocked = MUTEX_INITIALIZER;

    *mutex = unlocked;
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    uint8 i;

    assert( interruptDepth == 0U );
    for ( i = 0U ; i < lockCount ; i++ )
    {
        if ( locks[ i ] == mutex )
        {
            return KERNEL_INVALID;
        }
    }
    assert( lockCount < 8U );
    locks[ lockCount++ ] = mutex;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( interruptDepth == 0U && lockCount != 0U );
    assert( locks[ lockCount - 1U ] == mutex );
    lockCount--;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event *event )
{
    memset( event , 0 , sizeof( *event ) );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event *event )
{
    assert( interruptDepth == 0U );
    event->signaled = 0U;
    return resetFailure != 0U ? KERNEL_INVALID : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event *event )
{
    assert( interruptDepth != 0U );
    signalCount++;
    event->signaled = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel , ICU_CCALLBACK callback , void *context )
{
    assert( channel < ICU_CHANNEL_MAX && enabled[ channel ] == 0U );
    callbacks[ channel ] = callback;
    contexts[ channel ] = context;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_IsRegistered
-------------------------------------------------------------------------------------------------*/
uint8 ICU_IsRegistered( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    return ( uint8 )( callbacks[ channel ] != NULL );
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Enable( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX && callbacks[ channel ] != NULL );
    assert( pending[ channel ] == 0U );
    enabled[ channel ] = 1U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    enabled[ channel ] = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel < ICU_CHANNEL_MAX );
    pending[ channel ] = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    InvokeInterrupt
-------------------------------------------------------------------------------------------------*/
static void InvokeInterrupt( uint16 channel )
{
    assert( enabled[ channel ] != 0U && callbacks[ channel ] != NULL );
    callbacks[ channel ]( contexts[ channel ] );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event *event , uint32 timeoutTicks )
{
    CSIH *device = waitingDevice;
    uint16 channel = channels[ device->unit ];
    uint16 index;
    uint16 response;
    uint32 signals = signalCount;
    uint16 receiveBefore;

    assert( interruptDepth == 0U && lockCount == 1U );
    assert( event == &device->event && timeoutTicks == expectedTimeout );
    assert( event->signaled == 0U && device->active != 0U );
    assert( CSIH_Transfer( device , NULL , NULL , 1U , 1UL ) == CSIH_RESULT_BUSY );
    if ( waitScenario == 2U )
    {
        return KERNEL_TIMEOUT;
    }
    if ( waitScenario == 3U )
    {
        return KERNEL_INVALID;
    }
    if ( waitScenario == 4U )
    {
        return KERNEL_OK;
    }
    for ( index = 0U ; index < device->size ; index++ )
    {
        assert( device->index == index );
        assert( hardware[ device->unit ].words[ 0x1008U / 4U ] ==
                ( ( ( 0xFFUL ^ ( 1UL << device->chipSelect ) ) << 16U )
                  | ( expectedTransmit[ index ] & device->dataMask ) ) );
        if ( ( waitScenario >= 5U ) && ( waitScenario <= 7U ) && ( index == 1U ) )
        {
            hardware[ device->unit ].words[ 1 ] =
                waitScenario == 5U ? 1UL : ( waitScenario == 6U ? 2UL : 8UL );
            InvokeInterrupt( waitScenario == 5U ? channel + 2U : channel );
            assert( device->active == 0U && event->signaled != 0U );
            assert( signalCount == signals + 1U );
            return KERNEL_OK;
        }
        response = ( uint16 )( ( expectedTransmit[ index ] ^ 0xA55AU ) & device->dataMask );
        hardware[ device->unit ].words[ 0x1014U / 4U ] = response;
        receiveBefore = device->receive == NULL ? 0U : device->receive[ index ];
        if ( ( index & 1U ) == 0U )
        {
            InvokeInterrupt( channel );
            if ( device->receive != NULL )
            {
                assert( device->receive[ index ] == receiveBefore );
            }
        }
        else
        {
            InvokeInterrupt( channel + 1U );
        }
        assert( device->index == index && event->signaled == 0U );
        InvokeInterrupt( ( index & 1U ) == 0U ? channel + 1U : channel );
        assert( device->index == index + 1U );
    }
    assert( event->signaled != 0U && signalCount == signals + 1U );
    assert( enabled[ channel ] == 0U && enabled[ channel + 1U ] == 0U
            && enabled[ channel + 2U ] == 0U );
    return waitScenario == 8U ? KERNEL_TIMEOUT : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    TestTransfer
-------------------------------------------------------------------------------------------------*/
static void TestTransfer( CSIH *device )
{
    uint16 data[ 4 ] = { 0x1234U , 0xABCDU , 0x5AA5U , 0xFFFFU };
    uint16 receivedData[ 4 ];
    uint16 i;
    uint32 signals;
    uint32 accesses;
    CSIH_Config config = { 3000000UL , CSIH_MODE0 , 16U , CSIH_MSB_FIRST };

    waitingDevice = device;
    expectedTimeout = 123UL;
    memcpy( expectedTransmit , data , sizeof( data ) );
    memset( receivedData , 0 , sizeof( receivedData ) );
    assert( CSIH_Transfer( device , data , receivedData , 4U , expectedTimeout ) == CSIH_RESULT_OK );
    for ( i = 0U ; i < 4U ; i++ )
    {
        assert( receivedData[ i ] == ( uint16 )( data[ i ] ^ 0xA55AU ) );
    }
    assert( CSIH_Transfer( device , data , data , 4U , expectedTimeout ) == CSIH_RESULT_OK );
    assert( data[ 0 ] == ( uint16 )( 0x1234U ^ 0xA55AU ) );
    for ( i = 0U ; i < 4U ; i++ )
    {
        expectedTransmit[ i ] = 0xFFFFU;
    }
    assert( CSIH_Transfer( device , NULL , receivedData , 4U , expectedTimeout ) == CSIH_RESULT_OK );
    assert( receivedData[ 3 ] == 0x5AA5U );
    assert( CSIH_Transfer( device , NULL , NULL , 1U , expectedTimeout ) == CSIH_RESULT_OK );

    signals = signalCount;
    accesses = registerAccesses;
    assert( CSIH_Transfer( device , NULL , NULL , 0U , expectedTimeout ) == CSIH_RESULT_OK );
    assert( signalCount == signals && registerAccesses == accesses );
    threadContext = 0U;
    assert( CSIH_Transfer( device , NULL , NULL , 1U , expectedTimeout ) == CSIH_RESULT_INVALID );
    threadContext = 1U;

    for ( waitScenario = 2U ; waitScenario <= 7U ; waitScenario++ )
    {
        uint32 expectedResult = waitScenario == 2U ? CSIH_RESULT_TIMEOUT :
                                ( waitScenario <= 4U ? CSIH_RESULT_KERNEL_ERROR :
                                  ( waitScenario == 5U ? CSIH_RESULT_OVERRUN :
                                    ( waitScenario == 6U ? CSIH_RESULT_PARITY_ERROR :
                                      CSIH_RESULT_DATA_ERROR ) ) );
        uint16 channel = channels[ device->unit ];
        uint16 snapshot[ 4 ];

        memset( receivedData , 0xCC , sizeof( receivedData ) );
        assert( CSIH_Transfer( device , NULL , receivedData , 4U , expectedTimeout ) == expectedResult );
        assert( hardware[ device->unit ].bytes[ 0 ] == 0U && device->initialized == 0U );
        assert( device->transmit == NULL && device->receive == NULL && device->active == 0U );
        assert( enabled[ channel ] == 0U && enabled[ channel + 1U ] == 0U
                && enabled[ channel + 2U ] == 0U );
        if ( waitScenario >= 5U )
        {
            assert( receivedData[ 0 ] == 0x5AA5U && receivedData[ 1 ] == 0xCCCCU );
        }
        memcpy( snapshot , receivedData , sizeof( snapshot ) );
        signals = signalCount;
        callbacks[ channel ]( device );
        callbacks[ channel + 1U ]( device );
        callbacks[ channel + 2U ]( device );
        assert( memcmp( snapshot , receivedData , sizeof( snapshot ) ) == 0 && signalCount == signals );
        assert( CSIH_Transfer( device , NULL , NULL , 1U , expectedTimeout ) == CSIH_RESULT_INVALID );
        assert( CSIH_Initialize( device , &config ) == CSIH_RESULT_OK );
    }
    waitScenario = 8U;
    assert( CSIH_Transfer( device , NULL , NULL , 1U , expectedTimeout ) == CSIH_RESULT_OK );
    waitScenario = 0U;
    resetFailure = 1U;
    assert( CSIH_Transfer( device , NULL , NULL , 1U , expectedTimeout ) == CSIH_RESULT_KERNEL_ERROR );
    resetFailure = 0U;
    assert( device->initialized == 0U );
    assert( CSIH_Initialize( device , &config ) == CSIH_RESULT_OK );
    config.dataBits = 8U;
    config.bitOrder = CSIH_LSB_FIRST;
    assert( CSIH_Initialize( device , &config ) == CSIH_RESULT_OK );
    expectedTransmit[ 0 ] = 0xFFU;
    assert( CSIH_Transfer( device , NULL , receivedData , 1U , expectedTimeout ) == CSIH_RESULT_OK );
    assert( receivedData[ 0 ] == 0xA5U );
}

/*-------------------------------------------------------------------------------------------------
    TestOwnership
-------------------------------------------------------------------------------------------------*/
static void TestOwnership( void )
{
    CSIH first;
    CSIH second;
    CSIH_Config config = { 1000000UL , CSIH_MODE0 , 8U , CSIH_MSB_FIRST };
    CSIH_Pins selectedPins = testPins;
    uint32 accesses;

    CSIH_Constructor( &first , 2U , &testPins , 0U );
    callbacks[ 133U ] = CSIH_ReceiveInterrupt;
    contexts[ 133U ] = &second;
    accesses = registerAccesses;
    assert( CSIH_Initialize( &first , &config ) == CSIH_RESULT_BUSY );
    assert( contexts[ 133U ] == &second && registerAccesses == accesses );
    callbacks[ 133U ] = NULL;
    contexts[ 133U ] = NULL;
    hardware[ 2 ].bytes[ 0 ] = 0x80U;
    assert( CSIH_Initialize( &first , &config ) == CSIH_RESULT_BUSY );
    assert( hardware[ 2 ].bytes[ 0 ] == 0x80U );
    hardware[ 2 ].bytes[ 0 ] = 0U;
    assert( CSIH_Initialize( &first , &config ) == CSIH_RESULT_OK );

    selectedPins.sck.channel = 0U;
    selectedPins.sck.pin = 6U;
    selectedPins.sck.functionNo = ALT4;
    selectedPins.so.channel = 0U;
    selectedPins.so.pin = 5U;
    selectedPins.so.functionNo = ALT4;
    selectedPins.si.channel = 0U;
    selectedPins.si.pin = 4U;
    selectedPins.si.functionNo = ALT4;
    selectedPins.cs.channel = 0U;
    selectedPins.cs.pin = 9U;
    selectedPins.cs.functionNo = ALT2;
    CSIH_Constructor( &second , 1U , &selectedPins , 0U );
    assert( CSIH_Initialize( &second , &config ) == CSIH_RESULT_OK );
    assert( hardware[ 1 ].bytes[ 0 ] == 0xE1U && hardware[ 2 ].bytes[ 0 ] == 0xE1U );
    CSIH_Destructor( &second );
    assert( contexts[ 132U ] == &first && hardware[ 2 ].bytes[ 0 ] == 0xE1U );
    CSIH_Destructor( &first );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    CSIH device;
    CSIH duplicate;
    CSIH invalid;
    CSIH_Pins selectedPins = testPins;
    CSIH_Config config = { 3000000UL , CSIH_MODE0 , 16U , CSIH_MSB_FIRST };
    uint32 accesses;
    uint16 unit;
    uint16 mode;
    uint32 control;

    memset( portHardware , 0xFF , sizeof( portHardware ) );
    for ( unit = 0U ; unit < 12U ; unit++ )
    {
        portHardware[ ( 0x4B00U + unit * 4U ) / 4U ] = 0UL;
    }
    CSIH_Constructor( &invalid , 4U , &testPins , 0U );
    accesses = registerAccesses;
    assert( CSIH_Initialize( &invalid , &config ) == CSIH_RESULT_INVALID );
    assert( CSIH_Transfer( &invalid , NULL , NULL , 1U , 1UL ) == CSIH_RESULT_INVALID );
    CSIH_Destructor( &invalid );
    assert( accesses == registerAccesses );
    CSIH_Constructor( &invalid , 2U , &testPins , 4U );
    assert( CSIH_Initialize( &invalid , &config ) == CSIH_RESULT_INVALID );

    for ( unit = 0U ; unit < 4U ; unit++ )
    {
        CSIH_Constructor( &device , ( uint8 )unit , &testPins , 0U );
        assert( CSIH_Transfer( &device , NULL , NULL , 1U , 1UL ) == CSIH_RESULT_INVALID );
        assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
        assert( hardware[ unit ].bytes[ 0 ] == 0xE1U );
        assert( hardware[ unit ].words[ 0x1068U / 4U ] == 14UL );
        assert( hardware[ unit ].words[ 0x1070U / 4U ] == 0UL );
        assert( device.clockHz == 2857142UL );
        assert( contexts[ channels[ unit ] ] == &device );
        assert( contexts[ channels[ unit ] + 1U ] == &device );
        assert( contexts[ channels[ unit ] + 2U ] == &device );
        CSIH_Constructor( &duplicate , ( uint8 )unit , &testPins , 0U );
        accesses = registerAccesses;
        assert( CSIH_Initialize( &duplicate , &config ) == CSIH_RESULT_BUSY );
        CSIH_Destructor( &duplicate );
        assert( accesses == registerAccesses );
        assert( contexts[ channels[ unit ] ] == &device );
        CSIH_Destructor( &device );
        assert( callbacks[ channels[ unit ] ] == NULL && hardware[ unit ].bytes[ 0 ] == 0U );
        assert( CSIH_Initialize( &duplicate , &config ) == CSIH_RESULT_OK );
        CSIH_Destructor( &duplicate );
    }

    selectedPins.cs.pin = 3U;
    selectedPins.cs.functionNo = ALT2;
    CSIH_Constructor( &device , 2U , &selectedPins , 3U );
    REG16( 0xFFC1422CUL ) &= ( uint16 )~0x0CU;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
    assert( ( REG16( 0xFFC1032CUL ) & 0x1CUL ) == 0x10U );
    assert( ( REG16( 0xFFC1042CUL ) & 0x1CUL ) == 0x1CU );
    assert( ( REG16( 0xFFC1402CUL ) & 0x1CUL ) == 0x10U );
    assert( ( REG16( 0xFFC1422CUL ) & 0x0CUL ) == 0x0CU );
    for ( mode = 0U ; mode < 4U ; mode++ )
    {
        config.mode = ( CSIH_Mode )mode;
        config.dataBits = mode == 0U ? 16U : 8U;
        config.bitOrder = mode == 3U ? CSIH_LSB_FIRST : CSIH_MSB_FIRST;
        assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
        control = REG32( 0xFFD84010UL );
        assert( ( control & 0x20000UL ) == ( mode < 2U ? 0x20000UL : 0UL ) );
        assert( ( control & 0x10010UL ) == 0x10UL );
        assert( ( REG32( 0xFFD85050UL ) & 0x10000UL ) ==
                ( ( mode & 1U ) == 0U ? 0x10000UL : 0UL ) );
        assert( ( REG32( 0xFFD85050UL ) & 0x40000UL ) == ( mode == 3U ? 0x40000UL : 0UL ) );
    }
    config.mode = CSIH_MODE0;
    config.dataBits = 16U;
    config.bitOrder = CSIH_MSB_FIRST;
    config.clockHz = 10000000UL;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK && device.clockHz == 10000000UL );
    config.clockHz = 153UL;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
    assert( REG16( 0xFFD84014UL ) == 0xC000U && REG16( 0xFFD85068UL ) == 4085U );
    for ( mode = 0U ; mode < 3U ; mode++ )
    {
        config.clockHz = mode == 0U ? 0UL : ( mode == 1U ? 152UL : 10000001UL );
        accesses = registerAccesses;
        assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_INVALID );
        assert( registerAccesses == accesses );
    }
    config.clockHz = 3000000UL;
    csiClockActive = 3UL;
    accesses = registerAccesses;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_CLOCK_ERROR );
    assert( registerAccesses == accesses );
    csiClockActive = 2UL;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
    csiClockActive = 1UL;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
    TestTransfer( &device );
    CSIH_Destructor( &device );
    assert( ( REG16( 0xFFC1032CUL ) & 0x1CUL ) == 0x1CU );
    assert( ( REG16( 0xFFC1042CUL ) & 0x1CUL ) == 0U );

    selectedPins.cs.pin = 2U;
    CSIH_Constructor( &device , 2U , &selectedPins , 2U );
    config.dataBits = 16U;
    assert( CSIH_Initialize( &device , &config ) == CSIH_RESULT_OK );
    assert( ( REG16( 0xFFC10524UL ) & 0x04U ) != 0U );
    assert( ( REG16( 0xFFC10424UL ) & 0x04U ) != 0U );
    assert( ( REG16( 0xFFC10324UL ) & 0x04U ) == 0U );
    waitingDevice = &device;
    expectedTimeout = 123UL;
    expectedTransmit[ 0 ] = 0xD0FFU;
    assert( CSIH_Transfer( &device , expectedTransmit , NULL , 1U , expectedTimeout ) == CSIH_RESULT_OK );
    assert( REG32( 0xFFD85008UL ) == 0x00FBD0FFUL );
    CSIH_Destructor( &device );

    TestOwnership( );
    assert( failCount == 0UL && lockCount == 0U && interruptDepth == 0UL );
    return 0;
}
