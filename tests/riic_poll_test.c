#define main riic_bitrate_legacy_main
#include "riic_bitrate_test.c"
#undef main

int main( void )
{
    schedulerRunning = 0U;
    riicDevice.registers = ( volatile uint8 * )( uintptr )0xFFCA0080UL;
    riicDevice.transmitChannel = RIIC_TX_CHANNEL;
    contexts[ RIIC_TX_CHANNEL ] = &riicDevice;
    riicDevice.polling = 1U;
    riicDevice.address = 0x27U;
    riicDevice.data = expectedData;
    riicDevice.size = 1U;
    riicDevice.result = RIIC_RESULT_OK;

    RIIC_Start( &riicDevice );
    assert( TEST_RIIC_IER == 0U && riicState == RIIC_SEND_ADDRESS );
    TEST_RIIC_SR2 = SR2_TDRE;
    RIIC_PollStep( &riicDevice );
    assert( TEST_RIIC_DRT == 0x4EU && riicState == RIIC_SEND_DATA );
    TEST_RIIC_SR2 = SR2_TDRE;
    RIIC_PollStep( &riicDevice );
    assert( TEST_RIIC_DRT == expectedData[ 0 ] && riicState == RIIC_WAIT_END );
    TEST_RIIC_SR2 = SR2_TEND;
    RIIC_PollStep( &riicDevice );
    assert( riicState == RIIC_WAIT_STOP && ( TEST_RIIC_CR2 & CR2_SP ) != 0U );
    TEST_RIIC_SR2 = SR2_STOP;
    RIIC_PollStep( &riicDevice );
    assert( riicState == RIIC_IDLE && riicResult == RIIC_RESULT_OK && signalCount == 0U );

    riicState = RIIC_SEND_DATA;
    riicResult = RIIC_RESULT_OK;
    TEST_RIIC_SR2 = SR2_NACKF;
    RIIC_PollStep( &riicDevice );
    assert( riicState == RIIC_WAIT_STOP && riicResult == RIIC_RESULT_NACK );
    TEST_RIIC_SR2 = SR2_STOP;
    RIIC_PollStep( &riicDevice );
    assert( riicState == RIIC_IDLE && riicResult == RIIC_RESULT_NACK );

    riicState = RIIC_SEND_ADDRESS;
    TEST_RIIC_SR2 = SR2_AL;
    RIIC_PollStep( &riicDevice );
    assert( riicState == RIIC_IDLE && riicResult == RIIC_RESULT_ARBITRATION_LOST );

    riicState = RIIC_WAIT_END;
    TEST_RIIC_SR2 = 0U;
    RIIC_PollTransfer( &riicDevice );
    assert( riicResult == RIIC_RESULT_TIMEOUT && ( TEST_RIIC_CR1 & CR1_IICRST ) != 0U );

    TEST_RIIC_CR1 = CR1_ICE | CR1_SOWP;
    TEST_RIIC_CR2 = CR2_BBSY;
    riicDevice.polling = 0U;
    assert( RIIC_Write( &riicDevice, 0x27U, expectedData, 1U ) == RIIC_RESULT_TIMEOUT );
    assert( riicOwned == 0U && riicDevice.polling == 0U && riicLocked == 0U );
    assert( transferLocked[ 0 ] == 0U && signalCount == 0U );
    assert( TEST_RIIC_CR1 == ( CR1_ICE | CR1_SOWP ) );

    schedulerRunning = 1U;
    threadContext = 0U;
    assert( RIIC_Write( &riicDevice, 0x27U, expectedData, 1U ) == RIIC_RESULT_INVALID );
    assert( riicOwned == 0U && transferLocked[ 0 ] == 0U );
    return 0;
}
