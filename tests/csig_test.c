#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "type.h"
#include "CGC.h"
#include "CSIG.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "PORT.h"

static union
{
    uint32 words[ 0x1020U / 4U ];
    uint8 bytes[ 0x1020U ];
} hardware;
static uint32 portHardware[ 0x4C40U / 4U ];
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
static void *contexts[ ICU_CHANNEL_MAX ];
static uint8 enabled[ ICU_CHANNEL_MAX ];
static uint8 pending[ ICU_CHANNEL_MAX ];
static Mutex *locks[ 4 ];
static uint8 lockCount;
static uint32 interruptDepth;
static uint32 failCount;
static uint32 signalCount;
static uint32 chipSelectWrites;
static uint32 transmitWrites;
static uint32 accesses;
static uint8 threadContext = 1U;
static uint8 resetFailure;
static uint32 csiClock = 1UL;
static uint32 pllClock = 3UL;
static uint16 interruptSelect;
static CSIG *waitingDevice;
static uint16 expectedTransmit[ 4 ];
static uint8 waitScenario;
static const CSIG_Pins testPins =
{
    { 10U , 7U , ALT2 } ,
    { 10U , 6U , ALT2 } ,
    { 10U , 8U , ALT2 } ,
    0U , 0U
};
static const CSIG_Config normalConfig =
{
    3000000UL , CSIG_MODE0 , 16U , CSIG_MSB_FIRST
};

enum
{
    WAIT_NORMAL,
    WAIT_TIMEOUT,
    WAIT_FAILURE,
    WAIT_SPURIOUS,
    WAIT_OVERRUN,
    WAIT_PARITY,
    WAIT_DATA_ERROR,
    WAIT_COMPLETED_AT_TIMEOUT
};

/*-------------------------------------------------------------------------------------------------
    ChipSelectCommand
-------------------------------------------------------------------------------------------------*/
static uint32 ChipSelectCommand( void )
{
    return portHardware[ 0x100U / 4U ];
}

