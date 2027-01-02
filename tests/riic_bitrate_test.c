#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "ICU.h"
#include "Kernel.h"
#include "MCAL.h"
#include "RIIC.h"

static volatile uint8 riic0Registers[ 0x40U ];
static volatile uint8 riic1Registers[ 0x40U ];
static volatile uint32 portRegisters[ 0x4C40U / 4U ];
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
static void * contexts[ ICU_CHANNEL_MAX ];

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( * ( volatile uint8 * )( ( address ) < 0xFFCA0080UL ? \
    &riic0Registers[ ( address ) - 0xFFCA0000UL ] : \
    &riic1Registers[ ( address ) - 0xFFCA0080UL ] ) )
#define REG16( address ) ( *( volatile uint16 * )( ( volatile uint8 * )portRegisters + ( address ) - 0xFFC10000UL ) )
#define REG32( address ) portRegisters[ ( ( address ) - 0xFFC10000UL ) / 4U ]
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/RIIC/RIIC.c"
#include "../src/Kernel/Interrupt.c"

static RIIC riicDevice;
static RIIC riic0Device;
static RIIC invalidDevice;
static RIIC duplicateDevice;

#define riicState       riicDevice.state
#define riicResult      riicDevice.result
#define riicData        riicDevice.data
#define riicSize        riicDevice.size
#define riicIndex       riicDevice.index
#define riicAddress     riicDevice.address
#define riicOwned       riicDevice.owned
#define riicStopping    riicDevice.stopping
#define riicStopped     riicDevice.stopped
#define riicClockHz     riicDevice.clockHz
#define TEST_RIIC_CR1   RIIC_CR1( & riicDevice )
#define TEST_RIIC_CR2   RIIC_CR2( & riicDevice )
#define TEST_RIIC_MR1   RIIC_MR1( & riicDevice )
#define TEST_RIIC_IER   RIIC_IER( & riicDevice )
#define TEST_RIIC_SR2   RIIC_SR2( & riicDevice )
#define TEST_RIIC_BRL   RIIC_BRL( & riicDevice )
#define TEST_RIIC_BRH   RIIC_BRH( & riicDevice )
#define TEST_RIIC_DRT   RIIC_DRT( & riicDevice )
#define RIIC_TX_CHANNEL         240U
#define RIIC_EVENT_CHANNEL      241U
#define RIIC_END_CHANNEL        243U
#define PORT_TEST_REGISTER16( port, offset ) \
    REG16( 0xFFC10000UL + ( offset ) + ( ( uint32 )( port ) * 4UL ) )
#define PORT_TEST_REGISTER32( port, offset ) \
    REG32( 0xFFC10000UL + ( offset ) + ( ( uint32 )( port ) * 4UL ) )
#define TEST_PORT_PM      PORT_TEST_REGISTER16( 9U, 0x0300UL )
#define TEST_PORT_PMC     PORT_TEST_REGISTER16( 9U, 0x0400UL )
#define TEST_PORT_PPROTS  PORT_TEST_REGISTER32( 9U, 0x4B00UL )
#define PORT_PIN_MASK 0x0003U
#define RIIC0_CalculateBitRate RIIC_CalculateBitRate
#define RIIC0_Initialize( clockHz ) RIIC_Initialize( & riicDevice, ( clockHz ) )
#define RIIC0_Stop( ) RIIC_Stop( & riicDevice )
#define RIIC0_Wakeup( ) RIIC_Wakeup( & riicDevice )
#define RIIC0_Write( address, data, size ) \
    RIIC_Write( & riicDevice, ( address ), ( data ), ( size ) )

