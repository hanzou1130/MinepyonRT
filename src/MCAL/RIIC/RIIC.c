/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "ICU.h"
#include "Kernel.h"
#include "RIIC.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define RIIC_INTERNAL_CLOCK_HZ  40000000UL
#define RIIC_TIMEOUT_TICKS_PER_BYTE 20UL
#define RIIC_TX_CHANNEL         240U
#define RIIC_EVENT_CHANNEL      241U
#define RIIC_END_CHANNEL        243U

#define PORT_BASE               0xFFC10000UL
#define PORT_PPCMD_UNLOCK       0x000000A5UL
#define PORT_NO                 9U
#define PORT_PIN_SDA            0U
#define PORT_PIN_SCL            1U
#define PORT_PIN_MASK           ( ( 1U << PORT_PIN_SDA ) | ( 1U << PORT_PIN_SCL ) )

#define PORT_ADDRESS( offset )  ( PORT_BASE + ( offset ) + PORT_NO * 4UL )
#define PORT_PM                 REG16( PORT_ADDRESS( 0x0300UL ) )
#define PORT_PMC                REG16( PORT_ADDRESS( 0x0400UL ) )
#define PORT_PFC                REG16( PORT_ADDRESS( 0x0500UL ) )
#define PORT_PFCE               REG16( PORT_ADDRESS( 0x0600UL ) )
#define PORT_PFCAE              REG16( PORT_ADDRESS( 0x0A00UL ) )
#define PORT_PIBC               REG16( PORT_ADDRESS( 0x4000UL ) )
#define PORT_PBDC               REG16( PORT_ADDRESS( 0x4100UL ) )
#define PORT_PU                 REG16( PORT_ADDRESS( 0x4300UL ) )
#define PORT_PODC               REG32( PORT_ADDRESS( 0x4500UL ) )
#define PORT_PPROTS             REG32( PORT_ADDRESS( 0x4B00UL ) )
#define PORT_PPCMD              REG32( PORT_ADDRESS( 0x4C00UL ) )

#define RIIC_BASE               0xFFCA0080UL
#define RIIC_CR1                REG8( RIIC_BASE + 0x00UL )
#define RIIC_CR2                REG8( RIIC_BASE + 0x04UL )
#define RIIC_MR1                REG8( RIIC_BASE + 0x08UL )
#define RIIC_MR2                REG8( RIIC_BASE + 0x0CUL )
#define RIIC_MR3                REG8( RIIC_BASE + 0x10UL )
#define RIIC_FER                REG8( RIIC_BASE + 0x14UL )
#define RIIC_SER                REG8( RIIC_BASE + 0x18UL )
#define RIIC_IER                REG8( RIIC_BASE + 0x1CUL )
#define RIIC_SR2                REG8( RIIC_BASE + 0x24UL )
#define RIIC_BRL                REG8( RIIC_BASE + 0x34UL )
#define RIIC_BRH                REG8( RIIC_BASE + 0x38UL )
#define RIIC_DRT                REG8( RIIC_BASE + 0x3CUL )

#define CR1_ICE                 0x80U
#define CR1_IICRST              0x40U
/* SOWP=1 keeps SCLO/SDAO unchanged so the bus is not driven low by a CR1 write */
#define CR1_SOWP                0x10U
#define CR2_BBSY                0x80U
#define CR2_MST                 0x40U
#define CR2_SP                  0x08U
#define CR2_ST                  0x02U
#define MR1_DEFAULT             0x08U
#define MR1_CKS_MASK            0x70U
#define MR2_DEFAULT             0x06U
#define FER_DEFAULT             0x72U
#define IER_TIE                 0x80U
#define IER_TEIE                0x40U
#define IER_NAKIE               0x10U
#define IER_SPIE                0x08U
#define IER_ALIE                0x02U
#define IER_TMOIE               0x01U
#define IER_ERRORS              ( IER_NAKIE | IER_ALIE | IER_TMOIE )
#define SR2_TDRE                0x80U
#define SR2_TEND                0x40U
#define SR2_NACKF               0x10U
#define SR2_STOP                0x08U
#define SR2_START               0x04U
#define SR2_AL                  0x02U
#define SR2_TMOF                0x01U
#define SR2_CLEAR_MASK          ( SR2_NACKF | SR2_STOP | SR2_START | SR2_AL | SR2_TMOF )

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    RIIC_IDLE,
    RIIC_WAIT_BUS,
    RIIC_SEND_ADDRESS,
    RIIC_SEND_DATA,
    RIIC_WAIT_END,
    RIIC_WAIT_STOP
} RIIC_State;