/*-------------------------------------------------------------------------------------------------
    Register
-------------------------------------------------------------------------------------------------*/
static volatile uint8 *Register( uintptr address , uint8 width )
{
    uintptr offset;

    accesses++;
    assert( ( address % width ) == 0U );
    if ( address == 0xFFC01000UL )
    {
        assert( width == 2U );
        return ( volatile uint8 * )&interruptSelect;
    }
    if ( ( address >= 0xFFC10000UL )
         && ( address + width <= 0xFFC14C40UL ) )
    {
        if ( address == 0xFFC10100UL )
        {
            assert( width == 4U );
            chipSelectWrites++;
        }
        return ( volatile uint8 * )portHardware + address - 0xFFC10000UL;
    }
    assert( address >= 0xFFD88000UL && address + width <= 0xFFD89020UL );
    offset = address - 0xFFD88000UL;
    assert( ( ( width == 1U ) && ( ( offset == 0UL ) || ( offset == 0x1000UL ) ) )
            || ( ( width == 2U )
                 && ( ( offset == 0x14UL ) || ( offset == 0x1008UL )
                      || ( offset == 0x100CUL ) ) )
            || ( ( width == 4U )
                 && ( ( offset == 4UL ) || ( offset == 0x10UL )
                      || ( offset == 0x1010UL ) ) ) );
    if ( offset == 0UL )
    {
        if ( hardware.bytes[ 0 ] == 0U )
        {
            hardware.words[ 1 ] = 0x10UL;
        }
    }
    if ( offset == 0x1008UL )
    {
        assert( hardware.bytes[ 0 ] == 0xE1U && interruptDepth != 0UL );
        assert( ChipSelectCommand( ) == 0x00010000UL );
        transmitWrites++;
    }
    if ( offset == 0x100CUL )
    {
        assert( hardware.bytes[ 0 ] == 0xE1U );
        hardware.words[ 1 ] &= ~0x80UL;
    }
    return &hardware.bytes[ offset ];
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( *Register( address , 1U ) )
#define REG16( address ) ( *( volatile uint16 * )Register( address , 2U ) )
#define REG32( address ) ( *( volatile uint32 * )Register( address , 4U ) )
#undef CKSC_ICSIS_ACT
#undef CKSC_PPLLCLKS_ACT
#define CKSC_ICSIS_ACT csiClock
#define CKSC_PPLLCLKS_ACT pllClock
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/CSIG/CSIG.c"

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    interruptDepth++;
    return 0UL;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
    assert( interruptDepth != 0UL );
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
    return ( uint8 )( ( threadContext != 0U ) && ( interruptDepth == 0UL ) );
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

    assert( interruptDepth == 0UL );
    for ( i = 0U ; i < lockCount ; i++ )
    {
        if ( locks[ i ] == mutex )
        {
            return KERNEL_INVALID;
        }
    }
    assert( lockCount < 4U );
    locks[ lockCount++ ] = mutex;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( interruptDepth == 0UL && lockCount != 0U );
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
    assert( interruptDepth == 0UL );
    event->signaled = 0U;
    return resetFailure != 0U ? KERNEL_INVALID : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event *event )
{
    assert( interruptDepth != 0UL );
    assert( ChipSelectCommand( ) == 0x00010001UL );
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
    Interrupt
-------------------------------------------------------------------------------------------------*/
static void Interrupt( uint16 channel )
{
    assert( enabled[ channel ] != 0U && callbacks[ channel ] != NULL );
    callbacks[ channel ]( contexts[ channel ] );
    assert( interruptDepth == 0UL );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event *event , uint32 timeoutTicks )
{
    CSIG *device = waitingDevice;
    uint16 i;
    uint16 first;
    uint16 second;
    uint32 selects = chipSelectWrites;
    uint32 writes = transmitWrites;

    assert( event == &device->event && event->signaled == 0U );
    assert( interruptDepth == 0UL && lockCount == 1U && timeoutTicks == 11UL );
    assert( device->active != 0U && ChipSelectCommand( ) == 0x00010000UL );
    assert( CSIG_Transfer( device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_BUSY );
    if ( waitScenario == WAIT_TIMEOUT )
    {
        return KERNEL_TIMEOUT;
    }
    if ( waitScenario == WAIT_FAILURE )
    {
        return KERNEL_INVALID;
    }
    if ( waitScenario == WAIT_SPURIOUS )
    {
        return KERNEL_OK;
    }
    for ( i = 0U ; i < device->size ; i++ )
    {
        assert( device->index == i && chipSelectWrites == selects );
        assert( ( uint16 )hardware.words[ 0x1008U / 4U ] ==
                ( expectedTransmit[ i ] & device->dataMask ) );
        if ( ( i == 1U )
             && ( waitScenario >= WAIT_OVERRUN )
             && ( waitScenario <= WAIT_DATA_ERROR ) )
        {
            hardware.words[ 1 ] = waitScenario == WAIT_OVERRUN ? 0x11UL
                               : ( waitScenario == WAIT_PARITY ? 0x12UL : 0x18UL );
            Interrupt( waitScenario == WAIT_OVERRUN ? 57U : 28U );
            assert( device->active == 0U && ChipSelectCommand( ) == 0x00010001UL );
            return KERNEL_OK;
        }
        hardware.words[ 1 ] = 0x90UL;
        hardware.words[ 0x100CU / 4U ] = expectedTransmit[ i ] ^ 0xA55AU;
        first = ( i & 1U ) == 0U ? 27U : 28U;
        second = ( i & 1U ) == 0U ? 28U : 27U;
        Interrupt( first );
        assert( device->index == i && event->signaled == 0U );
        assert( chipSelectWrites == selects && ChipSelectCommand( ) == 0x00010000UL );
        Interrupt( second );
        assert( device->index == i + 1U );
    }
    assert( device->active == 0U && event->signaled != 0U );
    assert( chipSelectWrites == selects + 1UL && ChipSelectCommand( ) == 0x00010001UL );
    assert( transmitWrites == writes + device->size - 1U );
    assert( enabled[ 27 ] == 0U && enabled[ 28 ] == 0U && enabled[ 57 ] == 0U );
    return waitScenario == WAIT_COMPLETED_AT_TIMEOUT ? KERNEL_TIMEOUT : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    TestTransfer
-------------------------------------------------------------------------------------------------*/
static void TestTransfer( CSIG *device )
{
    uint16 data[ 4 ] = { 0x1234U , 0xABCDU , 0x5AA5U , 0xFFFFU };
    uint16 receivedData[ 4 ];
    uint16 snapshot[ 4 ];
    uint32 selects;
    uint32 signals;
    uint32 registerCount;
    uint32 expected;
    uint8 i;
    CSIG_Config config = normalConfig;

    waitingDevice = device;
    memcpy( expectedTransmit , data , sizeof( data ) );
    selects = chipSelectWrites;
    assert( CSIG_Transfer( device , data , receivedData , 4U , 11UL ) == CSIG_RESULT_OK );
    assert( chipSelectWrites == selects + 2UL );
    for ( i = 0U ; i < 4U ; i++ )
    {
        assert( receivedData[ i ] == ( uint16 )( data[ i ] ^ 0xA55AU ) );
    }
    assert( CSIG_Transfer( device , data , data , 4U , 11UL ) == CSIG_RESULT_OK );
    assert( data[ 0 ] == ( uint16 )( 0x1234U ^ 0xA55AU ) );
    for ( i = 0U ; i < 4U ; i++ )
    {
        expectedTransmit[ i ] = 0xFFFFU;
    }
    assert( CSIG_Transfer( device , NULL , receivedData , 4U , 11UL ) == CSIG_RESULT_OK );
    assert( receivedData[ 3 ] == 0x5AA5U );
    assert( CSIG_Transfer( device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_OK );
    selects = chipSelectWrites;
    registerCount = accesses;
    assert( CSIG_Transfer( device , NULL , NULL , 0U , 11UL ) == CSIG_RESULT_OK );
    assert( chipSelectWrites == selects && accesses == registerCount );

    for ( waitScenario = WAIT_TIMEOUT ; waitScenario <= WAIT_DATA_ERROR ; waitScenario++ )
    {
        expected = waitScenario == WAIT_TIMEOUT ? CSIG_RESULT_TIMEOUT
                 : ( waitScenario <= WAIT_SPURIOUS ? CSIG_RESULT_KERNEL_ERROR
                     : ( waitScenario == WAIT_OVERRUN ? CSIG_RESULT_OVERRUN
                         : ( waitScenario == WAIT_PARITY ? CSIG_RESULT_PARITY_ERROR
                             : CSIG_RESULT_DATA_ERROR ) ) );
        memset( receivedData , 0xCC , sizeof( receivedData ) );
        selects = chipSelectWrites;
        assert( CSIG_Transfer( device , NULL , receivedData , 4U , 11UL ) == expected );
        assert( chipSelectWrites == selects + 2UL && ChipSelectCommand( ) == 0x00010001UL );
        assert( hardware.bytes[ 0 ] == 0U && device->initialized == 0U );
        assert( device->active == 0U && device->receive == NULL && device->transmit == NULL );
        if ( waitScenario >= WAIT_OVERRUN )
        {
            assert( receivedData[ 0 ] == 0x5AA5U && receivedData[ 1 ] == 0xCCCCU );
        }
        memcpy( snapshot , receivedData , sizeof( snapshot ) );
        selects = chipSelectWrites;
        signals = signalCount;
        callbacks[ 27 ]( device );
        callbacks[ 28 ]( device );
        callbacks[ 57 ]( device );
        assert( memcmp( snapshot , receivedData , sizeof( snapshot ) ) == 0 );
        assert( chipSelectWrites == selects && signalCount == signals );
        assert( CSIG_Transfer( device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_INVALID );
        assert( CSIG_Initialize( device , &normalConfig ) == CSIG_RESULT_OK );
    }
    waitScenario = WAIT_COMPLETED_AT_TIMEOUT;
    assert( CSIG_Transfer( device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_OK );
    waitScenario = WAIT_NORMAL;
    resetFailure = 1U;
    selects = chipSelectWrites;
    assert( CSIG_Transfer( device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_KERNEL_ERROR );
    assert( chipSelectWrites == selects && ChipSelectCommand( ) == 0x00010001UL );
    resetFailure = 0U;
    assert( CSIG_Initialize( device , &normalConfig ) == CSIG_RESULT_OK );
    config.dataBits = 7U;
    config.bitOrder = CSIG_LSB_FIRST;
    assert( CSIG_Initialize( device , &config ) == CSIG_RESULT_OK );
    expectedTransmit[ 0 ] = 0xFFFFU;
    assert( CSIG_Transfer( device , NULL , receivedData , 1U , 11UL ) == CSIG_RESULT_OK );
    assert( receivedData[ 0 ] == 0x25U );
}

/*-------------------------------------------------------------------------------------------------
    TestConfiguration
-------------------------------------------------------------------------------------------------*/
static void TestConfiguration( CSIG *device )
{
    CSIG_Config config = normalConfig;
    uint8 mode;
    uint32 selects;

    for ( mode = 0U ; mode < 4U ; mode++ )
    {
        config.mode = ( CSIG_Mode )mode;
        config.dataBits = mode == 0U ? 16U : 8U;
        config.bitOrder = mode == 3U ? CSIG_LSB_FIRST : CSIG_MSB_FIRST;
        assert( CSIG_Initialize( device , &config ) == CSIG_RESULT_OK );
        assert( ( CSIG_CTL1 & 0x20000UL ) == ( mode < 2U ? 0x20000UL : 0UL ) );
        assert( ( CSIG_CTL1 & 0xFFFFUL ) == 4UL );
        assert( ( CSIG_CFG0 & 0x10000UL ) == ( ( mode & 1U ) == 0U ? 0x10000UL : 0UL ) );
        assert( ( CSIG_CFG0 & 0x40000UL ) == ( mode == 3U ? 0x40000UL : 0UL ) );
        assert( CSIG_CTL2 == 14U && device->clockHz == 2857142UL );
        assert( CSIG_BCTL0 == 0U );
    }
    config.clockHz = 10000000UL;
    assert( CSIG_Initialize( device , &config ) == CSIG_RESULT_OK );
    assert( device->clockHz == 10000000UL && CSIG_CTL2 == 4U );
    config.clockHz = 153UL;
    assert( CSIG_Initialize( device , &config ) == CSIG_RESULT_OK );
    assert( CSIG_CTL2 == 0xCFF5U );
    for ( mode = 0U ; mode < 3U ; mode++ )
    {
        config.clockHz = mode == 0U ? 0UL : ( mode == 1U ? 152UL : 10000001UL );
        selects = chipSelectWrites;
        assert( CSIG_Initialize( device , &config ) == CSIG_RESULT_INVALID );
        assert( chipSelectWrites == selects && device->initialized != 0U );
    }
    assert( CSIG_Initialize( device , &normalConfig ) == CSIG_RESULT_OK );
    assert( ( portHardware[ 0x4628U / 4U ] & 0xC0UL ) == 0xC0UL );
    assert( ( portHardware[ 0x400U / 4U ] & 1UL ) == 0UL );
    assert( ( portHardware[ 0x300U / 4U ] & 1UL ) == 0UL );
}

/*-------------------------------------------------------------------------------------------------
    TestOwnership
-------------------------------------------------------------------------------------------------*/
static void TestOwnership( CSIG *device )
{
    CSIG other;
    uint32 selects;
    uint8 i;
    const uint16 unrelated[ 5 ] = { 29U , 30U , 31U , 118U , 119U };

    CSIG_Constructor( &other , &testPins );
    assert( CSIG_Transfer( &other , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_INVALID );
    selects = chipSelectWrites;
    assert( CSIG_Initialize( &other , &normalConfig ) == CSIG_RESULT_BUSY );
    CSIG_Destructor( &other );
    assert( chipSelectWrites == selects && contexts[ 27 ] == device );
    for ( i = 0U ; i < 5U ; i++ )
    {
        callbacks[ unrelated[ i ] ] = CSIG_ErrorInterrupt;
        contexts[ unrelated[ i ] ] = &other;
        enabled[ unrelated[ i ] ] = 1U;
    }
    assert( CSIG_Initialize( device , &normalConfig ) == CSIG_RESULT_OK );
    CSIG_Destructor( device );
    assert( csigOwner == NULL && callbacks[ 27 ] == NULL && callbacks[ 57 ] == NULL );
    assert( hardware.bytes[ 0 ] == 0U && ChipSelectCommand( ) == 0x00010001UL );
    assert( ( portHardware[ 0x300U / 4U ] & 1UL ) == 1UL );
    assert( ( portHardware[ 0x328U / 4U ] & 0x1C0UL ) == 0x1C0UL );
    for ( i = 0U ; i < 5U ; i++ )
    {
        assert( contexts[ unrelated[ i ] ] == &other && enabled[ unrelated[ i ] ] == 1U );
        callbacks[ unrelated[ i ] ] = NULL;
        contexts[ unrelated[ i ] ] = NULL;
        enabled[ unrelated[ i ] ] = 0U;
    }
    assert( CSIG_Initialize( &other , &normalConfig ) == CSIG_RESULT_OK );
    CSIG_Destructor( &other );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    CSIG device;
    uint32 selects;
    uint8 i;
    const uint16 channels[ 3 ] = { 27U , 28U , 57U };

    CSIG_Constructor( &device , &testPins );
    assert( CSIG_Transfer( &device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_INVALID );
    csiClock = 3UL;
    assert( CSIG_Initialize( &device , &normalConfig ) == CSIG_RESULT_CLOCK_ERROR );
    csiClock = 1UL;
    pllClock = 2UL;
    assert( CSIG_Initialize( &device , &normalConfig ) == CSIG_RESULT_CLOCK_ERROR );
    pllClock = 3UL;
    for ( i = 0U ; i < 2U ; i++ )
    {
        interruptSelect = ( uint16 )( 4U << i );
        assert( CSIG_Initialize( &device , &normalConfig ) == CSIG_RESULT_ROUTING_ERROR );
        assert( interruptSelect == ( uint16 )( 4U << i ) );
    }
    interruptSelect = 0x1000U;
    for ( i = 0U ; i < 3U ; i++ )
    {
        callbacks[ channels[ i ] ] = CSIG_ErrorInterrupt;
        assert( CSIG_Initialize( &device , &normalConfig ) == CSIG_RESULT_BUSY );
        callbacks[ channels[ i ] ] = NULL;
        pending[ channels[ i ] ] = 1U;
    }
    hardware.bytes[ 0 ] = 0x80U;
    assert( CSIG_Initialize( &device , &normalConfig ) == CSIG_RESULT_BUSY );
    hardware.bytes[ 0 ] = 0U;
    assert( CSIG_Initialize( &device , &normalConfig ) == CSIG_RESULT_OK );
    assert( interruptSelect == 0x1000U && hardware.bytes[ 0 ] == 0xE1U );
    TestConfiguration( &device );
    TestTransfer( &device );
    threadContext = 0U;
    selects = chipSelectWrites;
    assert( CSIG_Transfer( &device , NULL , NULL , 1U , 11UL ) == CSIG_RESULT_INVALID );
    assert( chipSelectWrites == selects );
    threadContext = 1U;
    TestOwnership( &device );
    assert( lockCount == 0U && interruptDepth == 0UL && failCount == 0UL );
    puts( "csig_test passed" );
    return 0;
}