static uint32 mockPsw;
static uint8 scenario;
static uint8 signalCount;
static uint32 failCount;
static uint8 threadContext = 1U;
static uint8 schedulerRunning = 1U;
static uint8 interruptEnabled[ ICU_CHANNEL_MAX ];
static uint8 finishOnSleep;
static uint32 stopWaits;
static uint8 icuApiFailure;
static uint8 expectedData[ 2 ] = { 0x12U, 0x34U };
static uint8 portLocked;
static uint8 riicLocked;
static uint8 transferLocked[ 2 ];
static uint8 simulateTransferWait;
static uint8 transferWaits;

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    assert( mockPsw == 0U );
    if ( mutex == &portMutex )
    {
        assert( portLocked == 0U );
        portLocked = 1U;
    }
    else if ( mutex == &riicDevice.transferMutex || mutex == &riic0Device.transferMutex )
    {
        uint8 index = mutex == &riicDevice.transferMutex ? 0U : 1U;
        if ( transferLocked[ index ] != 0U )
        {
            if ( simulateTransferWait == 0U )
            {
                return KERNEL_INVALID;
            }
            assert( index == 0U && riicOwned != 0U );
            simulateTransferWait = 0U;
            transferWaits++;
            riicOwned = 0U;
            transferLocked[ index ] = 0U;
        }
        transferLocked[ index ] = 1U;
    }
    else
    {
        assert( mutex == &riicMutex && riicLocked == 0U );
        riicLocked = 1U;
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    assert( mockPsw == 0U );
    if ( mutex == &portMutex )
    {
        assert( portLocked != 0U );
        portLocked = 0U;
    }
    else if ( mutex == &riicDevice.transferMutex || mutex == &riic0Device.transferMutex )
    {
        uint8 index = mutex == &riicDevice.transferMutex ? 0U : 1U;
        assert( transferLocked[ index ] != 0U );
        transferLocked[ index ] = 0U;
    }
    else
    {
        assert( mutex == &riicMutex && riicLocked != 0U );
        riicLocked = 0U;
    }
    return KERNEL_OK;
}

uint8 Kernel_IsThreadContext( void )
{
    return ( uint8 )( threadContext != 0U && ( mockPsw & 0x20U ) == 0U );
}

uint8 Kernel_IsRunning( void )
{
    return schedulerRunning;
}

uint32 Kernel_ArchDisable( void )
{
    uint32 previous = mockPsw;
    mockPsw = 0x20U;
    return previous;
}

void Kernel_ArchRestore( uint32 psw )
{
    mockPsw = psw;
}

void Kernel_EventInit( Kernel_Event * event )
{
    event->waiters.base.head = NULL;
    event->waiters.base.tail = NULL;
    event->signaled = 0U;
}

uint32 Kernel_EventReset( Kernel_Event * event )
{
    event->signaled = 0U;
    return KERNEL_OK;
}

uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    signalCount ++;
    event->signaled = 1U;
    return KERNEL_OK;
}

void Kernel_Fail( void )
{
    failCount ++;
}

uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 1U && mockPsw == 0U );
    assert( riicStopping != 0U && riicOwned != 0U );
    assert( RIIC_Write( & riicDevice, 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    stopWaits ++;
    if ( finishOnSleep != 0U )
    {
        riicOwned = 0U;
    }
    return finishOnSleep != 0U ? KERNEL_OK : KERNEL_INVALID;
}

uint32 ICU_SetCallback( uint16 channel, ICU_CCALLBACK callback, void * context )
{
    callbacks[ channel ] = callback;
    contexts[ channel ] = context;
    return icuApiFailure != 0U ? ICU_RESULT_INVALID : ICU_RESULT_OK;
}

void * ICU_GetContext( uint16 channel )
{
    return channel < ICU_CHANNEL_MAX ? contexts[ channel ] : NULL;
}

static void RaiseInterrupt( uint16 channel )
{
    callbacks[ channel ]( contexts[ channel ] );
}

uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel == RIIC_TX_CHANNEL || channel == 76U );
    return icuApiFailure != 0U ? ICU_RESULT_INVALID : ICU_RESULT_OK;
}

uint32 ICU_Enable( uint16 channel )
{
    assert( callbacks[ channel ] != NULL );
    interruptEnabled[ channel ] = 1U;
    return icuApiFailure != 0U ? ICU_RESULT_INVALID : ICU_RESULT_OK;
}

uint32 ICU_Disable( uint16 channel )
{
    assert( channel == RIIC_TX_CHANNEL || channel == RIIC_EVENT_CHANNEL ||
            channel == RIIC_END_CHANNEL || channel == 76U || channel == 77U ||
            channel == 79U );
    interruptEnabled[ channel ] = 0U;
    return icuApiFailure != 0U ? ICU_RESULT_INVALID : ICU_RESULT_OK;
}

uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeout )
{
    assert( timeout != 0U );
    assert( mockPsw == 0U );
    if ( event == & riic0Device.event )
    {
        assert( riicDevice.state == RIIC_IDLE );
        RIIC_SR2( & riic0Device ) = SR2_TDRE;
        RaiseInterrupt( 76U );
        assert( RIIC_DRT( & riic0Device ) == 0x4EU );
        RIIC_SR2( & riic0Device ) = SR2_TDRE;
        RaiseInterrupt( 76U );
        assert( RIIC_DRT( & riic0Device ) == expectedData[ 0 ] );
        RIIC_SR2( & riic0Device ) = SR2_TEND;
        RaiseInterrupt( 79U );
        assert( riic0Device.state == RIIC_WAIT_STOP && riicDevice.state == RIIC_IDLE );
        RIIC_SR2( & riic0Device ) = SR2_STOP;
        RaiseInterrupt( 77U );
        assert( event->signaled != 0U );
        return KERNEL_OK;
    }
    assert( event == & riicDevice.event );
    if ( scenario == 5U )
    {
        return KERNEL_TIMEOUT;
    }
    if ( scenario == 6U )
    {
        assert( riicState == RIIC_WAIT_BUS );
        TEST_RIIC_CR2 = 0U;
        TEST_RIIC_SR2 = SR2_STOP;
        RaiseInterrupt( RIIC_EVENT_CHANNEL );
        assert( riicState == RIIC_SEND_ADDRESS );
    }
    assert( RIIC_Write( & riicDevice, 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    TEST_RIIC_SR2 = SR2_TDRE;
    RaiseInterrupt( RIIC_TX_CHANNEL );
    assert( TEST_RIIC_DRT == 0x4EU );
    if ( scenario == 1U )
    {
        TEST_RIIC_SR2 = SR2_NACKF;
        RaiseInterrupt( RIIC_EVENT_CHANNEL );
        assert( riicState == RIIC_WAIT_STOP );
        assert( ( TEST_RIIC_SR2 & SR2_NACKF ) != 0U );
    }
    else if ( scenario == 2U )
    {
        TEST_RIIC_SR2 = SR2_AL;
        RaiseInterrupt( RIIC_EVENT_CHANNEL );
        assert( event->signaled != 0U );
        return KERNEL_OK;
    }
    else if ( scenario == 3U )
    {
        TEST_RIIC_SR2 = SR2_TMOF;
        RaiseInterrupt( RIIC_EVENT_CHANNEL );
        assert( event->signaled != 0U );
        return KERNEL_OK;
    }
    else
    {
        if ( riicSize != 0U )
        {
            TEST_RIIC_SR2 = SR2_TDRE;
            RaiseInterrupt( RIIC_TX_CHANNEL );
            assert( TEST_RIIC_DRT == expectedData[ 0 ] );
        }
        if ( riicSize > 1U )
        {
            TEST_RIIC_SR2 = SR2_TDRE;
            RaiseInterrupt( RIIC_TX_CHANNEL );
            assert( TEST_RIIC_DRT == expectedData[ 1 ] );
        }
        assert( riicState == RIIC_WAIT_END );
        TEST_RIIC_SR2 = SR2_TEND | ( scenario == 8U ? SR2_NACKF : 0U );
        RaiseInterrupt( RIIC_END_CHANNEL );
        if ( scenario == 8U )
        {
            assert( riicState == RIIC_WAIT_END && ( TEST_RIIC_IER & IER_TEIE ) == 0U );
            RaiseInterrupt( RIIC_EVENT_CHANNEL );
        }
        assert( riicState == RIIC_WAIT_STOP );
        if ( scenario == 4U )
        {
            TEST_RIIC_SR2 = SR2_NACKF;
            RaiseInterrupt( RIIC_EVENT_CHANNEL );
            assert( riicResult == RIIC_RESULT_NACK );
        }
    }
    TEST_RIIC_SR2 = SR2_STOP;
    RaiseInterrupt( RIIC_EVENT_CHANNEL );
    assert( event->signaled != 0U );
    return scenario == 7U ? KERNEL_TIMEOUT : KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    uint32 cks;
    uint32 br;
    uint8 originalBrh0;
    uint8 originalBrl1;

    RIIC_Constructor( & riicDevice, UNIT1 );
    RIIC_Constructor( & riic0Device, UNIT0 );
    RIIC_Constructor( & invalidDevice, 0xFFU );
    RIIC_Constructor( & duplicateDevice, UNIT1 );
    originalBrh0 = RIIC_BRH( &riic0Device );
    originalBrl1 = RIIC_BRL( &riicDevice );
    RIIC_BRL( &riic0Device ) = 0x12U;
    RIIC_BRH( &riicDevice ) = 0x34U;
    assert( riic0Registers[ 0x34U ] == 0x12U && riic1Registers[ 0x34U ] == originalBrl1 );
    assert( riic1Registers[ 0x38U ] == 0x34U && riic0Registers[ 0x38U ] == originalBrh0 );
    assert( RIIC_Initialize( & invalidDevice, 400000UL ) == RIIC_RESULT_INVALID );
    assert( RIIC_Stop( & invalidDevice ) == RIIC_RESULT_INVALID );
    assert( RIIC_Wakeup( & riicDevice ) == RIIC_RESULT_INVALID );
    assert( RIIC_Write( & invalidDevice, 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( RIIC_Initialize( & riicDevice, 0UL ) == RIIC_RESULT_INVALID );

    RIIC0_CalculateBitRate( 555556UL, & cks, & br );
    assert( cks == 1UL && br == 15UL );
    assert( ( RIIC_INTERNAL_CLOCK_HZ >> cks ) == 20000000UL );
    assert( 2UL * ( br + 3UL ) == 36UL );

    RIIC0_CalculateBitRate( 100000UL, & cks, & br );
    assert( cks == 3UL && br == 22UL );

    RIIC0_CalculateBitRate( 1000000UL, & cks, & br );
    assert( cks == 0UL && br == 16UL );

    RIIC0_CalculateBitRate( 555000UL, & cks, & br );
    assert( cks == 1UL && br == 16UL );

    icuApiFailure = 1U;
    assert( RIIC_Initialize( & riic0Device, 400000UL ) == RIIC_RESULT_OK );
    icuApiFailure = 0U;
    assert( callbacks[ 76U ] != NULL && callbacks[ 77U ] != NULL &&
            callbacks[ 79U ] != NULL );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x0400UL ) & 0x1800U ) == 0x1800U );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x0300UL ) & 0x1800U ) == 0U );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x0500UL ) & 0x1800U ) == 0U );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x0600UL ) & 0x1800U ) == 0U );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x4000UL ) & 0x1800U ) == 0x1800U );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x4100UL ) & 0x1800U ) == 0x1800U );
    assert( ( PORT_TEST_REGISTER16( 0U, 0x4300UL ) & 0x1800U ) == 0x1800U );
    assert( ( PORT_TEST_REGISTER32( 0U, 0x4500UL ) & 0x1800U ) == 0x1800U );
    assert( RIIC_Initialize( & riicDevice, 0UL ) == RIIC_RESULT_INVALID );
    PORT_TEST_REGISTER16( 9U, 0x4400UL ) = 1U;
    assert( RIIC_Initialize( & duplicateDevice, 400000UL ) == RIIC_RESULT_INVALID );
    assert( contexts[ RIIC_TX_CHANNEL ] == &riicDevice );
    PORT_TEST_REGISTER16( 9U, 0x4400UL ) = 0U;
    assert( RIIC_Initialize( & riicDevice, 400000UL ) == RIIC_RESULT_OK );
    assert( RIIC_Initialize( & duplicateDevice, 400000UL ) == RIIC_RESULT_INVALID );
    assert( contexts[ RIIC_TX_CHANNEL ] == & riicDevice &&
            contexts[ 76U ] == & riic0Device );
    failCount = 0U;
    RIIC_Constructor( & riicDevice, UNIT1 );
    assert( failCount == 1U );
    assert( callbacks[ 240U ] != NULL && callbacks[ 241U ] != NULL &&
            callbacks[ 243U ] != NULL );
    assert( ( TEST_PORT_PMC & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_TEST_REGISTER16( 9U, 0x0600UL ) & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_TEST_REGISTER16( 9U, 0x0A00UL ) & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_TEST_REGISTER16( 9U, 0x4000UL ) & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_TEST_REGISTER16( 9U, 0x4100UL ) & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_TEST_REGISTER16( 9U, 0x4300UL ) & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_TEST_REGISTER32( 9U, 0x4500UL ) & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( RIIC_CR1( & riic0Device ) == ( CR1_ICE | CR1_SOWP ) );
    assert( RIIC_CR1( & riicDevice ) == ( CR1_ICE | CR1_SOWP ) );
    RIIC_CR2( & riic0Device ) = CR2_BBSY;
    assert( RIIC_CR2( & riic0Device ) == CR2_BBSY &&
            RIIC_CR2( & riicDevice ) == 0U );
    RIIC_CR2( & riic0Device ) = 0U;
    assert( RIIC_Write( & riic0Device, 0x27U, expectedData, 1U ) == RIIC_RESULT_OK );
    assert( riic0Device.result == RIIC_RESULT_OK &&
            riicDevice.result == RIIC_RESULT_INVALID );
    assert( RIIC_Initialize( & riicDevice, 400000UL ) == RIIC_RESULT_OK );
    assert( RIIC0_Wakeup( ) == RIIC_RESULT_INVALID );
    threadContext = 0U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    threadContext = 1U;
    mockPsw = 0x20U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    mockPsw = 0U;
    TEST_RIIC_CR2 = CR2_BBSY;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    assert( riicStopping == 0U );
    TEST_RIIC_CR2 = 0U;
    riicOwned = 1U;
    finishOnSleep = 0U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    assert( riicStopping == 0U );
    finishOnSleep = 1U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_OK );
    assert( stopWaits == 2U && riicOwned == 0U && riicStopped != 0U );
    assert( ( TEST_RIIC_CR1 & ( CR1_ICE | CR1_IICRST ) ) == CR1_IICRST );
    assert( ( TEST_PORT_PM & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( TEST_PORT_PMC & PORT_PIN_MASK ) == 0U );
    assert( interruptEnabled[ RIIC_TX_CHANNEL ] == 0U &&
            interruptEnabled[ RIIC_EVENT_CHANNEL ] == 0U &&
            interruptEnabled[ RIIC_END_CHANNEL ] == 0U );
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    assert( RIIC0_Initialize( 100000UL ) == RIIC_RESULT_INVALID );
    assert( riicStopped != 0U && riicClockHz == 400000UL );
    PORT_TEST_REGISTER16( 9U, 0x4400UL ) = 1U;
    assert( RIIC0_Wakeup( ) == RIIC_RESULT_OK );
    assert( riicStopped == 0U );
    PORT_TEST_REGISTER16( 9U, 0x4400UL ) = 0U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_OK );
    TEST_PORT_PPROTS = 1U;
    assert( RIIC0_Wakeup( ) == RIIC_RESULT_OK );
    assert( riicStopped == 0U );
    TEST_PORT_PPROTS = 0U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_OK );
    assert( RIIC0_Wakeup( ) == RIIC_RESULT_OK );
    assert( riicStopped == 0U );
    assert( TEST_RIIC_CR1 == ( CR1_ICE | CR1_SOWP ) );
    assert( ( TEST_PORT_PMC & PORT_PIN_MASK ) == PORT_PIN_MASK &&
            ( TEST_PORT_PM & PORT_PIN_MASK ) == 0U );
    assert( interruptEnabled[ RIIC_TX_CHANNEL ] != 0U &&
            interruptEnabled[ RIIC_EVENT_CHANNEL ] != 0U &&
            interruptEnabled[ RIIC_END_CHANNEL ] != 0U );
    RIIC0_CalculateBitRate( 400000UL, & cks, & br );
    assert( TEST_RIIC_MR1 == ( MR1_DEFAULT | ( cks << 4U ) ) &&
            TEST_RIIC_BRL == br && TEST_RIIC_BRH == br );
    assert( RIIC0_Write( 0x80U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    threadContext = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( TEST_RIIC_IER == 0U && riicOwned == 0U );
    threadContext = 1U;
    mockPsw = 0x20U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( TEST_RIIC_IER == 0U && riicOwned == 0U );
    mockPsw = 0U;
    scenario = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 2U ) == RIIC_RESULT_OK );
    assert( RIIC0_Write( 0x27U, NULL, 0U ) == RIIC_RESULT_OK );
    scenario = 1U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_NACK );
    scenario = 2U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_ARBITRATION_LOST );
    scenario = 4U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_NACK );
    scenario = 8U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_NACK );
    scenario = 7U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_OK );
    scenario = 6U;
    TEST_RIIC_CR2 = CR2_BBSY;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_OK );
    scenario = 5U;
    TEST_RIIC_CR2 = CR2_BBSY;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    TEST_RIIC_CR2 = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    assert( ( TEST_RIIC_CR1 & CR1_IICRST ) != 0U );
    assert( RIIC0_Initialize( 400000UL ) == RIIC_RESULT_OK );
    scenario = 3U;
    TEST_RIIC_CR2 = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    assert( signalCount == 10U );
    assert( failCount != 0U );
    assert( RIIC0_Initialize( 400000UL ) == RIIC_RESULT_OK );
    scenario = 0U;
    TEST_RIIC_CR2 = 0U;
    riicOwned = 1U;
    transferLocked[ 0 ] = 1U;
    simulateTransferWait = 1U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_OK );
    assert( transferWaits == 1U && riicOwned == 0U && transferLocked[ 0 ] == 0U );
    return 0;
}
