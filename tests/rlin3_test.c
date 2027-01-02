#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "type.h"
#include "Debug.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "RLIN3.h"
#include "VDI.h"

static volatile uint16 portRegisters[ 0x4430U / 2U ];
static volatile uint32 portRegisters32[ 0x4C30U / 4U ];
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
/*-------------------------------------------------------------------------------------------------
    WriteByte
-------------------------------------------------------------------------------------------------*/
static void WriteByte( void * context, uint8 byte );

#undef REG16
#undef REG32
#define REG16( address ) ( portRegisters[ ( ( address ) - 0xFFC10000UL ) / 2U ] )
#define REG32( address ) ( portRegisters32[ ( ( address ) - 0xFFC10000UL ) / 4U ] )
#define RLIN3_WRITE_BYTE( device, byte ) WriteByte( device, byte )
#include "../src/MCAL/PORT/PORT.c"
#include "../src/MCAL/RLIN3/RLIN3.c"
#include "../src/VDI/VDI.c"
#include "../src/Kernel/Debug/Debug.c"
#include "../src/Kernel/Interrupt.c"

static char transmitted[ 16 ];
static unsigned int transmittedCount;
static int completeTransfer;
static int serialLocked;
static int receiveLocked;
static int portLocked;
static unsigned int serialLocks;
static unsigned int serialUnlocks;
static const char * pendingInput;
static uint32 mockPsw;
static unsigned int failCount;
static int testFullDuplex;
static int injectDuringTransmit;
static int suspendDuringReceive;
static int resumeDuringReceive;

