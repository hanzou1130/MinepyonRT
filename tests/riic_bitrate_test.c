#include <assert.h>
#include <stddef.h>
#include "type.h"
#include "ICU.h"
#include "Kernel.h"

static volatile uint8 registers[ 0x40U ];
static volatile uint32 portRegisters[ 0x4C40U / 4U ];
static ICU_Callback callbacks[ ICU_CHANNEL_MAX ];

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) registers[ ( address ) - 0xFFCA0080UL ]
#define REG16( address ) ( *( volatile uint16 * )( ( volatile uint8 * )portRegisters + ( address ) - 0xFFC10000UL ) )
#define REG32( address ) portRegisters[ ( ( address ) - 0xFFC10000UL ) / 4U ]
#include "../src/MCAL/RIIC/RIIC.c"

static uint32 mockPsw;
static uint8 scenario;
static uint8 signalCount;
static uint32 failCount;
static uint8 threadContext = 1U;
static uint8 interruptEnabled[ ICU_CHANNEL_MAX ];
static uint8 finishOnSleep;
static uint32 stopWaits;
static uint8 expectedData[ 2 ] = { 0x12U, 0x34U };

uint8 Kernel_IsThreadContext( void )
{
    return ( uint8 )( threadContext != 0U && ( mockPsw & 0x20U ) == 0U );
}

uint32 Kernel_ArchLock( void )
{
    uint32 previous = mockPsw;
    mockPsw = 0x20U;
    return previous;
}

void Kernel_ArchUnlock( uint32 psw )
{
    mockPsw = psw;
}

void Kernel_EventInit( Kernel_Event * event )
{
    event->waitersHead = NULL;
    event->waitersTail = NULL;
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

void KernelFail( void )
{
    failCount ++;
}

uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 1U && mockPsw == 0U );
    assert( riicStopping != 0U && riicOwned != 0U );
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    stopWaits ++;
    if ( finishOnSleep != 0U )
    {
        riicOwned = 0U;
    }
    return finishOnSleep != 0U ? KERNEL_OK : KERNEL_INVALID;
}

ICU_Result ICU_SetCallback( uint16 channel, ICU_Callback callback )
{
    callbacks[ channel ] = callback;
    return ICU_RESULT_OK;
}

ICU_Result ICU_ClrRF( uint16 channel )
{
    assert( channel == RIIC_TX_CHANNEL );
    return ICU_RESULT_OK;
}

ICU_Result ICU_Enable( uint16 channel )
{
    assert( callbacks[ channel ] != NULL );
    interruptEnabled[ channel ] = 1U;
    return ICU_RESULT_OK;
}

ICU_Result ICU_Disable( uint16 channel )
{
    assert( channel == RIIC_TX_CHANNEL || channel == RIIC_EVENT_CHANNEL ||
            channel == RIIC_END_CHANNEL );
    interruptEnabled[ channel ] = 0U;
    return ICU_RESULT_OK;
}

uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeout )
{
    assert( timeout != 0U );
    assert( mockPsw == 0U );
    if ( scenario == 5U )
    {
        return KERNEL_TIMEOUT;
    }
    if ( scenario == 6U )
    {
        assert( riicState == RIIC_WAIT_BUS );
        RIIC_CR2 = 0U;
        RIIC_SR2 = SR2_STOP;
        callbacks[ RIIC_EVENT_CHANNEL ]( );
        assert( riicState == RIIC_SEND_ADDRESS );
    }
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    RIIC_SR2 = SR2_TDRE;
    callbacks[ RIIC_TX_CHANNEL ]( );
    assert( RIIC_DRT == 0x4EU );
    if ( scenario == 1U )
    {
        RIIC_SR2 = SR2_NACKF;
        callbacks[ RIIC_EVENT_CHANNEL ]( );
        assert( riicState == RIIC_WAIT_STOP );
        assert( ( RIIC_SR2 & SR2_NACKF ) != 0U );
    }
    else if ( scenario == 2U )
    {
        RIIC_SR2 = SR2_AL;
        callbacks[ RIIC_EVENT_CHANNEL ]( );
        assert( event->signaled != 0U );
        return KERNEL_OK;
    }
    else if ( scenario == 3U )
    {
        RIIC_SR2 = SR2_TMOF;
        callbacks[ RIIC_EVENT_CHANNEL ]( );
        assert( event->signaled != 0U );
        return KERNEL_OK;
    }
    else
    {
        if ( riicSize != 0U )
        {
            RIIC_SR2 = SR2_TDRE;
            callbacks[ RIIC_TX_CHANNEL ]( );
            assert( RIIC_DRT == expectedData[ 0 ] );
        }
        if ( riicSize > 1U )
        {
            RIIC_SR2 = SR2_TDRE;
            callbacks[ RIIC_TX_CHANNEL ]( );
            assert( RIIC_DRT == expectedData[ 1 ] );
        }
        assert( riicState == RIIC_WAIT_END );
        RIIC_SR2 = SR2_TEND | ( scenario == 8U ? SR2_NACKF : 0U );
        callbacks[ RIIC_END_CHANNEL ]( );
        if ( scenario == 8U )
        {
            assert( riicState == RIIC_WAIT_END && ( RIIC_IER & IER_TEIE ) == 0U );
            callbacks[ RIIC_EVENT_CHANNEL ]( );
        }
        assert( riicState == RIIC_WAIT_STOP );
        if ( scenario == 4U )
        {
            RIIC_SR2 = SR2_NACKF;
            callbacks[ RIIC_EVENT_CHANNEL ]( );
            assert( riicResult == RIIC_RESULT_NACK );
        }
    }
    RIIC_SR2 = SR2_STOP;
    callbacks[ RIIC_EVENT_CHANNEL ]( );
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

    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    assert( RIIC0_Resume( ) == RIIC_RESULT_INVALID );
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    RIIC0_Initialize( 0U );
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    RIIC0_Initialize( 400000UL );
    assert( callbacks[ 240U ] != NULL && callbacks[ 241U ] != NULL && callbacks[ 243U ] != NULL );
    assert( RIIC0_Resume( ) == RIIC_RESULT_INVALID );
    threadContext = 0U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    threadContext = 1U;
    mockPsw = 0x20U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    mockPsw = 0U;
    RIIC_CR2 = CR2_BBSY;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    assert( riicInitialized != 0U && riicStopping == 0U );
    RIIC_CR2 = 0U;
    riicOwned = 1U;
    finishOnSleep = 0U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    assert( riicStopping == 0U && riicInitialized != 0U );
    finishOnSleep = 1U;
    assert( RIIC0_Stop( ) == RIIC_RESULT_OK );
    assert( stopWaits == 2U && riicOwned == 0U && riicStopped != 0U );
    assert( ( RIIC_CR1 & ( CR1_ICE | CR1_IICRST ) ) == CR1_IICRST );
    assert( ( PORT_PM & PORT_PIN_MASK ) == PORT_PIN_MASK );
    assert( ( PORT_PMC & PORT_PIN_MASK ) == 0U );
    assert( interruptEnabled[ RIIC_TX_CHANNEL ] == 0U &&
            interruptEnabled[ RIIC_EVENT_CHANNEL ] == 0U &&
            interruptEnabled[ RIIC_END_CHANNEL ] == 0U );
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( RIIC0_Stop( ) == RIIC_RESULT_INVALID );
    RIIC0_Initialize( 100000UL );
    assert( riicStopped != 0U && riicClockHz == 400000UL );
    PORT_PPROTS = 1U;
    assert( RIIC0_Resume( ) == RIIC_RESULT_INVALID );
    assert( riicStopped != 0U && riicInitialized == 0U &&
            ( PORT_PMC & PORT_PIN_MASK ) == 0U );
    PORT_PPROTS = 0U;
    assert( RIIC0_Resume( ) == RIIC_RESULT_OK );
    assert( riicStopped == 0U && riicInitialized != 0U );
    assert( RIIC_CR1 == ( CR1_ICE | CR1_SOWP ) );
    assert( ( PORT_PMC & PORT_PIN_MASK ) == PORT_PIN_MASK &&
            ( PORT_PM & PORT_PIN_MASK ) == 0U );
    assert( interruptEnabled[ RIIC_TX_CHANNEL ] != 0U &&
            interruptEnabled[ RIIC_EVENT_CHANNEL ] != 0U &&
            interruptEnabled[ RIIC_END_CHANNEL ] != 0U );
    RIIC0_CalculateBitRate( 400000UL, & cks, & br );
    assert( RIIC_MR1 == ( MR1_DEFAULT | ( cks << 4U ) ) &&
            RIIC_BRL == br && RIIC_BRH == br );
    assert( RIIC0_Write( 0x80U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( RIIC0_Write( 0x27U, NULL, 1U ) == RIIC_RESULT_INVALID );
    threadContext = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( RIIC_IER == 0U && riicOwned == 0U );
    threadContext = 1U;
    mockPsw = 0x20U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( RIIC_IER == 0U && riicOwned == 0U );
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
    RIIC_CR2 = CR2_BBSY;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_OK );
    scenario = 5U;
    RIIC_CR2 = CR2_BBSY;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    assert( riicInitialized != 0U );
    RIIC_CR2 = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    assert( riicInitialized == 0U && ( RIIC_CR1 & CR1_IICRST ) != 0U );
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    RIIC0_Initialize( 400000UL );
    scenario = 3U;
    RIIC_CR2 = 0U;
    assert( RIIC0_Write( 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    assert( riicInitialized == 0U );
    assert( signalCount == 9U );
    assert( failCount != 0U );
    return 0;
}
