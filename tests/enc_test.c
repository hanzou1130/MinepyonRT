#include <assert.h>
#include "type.h"
#include "ENC.h"
#include "ICU.h"
#include "Kernel.h"

static ICU_CCALLBACK interruptCallback;
static void *interruptContext;
static uint8 interruptEnabled;
static uint32 signalCount;
static uint32 waitCount;

static union
{
    uint32 alignment;
    uint8 bytes[ 0x70U ];
} hardware;
static uint32 failCount;
static uint32 portCallCount;
static uint32 failPortCall;

/*-------------------------------------------------------------------------------------------------
    Register8
-------------------------------------------------------------------------------------------------*/
static volatile uint8 * Register8( uint32 address )
{
    assert( ( ( address >= 0xFFE80000UL ) && ( address < 0xFFE80070UL ) )
            || ( ( address >= 0xFFC30060UL ) && ( address < 0xFFC30070UL ) ) );
    if ( address >= 0xFFE80000UL )
    {
        return &hardware.bytes[ address - 0xFFE80000UL ];
    }
    return &hardware.bytes[ 0x60U + address - 0xFFC30060UL ];
}

/*-------------------------------------------------------------------------------------------------
    Register16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 * Register16( uint32 address )
{
    assert( ( address >= 0xFFE80000UL ) && ( address < 0xFFE80070UL ) );
    assert( ( address & 1UL ) == 0UL );
    return ( volatile uint16 * )( void * )&hardware.bytes[ address - 0xFFE80000UL ];
}

#undef REG8
#undef REG16
#define REG8( address )  ( *Register8( address ) )
#define REG16( address ) ( *Register16( address ) )
#include "../src/MCAL/ENC/ENC.c"

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount++;
}

/*-------------------------------------------------------------------------------------------------
    ICU and Kernel event stubs
-------------------------------------------------------------------------------------------------*/
uint32 ICU_SetCallback( uint16 channel, ICU_CCALLBACK callback, void *context )
{
    assert( channel == 87U );
    interruptCallback = callback;
    interruptContext = context;
    return ICU_RESULT_OK;
}

uint32 ICU_Enable( uint16 channel )
{
    assert( channel == 87U );
    interruptEnabled = 1U;
    return ICU_RESULT_OK;
}

uint32 ICU_Disable( uint16 channel )
{
    assert( channel == 87U );
    interruptEnabled = 0U;
    return ICU_RESULT_OK;
}

uint32 ICU_ClrRF( uint16 channel )
{
    assert( channel == 87U );
    return ICU_RESULT_OK;
}

void Kernel_EventInit( Kernel_Event *event )
{
    event->signaled = 0U;
}

uint32 Kernel_EventSignalFromISR( Kernel_Event *event )
{
    event->signaled = 1U;
    signalCount++;
    return KERNEL_OK;
}