static Kernel_Event riicEvent;
static volatile RIIC_State riicState;
static volatile RIIC_Result riicResult;
static const uint8 * riicData;
static uint16 riicSize;
static uint16 riicIndex;
static uint8 riicAddress;
static volatile uint8 riicInitialized;
static uint8 riicOwned;
static uint8 riicStopping;
static uint8 riicStopped;
static uint32 riicClockHz;

/*-------------------------------------------------------------------------------------------------
    RIIC0_CheckResult
-------------------------------------------------------------------------------------------------*/
static RIIC_Result RIIC0_CheckResult( RIIC_Result result )
{
    if ( result != RIIC_RESULT_OK )
    {
        KernelFail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_SetInterrupts
-------------------------------------------------------------------------------------------------*/
static void RIIC0_SetInterrupts( uint8 mask )
{
    RIIC_IER = mask;
    ( void )RIIC_IER;
}

/*-------------------------------------------------------------------------------------------------
    Port_SetBits
-------------------------------------------------------------------------------------------------*/
static void Port_SetBits ( volatile uint16 * reg, uint16 mask, uint8 on )
{
    uint16 value;

    value = * reg;
    value = ( on != 0U ) ? ( uint16 )( value | mask ) : ( uint16 )( value & ~ mask );
    * reg = value;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_SetupPins
-------------------------------------------------------------------------------------------------*/
static uint8 RIIC0_SetupPins ( void )
{
    uint32 podc;

    Port_SetBits( & PORT_PM,    PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PMC,   PORT_PIN_MASK, 0U );
    Port_SetBits( & PORT_PFC,   PORT_PIN_MASK, 0U );
    Port_SetBits( & PORT_PFCE,  PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PFCAE, PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PU,    PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PIBC,  PORT_PIN_MASK, 1U );
    podc = PORT_PODC | PORT_PIN_MASK;
    PORT_PPCMD = PORT_PPCMD_UNLOCK;
    PORT_PODC = podc;
    PORT_PODC = ~ podc;
    PORT_PODC = podc;
    if ( ( PORT_PPROTS & 1UL ) != 0UL )
    {
        return 0U;
    }
    Port_SetBits( & PORT_PBDC, PORT_PIN_MASK, 1U );
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_ClearStatus
-------------------------------------------------------------------------------------------------*/
static void RIIC0_ClearStatus ( void )
{
    ( void )RIIC_SR2;
    RIIC_SR2 = ( uint8 )( 0xFFU ^ SR2_CLEAR_MASK );
    ( void )RIIC_SR2;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Finish
-------------------------------------------------------------------------------------------------*/
static void RIIC0_Finish( RIIC_Result result )
{
    RIIC0_SetInterrupts( 0U );
    riicResult = result;
    riicState = RIIC_IDLE;
    if ( Kernel_EventSignalFromISR( & riicEvent ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Start
-------------------------------------------------------------------------------------------------*/
static void RIIC0_Start( void )
{
    riicState = RIIC_SEND_ADDRESS;
    RIIC0_SetInterrupts( IER_TIE | IER_ERRORS );
    RIIC_CR2 = ( uint8 )( RIIC_CR2 | CR2_ST );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_TransmitInterrupt
-------------------------------------------------------------------------------------------------*/
static void RIIC0_TransmitInterrupt( void )
{
    uint8 status = RIIC_SR2;

    if ( ( status & ( SR2_AL | SR2_NACKF | SR2_TMOF ) ) != 0U )
    {
        return;
    }
    if ( riicState == RIIC_SEND_ADDRESS )
    {
        RIIC_DRT = ( uint8 )( riicAddress << 1U );
        riicState = RIIC_SEND_DATA;
    }
    else if ( riicState == RIIC_SEND_DATA && riicIndex < riicSize )
    {
        RIIC_DRT = riicData[ riicIndex ];
        riicIndex ++;
    }
    if ( riicState == RIIC_SEND_DATA && riicIndex == riicSize )
    {
        riicState = RIIC_WAIT_END;
        RIIC0_SetInterrupts( IER_TEIE | IER_ERRORS );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_EndInterrupt
-------------------------------------------------------------------------------------------------*/
static void RIIC0_EndInterrupt( void )
{
    uint8 status = RIIC_SR2;

    if ( ( status & ( SR2_AL | SR2_NACKF | SR2_TMOF ) ) != 0U )
    {
        RIIC0_SetInterrupts( ( uint8 )( RIIC_IER & ~ IER_TEIE ) );
    }
    else if ( riicState == RIIC_WAIT_END && ( status & SR2_TEND ) != 0U )
    {
        RIIC_SR2 = ( uint8 )( 0xFFU ^ ( SR2_TEND | SR2_STOP ) );
        ( void )RIIC_SR2;
        riicState = RIIC_WAIT_STOP;
        RIIC0_SetInterrupts( IER_SPIE | IER_ERRORS );
        RIIC_CR2 = ( uint8 )( RIIC_CR2 | CR2_SP );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_EventInterrupt
-------------------------------------------------------------------------------------------------*/
static void RIIC0_EventInterrupt( void )
{
    uint8 status = RIIC_SR2;

    if ( ( status & SR2_AL ) != 0U )
    {
        RIIC0_ClearStatus( );
        RIIC0_Finish( RIIC_RESULT_ARBITRATION_LOST );
    }
    else if ( ( status & SR2_TMOF ) != 0U )
    {
        RIIC0_SetInterrupts( 0U );
        RIIC_CR1 = CR1_ICE | CR1_IICRST | CR1_SOWP;
        riicInitialized = 0U;
        RIIC0_Finish( RIIC_RESULT_TIMEOUT );
    }
    else if ( riicState == RIIC_WAIT_BUS && ( status & SR2_STOP ) != 0U )
    {
        RIIC0_ClearStatus( );
        if ( ( RIIC_CR2 & CR2_BBSY ) == 0U )
        {
            RIIC0_Start( );
        }
    }
    else
    {
        if ( ( status & SR2_NACKF ) != 0U )
        {
            riicResult = RIIC_RESULT_NACK;
            RIIC0_SetInterrupts( IER_SPIE | IER_ALIE | IER_TMOIE );
            if ( riicState != RIIC_WAIT_STOP )
            {
                riicState = RIIC_WAIT_STOP;
                ( void )RIIC_SR2;
                RIIC_SR2 = ( uint8 )( 0xFFU ^ SR2_STOP );
                ( void )RIIC_SR2;
                RIIC_CR2 = ( uint8 )( RIIC_CR2 | CR2_SP );
            }
        }
        if ( ( status & SR2_STOP ) != 0U && riicState == RIIC_WAIT_STOP )
        {
            RIIC_Result result = riicResult;
            RIIC0_ClearStatus( );
            RIIC0_Finish( result );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_CalculateBitRate
-------------------------------------------------------------------------------------------------*/
static void RIIC0_CalculateBitRate ( uint32 clockHz, uint32 * clockSelect, uint32 * bitRate )
{
    uint32 cks;
    uint32 br;

    br = 0x1FUL;
    for ( cks = 0UL; cks < 8UL; cks ++ )
    {
        uint32 iicClock;
        uint32 cycles;
        uint32 halfPeriod;
        uint32 overhead;

        iicClock = RIIC_INTERNAL_CLOCK_HZ >> cks;
        cycles = iicClock / clockHz;
        halfPeriod = cycles / 2UL;
        if ( ( ( cycles & 1UL ) != 0UL ) || ( ( iicClock % clockHz ) != 0UL ) )
        {
            halfPeriod ++;
        }

        /* SCLE and NFE are enabled; MR3 selects one noise-filter cycle. */
        overhead = ( cks == 0UL ) ? 4UL : 3UL;
        br = ( halfPeriod > overhead ) ? ( halfPeriod - overhead ) : 0UL;

        if ( br <= 0x1FUL )
        {
            break;
        }
    }

    if ( cks >= 8UL )
    {
        cks = 7UL;
        br  = 0x1FUL;
    }

    * clockSelect = cks;
    * bitRate = br;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Configure
-------------------------------------------------------------------------------------------------*/
static RIIC_Result RIIC0_Configure ( uint32 clockHz )
{
    uint32 cks;
    uint32 br;

    riicInitialized = 0U;
    riicState = RIIC_IDLE;
    Kernel_EventInit( & riicEvent );
    if ( RIIC0_SetupPins( ) == 0U )
    {
        return RIIC_RESULT_INVALID;
    }

    RIIC_CR1 = ( uint8 )( CR1_IICRST | CR1_SOWP );
    RIIC_CR1 = ( uint8 )( CR1_IICRST | CR1_ICE | CR1_SOWP );

    RIIC0_CalculateBitRate( clockHz, & cks, & br );

    RIIC_MR1 = ( uint8 )( ( MR1_DEFAULT & ~ MR1_CKS_MASK ) | ( cks << 4U ) );
    RIIC_MR2 = MR2_DEFAULT;
    RIIC_MR3 = 0x00U;
    RIIC_FER = FER_DEFAULT;
    RIIC_SER = 0x00U;
    RIIC0_SetInterrupts( 0U );
    RIIC_BRL = ( uint8 )br;
    RIIC_BRH = ( uint8 )br;

    RIIC0_ClearStatus( );
    RIIC_CR1 = ( uint8 )( CR1_ICE | CR1_SOWP );
    Port_SetBits( & PORT_PMC, PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PM, PORT_PIN_MASK, 0U );
    if ( ICU_SetCallback( RIIC_TX_CHANNEL, RIIC0_TransmitInterrupt ) != ICU_RESULT_OK ||
         ICU_SetCallback( RIIC_EVENT_CHANNEL, RIIC0_EventInterrupt ) != ICU_RESULT_OK ||
         ICU_SetCallback( RIIC_END_CHANNEL, RIIC0_EndInterrupt ) != ICU_RESULT_OK ||
         ICU_ClrRF( RIIC_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Enable( RIIC_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Enable( RIIC_EVENT_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Enable( RIIC_END_CHANNEL ) != ICU_RESULT_OK )
    {
        return RIIC_RESULT_INVALID;
    }
    riicInitialized = 1U;
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Initialize
-------------------------------------------------------------------------------------------------*/
void RIIC0_Initialize ( uint32 clockHz )
{
    uint32 psw = Kernel_ArchLock( );
    RIIC_Result result;

    if ( riicOwned != 0U || riicStopping != 0U || riicStopped != 0U || clockHz == 0U )
    {
        Kernel_ArchUnlock( psw );
        KernelFail( );
        return;
    }
    result = RIIC0_Configure( clockHz );
    if ( result == RIIC_RESULT_OK )
    {
        riicClockHz = clockHz;
    }
    Kernel_ArchUnlock( psw );
    RIIC0_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Stop
-------------------------------------------------------------------------------------------------*/
RIIC_Result RIIC0_Stop( void )
{
    uint32 psw;

    if ( Kernel_IsThreadContext( ) == 0U )
    {
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    psw = Kernel_ArchLock( );
    if ( riicInitialized == 0U || riicStopping != 0U || riicStopped != 0U )
    {
        Kernel_ArchUnlock( psw );
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    riicStopping = 1U;
    while ( riicOwned != 0U )
    {
        Kernel_ArchUnlock( psw );
        if ( Kernel_Wait( 1U ) != KERNEL_OK )
        {
            psw = Kernel_ArchLock( );
            riicStopping = 0U;
            Kernel_ArchUnlock( psw );
            return RIIC0_CheckResult( RIIC_RESULT_INVALID );
        }
        psw = Kernel_ArchLock( );
    }
    if ( riicInitialized == 0U || ( RIIC_CR2 & CR2_BBSY ) != 0U )
    {
        riicStopping = 0U;
        Kernel_ArchUnlock( psw );
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    riicInitialized = 0U;
    RIIC0_SetInterrupts( 0U );
    if ( ICU_Disable( RIIC_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Disable( RIIC_EVENT_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Disable( RIIC_END_CHANNEL ) != ICU_RESULT_OK ||
         ICU_ClrRF( RIIC_TX_CHANNEL ) != ICU_RESULT_OK )
    {
        riicStopping = 0U;
        Kernel_ArchUnlock( psw );
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    RIIC_CR1 = ( uint8 )( CR1_ICE | CR1_IICRST | CR1_SOWP );
    Port_SetBits( & PORT_PM, PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PMC, PORT_PIN_MASK, 0U );
    RIIC_CR1 = ( uint8 )( CR1_IICRST | CR1_SOWP );
    riicStopped = 1U;
    riicStopping = 0U;
    Kernel_ArchUnlock( psw );
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Resume
-------------------------------------------------------------------------------------------------*/
RIIC_Result RIIC0_Resume( void )
{
    uint32 psw;
    RIIC_Result result;

    if ( Kernel_IsThreadContext( ) == 0U )
    {
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    psw = Kernel_ArchLock( );
    if ( riicStopped == 0U || riicStopping != 0U || riicOwned != 0U )
    {
        Kernel_ArchUnlock( psw );
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    result = RIIC0_Configure( riicClockHz );
    if ( result == RIIC_RESULT_OK )
    {
        riicStopped = 0U;
    }
    Kernel_ArchUnlock( psw );
    return RIIC0_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Write
-------------------------------------------------------------------------------------------------*/
RIIC_Result RIIC0_Write ( uint8 address7, const uint8 * data, uint16 size )
{
    uint32 psw;
    uint32 waitResult;
    RIIC_Result result;

    if ( address7 > 0x7FU || ( size != 0U && data == NULL ) ||
         Kernel_IsThreadContext( ) == 0U )
    {
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    psw = Kernel_ArchLock( );
    if ( riicInitialized == 0U || riicOwned != 0U || riicStopping != 0U ||
         riicStopped != 0U || ( psw & 0x20U ) != 0U )
    {
        Kernel_ArchUnlock( psw );
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    riicOwned = 1U;
    Kernel_ArchUnlock( psw );
    if ( Kernel_EventReset( & riicEvent ) != KERNEL_OK ||
         ICU_ClrRF( RIIC_TX_CHANNEL ) != ICU_RESULT_OK )
    {
        psw = Kernel_ArchLock( );
        riicOwned = 0U;
        Kernel_ArchUnlock( psw );
        return RIIC0_CheckResult( RIIC_RESULT_INVALID );
    }
    riicAddress = address7;
    riicData = data;
    riicSize = size;
    riicIndex = 0U;
    riicResult = RIIC_RESULT_OK;
    psw = Kernel_ArchLock( );
    RIIC0_ClearStatus( );
    if ( ( RIIC_CR2 & CR2_BBSY ) != 0U )
    {
        riicState = RIIC_WAIT_BUS;
        RIIC0_SetInterrupts( IER_SPIE );
    }
    else
    {
        RIIC0_Start( );
    }
    Kernel_ArchUnlock( psw );
    waitResult = Kernel_EventWait( & riicEvent, ( ( uint32 )size + 1UL ) * RIIC_TIMEOUT_TICKS_PER_BYTE );
    psw = Kernel_ArchLock( );
    if ( riicState != RIIC_IDLE )
    {
        RIIC0_SetInterrupts( 0U );
        if ( riicState != RIIC_WAIT_BUS )
        {
            RIIC_CR1 = CR1_ICE | CR1_IICRST | CR1_SOWP;
            riicInitialized = 0U;
        }
        riicState = RIIC_IDLE;
        riicResult = ( waitResult == KERNEL_TIMEOUT ) ? RIIC_RESULT_TIMEOUT : RIIC_RESULT_INVALID;
    }
    result = riicResult;
    riicData = NULL;
    riicOwned = 0U;
    Kernel_ArchUnlock( psw );
    return RIIC0_CheckResult( result );
}