/*-------------------------------------------------------------------------------------------------
    FeedInput
-------------------------------------------------------------------------------------------------*/
static void FeedInput( const char * input )
{
    while ( * input != '\0' )
    {
        * RLIN3_Reg8( receiveDevice, RLIN3_REG_LURDR ) = ( uint8 )* input ++;
        RLIN3_ReceiveInterrupt( NULL );
    }
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex * mutex )
{
    assert( mockPsw == 0U );
    if ( mutex == &portMutex )
    {
        assert( portLocked == 0 );
        portLocked = 1;
        return KERNEL_OK;
    }
    if ( mutex == & receiveMutex )
    {
        assert( receiveLocked == 0 );
        receiveLocked = 1;
        return KERNEL_OK;
    }
    assert( mutex == &serialMutex && serialLocked == 0 );
    serialLocked = 1;
    serialLocks ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex * mutex )
{
    assert( mockPsw == 0U );
    if ( mutex == &portMutex )
    {
        assert( portLocked != 0 );
        portLocked = 0;
        return KERNEL_OK;
    }
    if ( mutex == & receiveMutex )
    {
        assert( receiveLocked != 0 );
        receiveLocked = 0;
        return KERNEL_OK;
    }
    assert( mutex == & serialMutex && serialLocked != 0 );
    serialLocked = 0;
    serialUnlocks ++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel, ICU_CCALLBACK callback, void * context )
{
    assert( context != NULL );
    assert( channel == RLIN3_TX_CHANNEL || channel == RLIN3_RX_CHANNEL ||
            channel == RLIN3_STATUS_CHANNEL );
    assert( callback != NULL );
    callbacks[ channel ] = callback;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Enable( uint16 channel )
{
    assert( channel == RLIN3_TX_CHANNEL || channel == RLIN3_RX_CHANNEL ||
            channel == RLIN3_STATUS_CHANNEL );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel == RLIN3_TX_CHANNEL || channel == RLIN3_RX_CHANNEL ||
            channel == RLIN3_STATUS_CHANNEL );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel == RLIN3_TX_CHANNEL || channel == RLIN3_RX_CHANNEL ||
            channel == RLIN3_STATUS_CHANNEL );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchDisable
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_ArchDisable( void )
{
    uint32 previous = mockPsw;
    mockPsw = 0x20U;
    return previous;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_ArchRestore
-------------------------------------------------------------------------------------------------*/
void Kernel_ArchRestore( uint32 psw )
{
    mockPsw = psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsThreadContext
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsThreadContext( void )
{
    return ( uint8 )( mockPsw == 0U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    event->waiters.base.head = NULL;
    event->waiters.base.tail = NULL;
    event->signaled = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventReset
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventReset( Kernel_Event * event )
{
    assert( event != NULL && event->waiters.base.head == NULL );
    event->signaled = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    assert( event != NULL );
    event->signaled = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeoutTicks )
{
    assert( event != NULL && mockPsw == 0U );
    if ( event->signaled != 0U )
    {
        event->signaled = 0U;
        return KERNEL_OK;
    }

    if ( event == & receiveDevice->rxEvent )
    {
        assert( timeoutTicks == KERNEL_EVENT_WAIT_FOREVER );
        if ( suspendDuringReceive != 0 )
        {
            suspendDuringReceive = 0;
            * RLIN3_Reg8( receiveDevice, RLIN3_REG_LMST ) = 0U;
            assert( RLIN3_Stop( receiveDevice ) == VDI_OK );
            * RLIN3_Reg8( receiveDevice, RLIN3_REG_LMST ) = RLIN3_LMST_OMM0;
            assert( RLIN3_Resume( receiveDevice ) == VDI_OK );
        }
        if ( resumeDuringReceive != 0 )
        {
            resumeDuringReceive = 0;
            * RLIN3_Reg8( receiveDevice, RLIN3_REG_LMST ) = RLIN3_LMST_OMM0;
            assert( RLIN3_Resume( receiveDevice ) == VDI_OK );
            * RLIN3_Reg8( receiveDevice, RLIN3_REG_LEST ) = RLIN3_RX_ERRORS;
            RLIN3_StatusInterrupt( NULL );
        }
        if ( pendingInput == NULL )
        {
            return KERNEL_INVALID;
        }
        if ( testFullDuplex != 0 )
        {
            assert( receiveLocked != 0 );
            assert( VDI_Transmit( & receiveDevice->vdi, "Z" ) == VDI_OK );
            testFullDuplex = 0;
        }
        FeedInput( pendingInput );
        pendingInput = NULL;
        assert( event->signaled != 0U );
        event->signaled = 0U;
        return KERNEL_OK;
    }

    assert( event == & transmitDevice->txEvent && timeoutTicks != 0U );
    if ( completeTransfer == 0 )
    {
        return KERNEL_TIMEOUT;
    }
    while ( transmitDevice->txActive != 0U )
    {
        if ( injectDuringTransmit != 0 )
        {
            injectDuringTransmit = 0;
            FeedInput( "during\r\n" );
        }
        callbacks[ RLIN3_TX_CHANNEL ]( NULL );
    }
    assert( event->signaled != 0U );
    event->signaled = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

/*-------------------------------------------------------------------------------------------------
    WriteByte
-------------------------------------------------------------------------------------------------*/
static void WriteByte( void * context, uint8 byte )
{
    RLIN3 * device = ( RLIN3 * )context;

    assert( serialLocked != 0 );
    assert( device->registers[ 0x21U ] == 0x08U );
    assert( device->registers[ 0x20U ] == 0x03U );
    assert( device->registers[ 0x10U ] == 0xA5U && device->registers[ 0x14U ] == 0xA5U );
    device->registers[ 0x24U ] = byte;
    assert( transmittedCount < sizeof( transmitted ) );
    transmitted[ transmittedCount ++ ] = ( char )byte;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    uint8 registers[ 0x40 ] = { 0 };
    RLIN3 device = { 0 };
    Debug debug;
    VDI noReceive = { NULL, NULL, NULL };
    char received[ 21 ];
    unsigned int i;
    unsigned int previousFails;

    REG16( 0xFFC10500UL ) = 0x8000U;
    REG16( 0xFFC10600UL ) = 0xFFFFU;
    REG16( 0xFFC10A00UL ) = 0xFFFFU;
    REG16( 0xFFC14200UL ) = 0xFFFFU;
    REG16( 0xFFC14100UL ) = 0xFFFFU;
    REG16( 0xFFC10300UL ) = 0xFFFFU;
    assert( RLIN3_SetupPins( ) == PORT_RESULT_OK );

    assert( ( REG16( 0xFFC10500UL ) & 0x000CU ) == 0x000CU );
    assert( ( REG16( 0xFFC10600UL ) & 0x000CU ) == 0U );
    assert( ( REG16( 0xFFC10A00UL ) & 0x000CU ) == 0U );
    assert( ( REG16( 0xFFC14200UL ) & 0x000CU ) == 0U );
    assert( ( REG16( 0xFFC14100UL ) & 0x000CU ) == 0U );
    assert( ( REG16( 0xFFC10300UL ) & 0x000CU ) == 0x0008U );
    assert( ( REG16( 0xFFC10400UL ) & 0x000CU ) == 0x000CU );
    assert( ( REG16( 0xFFC14000UL ) & 0x0008U ) != 0U );
    assert( ( REG16( 0xFFC10500UL ) & 0x8000U ) != 0U );

    device.vdi.Transmit = RLIN3_Transmit;
    device.vdi.Receive = RLIN3_Receive;
    device.vdi.context = &device;
    device.registers = registers;
    assert( RLIN3_Initialize( &device ) == VDI_TIMEOUT );
    assert( registers[ 0x21U ] == 0x08U );
    registers[ 0x20U ] = 0x03U;
    registers[ 0x10U ] = 0xA5U;
    registers[ 0x14U ] = 0xA5U;
    receiveDevice = &device;
    Kernel_EventInit( &device.rxEvent );
    Kernel_EventInit( &device.txEvent );
    callbacks[ RLIN3_TX_CHANNEL ] = RLIN3_TransmitInterrupt;
    callbacks[ RLIN3_RX_CHANNEL ] = RLIN3_ReceiveInterrupt;
    callbacks[ RLIN3_STATUS_CHANNEL ] = RLIN3_StatusInterrupt;
    completeTransfer = 1;
    previousFails = failCount;
    assert( RLIN3_PrepareDeepstop( &device ) == VDI_INVALID );
    assert( failCount == previousFails + 1U );
    assert( ( REG16( 0xFFC10400UL ) & 0x000CU ) == 0x000CU );
    assert( serialLocks == serialUnlocks && serialLocked == 0 );
    serialLocks = 0U;
    serialUnlocks = 0U;

    Debug_Constructor( &debug, &device.vdi );
    assert( Debug_Transmit( &debug, "Hi" ) == VDI_OK );
    assert( transmittedCount == 2U && memcmp( transmitted, "Hi", 2U ) == 0 );
    assert( serialLocks == 1U && serialUnlocks == 1U && serialLocked == 0 );
    injectDuringTransmit = 1;
    assert( VDI_Transmit( &device.vdi, "0123456789" ) == VDI_OK );
    assert( transmittedCount == 12U && memcmp( transmitted, "Hi0123456789", 12U ) == 0 );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( injectDuringTransmit == 0 && strcmp( received, "during" ) == 0 );
    assert( VDI_Transmit( &device.vdi, "" ) == VDI_OK );

    completeTransfer = 0;
    assert( Debug_Transmit( &debug, "x" ) == VDI_TIMEOUT );
    registers[ RLIN3_REG_LST ] = RLIN3_LST_UTS;
    assert( VDI_Transmit( &device.vdi, "x" ) == VDI_TIMEOUT );
    assert( transmittedCount == 13U );
    registers[ RLIN3_REG_LST ] = 0U;
    completeTransfer = 1;
    assert( VDI_Transmit( &device.vdi, "R" ) == VDI_OK );
    assert( transmittedCount == 14U && transmitted[ 13 ] == 'R' );

    assert( VDI_Transmit( &device.vdi, "" ) == VDI_OK );
    assert( serialLocks == serialUnlocks && serialLocked == 0 );

    assert( VDI_Receive( &noReceive, received, sizeof( received ) ) == VDI_INVALID );
    assert( VDI_Receive( &device.vdi, received, 0U ) == VDI_INVALID );
    FeedInput( "hello\r" );
    pendingInput = "\nsecond\r\n";
    completeTransfer = 1;
    registers[ RLIN3_REG_LST ] = 0U;
    testFullDuplex = 1;
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "hello" ) == 0 && testFullDuplex == 0 );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "second" ) == 0 );
    FeedInput( "12345678901234567890long\r\nnext\r\n" );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "12345678901234567890" ) == 0 );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "next" ) == 0 );
    FeedInput( "a\rb\r\n\r\n" );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "a\rb" ) == 0 );
    assert( Debug_Receive( &debug, received, 1U ) == VDI_OK && received[ 0 ] == '\0' );

    for ( i = 0U; i < RLIN3_RX_BUFFER_SIZE; i ++ )
    {
        RLIN3_ReceiveByte( &device, 'x' );
    }
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_RECEIVE_ERROR );
    assert( received[ 0 ] == '\0' );
    FeedInput( "\r\nrecovered\r\n" );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "recovered" ) == 0 );

    registers[ RLIN3_REG_LEST ] = RLIN3_RX_ERRORS;
    RLIN3_StatusInterrupt( NULL );
    FeedInput( "discarded\r\nok\r\n" );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_RECEIVE_ERROR );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "ok" ) == 0 && receiveLocked == 0 );

    FeedInput( "race\r\n" );
    RLIN3_ReceiveFault( &device );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_RECEIVE_ERROR );
    assert( received[ 0 ] == '\0' );
    FeedInput( "discarded\r\nlast\r\n" );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( strcmp( received, "last" ) == 0 );
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_INVALID );
    FeedInput( "partial" );
    pendingInput = "discarded\r\nresumed\r\n";
    suspendDuringReceive = 1;
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( suspendDuringReceive == 0 && strcmp( received, "resumed" ) == 0 );

    registers[ RLIN3_REG_LST ] = RLIN3_LST_UTS;
    assert( RLIN3_Stop( &device ) == VDI_TIMEOUT );
    registers[ RLIN3_REG_LST ] = 0U;
    FeedInput( "buffered\r\n" );
    registers[ RLIN3_REG_LMST ] = 0U;
    assert( RLIN3_Stop( &device ) == VDI_OK );
    assert( device.stopped != 0U && device.rxRead == device.rxWrite &&
            registers[ RLIN3_REG_LCUC ] == 0U );
    assert( RLIN3_PrepareDeepstop( &device ) == VDI_OK );
    assert( REG32( 0xFFC10100UL ) == 0x00040004UL );
    assert( ( REG16( 0xFFC10400UL ) & 0x000CU ) == 0x0008U );
    assert( ( REG16( 0xFFC10300UL ) & 0x000CU ) == 0x0008U );
    assert( ( REG16( 0xFFC10500UL ) & 0x0008U ) != 0U );
    assert( ( REG16( 0xFFC10600UL ) & 0x0008U ) == 0U );
    assert( ( REG16( 0xFFC10A00UL ) & 0x0008U ) == 0U );
    assert( RLIN3_Stop( &device ) == VDI_INVALID );
    assert( VDI_Transmit( &device.vdi, "x" ) == VDI_NOT_INITIALIZED );
    assert( RLIN3_Resume( &device ) == VDI_TIMEOUT );
    pendingInput = "discarded\r\nlast\r\n";
    resumeDuringReceive = 1;
    previousFails = failCount;
    assert( Debug_Receive( &debug, received, sizeof( received ) ) == VDI_OK );
    assert( resumeDuringReceive == 0 && strcmp( received, "last" ) == 0 &&
            failCount == previousFails );
    assert( device.stopped == 0U && registers[ RLIN3_REG_LUOER ] == 3U );
    assert( ( REG16( 0xFFC10400UL ) & 0x000CU ) == 0x000CU );
    assert( ( REG16( 0xFFC10300UL ) & 0x000CU ) == 0x0008U );
    assert( RLIN3_Resume( &device ) == VDI_INVALID );
    assert( failCount != 0U );
    return 0;
}