uint32 Kernel_EventWait( Kernel_Event *event, uint32 timeoutTicks )
{
    assert( timeoutTicks == KERNEL_EVENT_WAIT_FOREVER && event->signaled != 0U );
    event->signaled = 0U;
    waitCount++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Constructor
-------------------------------------------------------------------------------------------------*/
void PORT_Constructor( PORT *this, uint8 channel, uint8 pin, uint8 dir )
{
    this->vmt = NULL;
    this->channel = channel;
    this->pin = pin;
    this->dir = dir;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Configure
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_Configure( PORT *this )
{
    portCallCount++;
    assert( this->channel == 10U );
    assert( ( this->pin == 9U ) || ( this->pin == 10U ) );
    if ( portCallCount == failPortCall )
    {
        return PORT_RESULT_ERROR;
    }
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetInputBuffer
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetInputBuffer( PORT *this, uint8 enable )
{
    assert( enable == 1U );
    return PORT_Configure( this );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetBidirection
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetBidirection( PORT *this, uint8 enable )
{
    assert( enable == 0U );
    return PORT_Configure( this );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDirection
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetDirection( PORT *this, uint8 dir )
{
    assert( dir == PORT_INPUT );
    return PORT_Configure( this );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetMode
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetMode( PORT *this, PORT_Mode mode )
{
    assert( ( mode == PORT_MODE_GPIO ) || ( mode == PORT_MODE_PERIPHERAL ) );
    return PORT_Configure( this );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetFunction
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetFunction( PORT *this, uint8 functionNo )
{
    assert( functionNo == ALT3 );
    return PORT_Configure( this );
}

/*-------------------------------------------------------------------------------------------------
    TestENC
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    ENC encoder;
    ENC secondEncoder;
    uint16 count;
    uint8 running;

    ENC_Constructor( &encoder );
    ENC_Constructor( &secondEncoder );
    ENC_FILTER_CTL = 0x25U;
    ENC_FILTER_ENABLE = 0x20U;
    assert( ENC_GetCount( &encoder, &count ) == ENC_RESULT_INVALID );
    REG8( ENC_BASE + 0x14UL ) = ENC_COUNTER_RUNNING;
    assert( ENC_Initialize( &encoder, 1234U ) == ENC_RESULT_BUSY );
    REG8( ENC_BASE + 0x14UL ) = 0U;
    assert( ENC_Initialize( &encoder, 1234U ) == ENC_RESULT_OK );
    assert( ENC_CNT == 1234U );
    assert( ENC_CTL == 3U );
    assert( ENC_IOC0 == 0U );
    assert( ENC_IOC1 == 0U );
    assert( ENC_FILTER_CTL == 0U );
    assert( ( ENC_FILTER_ENABLE & ENC_FILTER_MASK ) == ENC_FILTER_MASK );
    assert( ENC_Initialize( &secondEncoder, 0U ) == ENC_RESULT_BUSY );
    assert( portCallCount == 12U );

    assert( ENC_Start( &encoder ) == ENC_RESULT_OK );
    assert( ENC_TS == ENC_TRIGGER );
    assert( interruptEnabled != 0U && ENC_CCR0 == 1234U );
    ENC_CNT = 1233U;
    interruptCallback( interruptContext );
    assert( ENC_CCR0 == 1233U && signalCount == 1U );
    assert( ENC_WaitChange( &encoder ) == ENC_RESULT_OK && waitCount == 1U );
    assert( ENC_WaitChange( &secondEncoder ) == ENC_RESULT_INVALID );
    REG8( ENC_BASE + 0x14UL ) = ENC_COUNTER_RUNNING;
    assert( ENC_Start( &encoder ) == ENC_RESULT_BUSY );
    assert( ENC_IsRunning( &encoder, &running ) == ENC_RESULT_OK );
    assert( running == 1U );
    assert( ENC_SetCount( &encoder, 77U ) == ENC_RESULT_BUSY );
    ENC_CNT = 0xABCDU;
    assert( ENC_GetCount( &encoder, &count ) == ENC_RESULT_OK );
    assert( count == 0xABCDU );

    assert( ENC_Stop( &encoder ) == ENC_RESULT_OK );
    assert( ENC_TT == ENC_TRIGGER );
    REG8( ENC_BASE + 0x14UL ) = 0U;
    assert( ENC_SetCount( &encoder, 77U ) == ENC_RESULT_OK );
    assert( ENC_CNT == 77U );
    ENC_Destructor( &encoder );
    assert( failCount == 0U );
    assert( interruptEnabled == 0U && interruptCallback == NULL );
    assert( ( ENC_FILTER_ENABLE & ENC_FILTER_MASK ) == 0U );
    assert( ENC_FILTER_CTL == 0x25U );
    assert( ENC_FILTER_ENABLE == 0x20U );

    portCallCount = 0U;
    failPortCall = 1U;
    assert( ENC_Initialize( &secondEncoder, 5U ) == ENC_RESULT_PORT_ERROR );
    assert( failCount == 0U );
    assert( ENC_FILTER_CTL == 0x25U );
    assert( ENC_FILTER_ENABLE == 0x20U );
    failPortCall = 0U;
    portCallCount = 0U;
    assert( ENC_Initialize( &secondEncoder, 5U ) == ENC_RESULT_OK );
    ENC_Destructor( &secondEncoder );
    assert( failCount == 0U );
    return 0;
}
