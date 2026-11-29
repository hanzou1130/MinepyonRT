/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "RIIC.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define RIIC_INTERNAL_CLOCK_HZ  40000000UL
#define TIMEOUT_LOOP            200000UL

#define PORT_BASE               0xFFC10000UL
#define PORT_PPCMD_UNLOCK       0x000000A5UL
#define PORT_NO                 9U
#define PORT_PIN_SDA            0U
#define PORT_PIN_SCL            1U
#define PORT_PIN_MASK           ( ( 1U << PORT_PIN_SDA ) | ( 1U << PORT_PIN_SCL ) )

#define PORT_REG16( off )         ( * ( volatile uint16 * )( PORT_BASE + ( off ) + PORT_NO * 4UL ) )
#define PORT_PM                 PORT_REG16( 0x0300UL )
#define PORT_PMC                PORT_REG16( 0x0400UL )
#define PORT_PFC                PORT_REG16( 0x0500UL )
#define PORT_PFCE               PORT_REG16( 0x0600UL )
#define PORT_PFCAE              PORT_REG16( 0x0A00UL )
#define PORT_PIBC               PORT_REG16( 0x4000UL )
#define PORT_PBDC               PORT_REG16( 0x4100UL )
#define PORT_PU                 PORT_REG16( 0x4300UL )
#define PORT_PODC               ( * ( volatile uint32 * )( PORT_BASE + 0x4500UL + PORT_NO * 4UL ) )
#define PORT_PPCMD              ( * ( volatile uint32 * )( PORT_BASE + 0x4C00UL + PORT_NO * 4UL ) )

#define RIIC_BASE               0xFFCA0080UL
#define RIIC_REG8( off )          ( * ( volatile uint8 * )( RIIC_BASE + ( off ) ) )
#define RIIC_CR1                RIIC_REG8( 0x00UL )
#define RIIC_CR2                RIIC_REG8( 0x04UL )
#define RIIC_MR1                RIIC_REG8( 0x08UL )
#define RIIC_MR2                RIIC_REG8( 0x0CUL )
#define RIIC_MR3                RIIC_REG8( 0x10UL )
#define RIIC_FER                RIIC_REG8( 0x14UL )
#define RIIC_SER                RIIC_REG8( 0x18UL )
#define RIIC_IER                RIIC_REG8( 0x1CUL )
#define RIIC_SR2                RIIC_REG8( 0x24UL )
#define RIIC_BRL                RIIC_REG8( 0x34UL )
#define RIIC_BRH                RIIC_REG8( 0x38UL )
#define RIIC_DRT                RIIC_REG8( 0x3CUL )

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
#define SR2_TDRE                0x80U
#define SR2_TEND                0x40U
#define SR2_NACKF               0x10U
#define SR2_STOP                0x08U
#define SR2_START               0x04U
#define SR2_AL                  0x02U
#define SR2_TMOF                0x01U
#define SR2_CLEAR_MASK          ( SR2_NACKF | SR2_STOP | SR2_START | SR2_AL | SR2_TMOF )

/*-------------------------------------------------------------------------------------------------
    Port_Write
-------------------------------------------------------------------------------------------------*/
static void Port_Write ( volatile uint16 * reg, uint16 value )
{
    PORT_PPCMD = PORT_PPCMD_UNLOCK;
    * reg =  value;
    * reg = ( uint16 ) ~ value;
    * reg =  value;
}

/*-------------------------------------------------------------------------------------------------
    Port_SetBits
-------------------------------------------------------------------------------------------------*/
static void Port_SetBits ( volatile uint16 * reg, uint16 mask, uint8 on )
{
    uint16 value;

    value = * reg;
    value = ( on != 0U ) ? ( uint16 )( value | mask ) : ( uint16 )( value & ~ mask );
    Port_Write( reg, value );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_SetupPins
-------------------------------------------------------------------------------------------------*/
static void RIIC0_SetupPins ( void )
{
    uint32 podc;

    Port_SetBits( & PORT_PMC,   PORT_PIN_MASK, 0U );
    Port_SetBits( & PORT_PFC,   PORT_PIN_MASK, 0U );
    Port_SetBits( & PORT_PFCE,  PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PFCAE, PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PM,    PORT_PIN_MASK, 0U );
    Port_SetBits( & PORT_PU,    PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PIBC,  PORT_PIN_MASK, 1U );
    podc = PORT_PODC | PORT_PIN_MASK;
    PORT_PPCMD = PORT_PPCMD_UNLOCK;
    PORT_PODC = podc;
    PORT_PODC = ~ podc;
    PORT_PODC = podc;
    Port_SetBits( & PORT_PBDC,  PORT_PIN_MASK, 1U );
    Port_SetBits( & PORT_PMC,   PORT_PIN_MASK, 1U );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_ClearStatus
-------------------------------------------------------------------------------------------------*/
static void RIIC0_ClearStatus ( void )
{
    RIIC_SR2 = ( uint8 )( RIIC_SR2 & ~ SR2_CLEAR_MASK );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_WaitSet
-------------------------------------------------------------------------------------------------*/
static RIIC_Result RIIC0_WaitSet ( uint8 mask )
{
    uint32 n;
    uint8  sr2;

    for ( n = 0UL; n < TIMEOUT_LOOP; n ++ )
    {
        sr2 = RIIC_SR2;

        if ( ( sr2 & SR2_AL ) != 0U )
        {
            return RIIC_RESULT_ARBITRATION_LOST;
        }

        if ( ( sr2 & SR2_NACKF ) != 0U )
        {
            return RIIC_RESULT_NACK;
        }

        if ( ( sr2 & SR2_TMOF ) != 0U )
        {
            return RIIC_RESULT_TIMEOUT;
        }

        if ( ( sr2 & mask ) != 0U )
        {
            return RIIC_RESULT_OK;
        }
    }

    return RIIC_RESULT_TIMEOUT;
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Stop
-------------------------------------------------------------------------------------------------*/
static RIIC_Result RIIC0_Stop ( void )
{
    uint32 n;

    RIIC_SR2 = ( uint8 )( RIIC_SR2 & ~ SR2_STOP );
    RIIC_CR2 = ( uint8 )( RIIC_CR2 | CR2_SP );

    for ( n = 0UL; n < TIMEOUT_LOOP; n ++ )
    {
        if ( ( RIIC_SR2 & SR2_STOP ) != 0U )
        {
            RIIC0_ClearStatus( );
            return RIIC_RESULT_OK;
        }
    }

    return RIIC_RESULT_TIMEOUT;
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
    RIIC0_Initialize
-------------------------------------------------------------------------------------------------*/
void RIIC0_Initialize ( uint32 clockHz )
{
    uint32 cks;
    uint32 br;

    RIIC0_SetupPins( );

    RIIC_CR1 = ( uint8 )( CR1_IICRST | CR1_SOWP );
    RIIC_CR1 = ( uint8 )( CR1_IICRST | CR1_ICE | CR1_SOWP );

    RIIC0_CalculateBitRate( clockHz, & cks, & br );

    RIIC_MR1 = ( uint8 )( ( MR1_DEFAULT & ~ MR1_CKS_MASK ) | ( cks << 4U ) );
    RIIC_MR2 = MR2_DEFAULT;
    RIIC_MR3 = 0x00U;
    RIIC_FER = FER_DEFAULT;
    RIIC_SER = 0x00U;
    RIIC_IER = 0x00U;
    RIIC_BRL = ( uint8 )br;
    RIIC_BRH = ( uint8 )br;

    RIIC0_ClearStatus( );
    RIIC_CR1 = ( uint8 )( CR1_ICE | CR1_SOWP );
}

/*-------------------------------------------------------------------------------------------------
    RIIC0_Write
-------------------------------------------------------------------------------------------------*/
RIIC_Result RIIC0_Write ( uint8 address7, const uint8 * data, uint16 size )
{
    RIIC_Result result;
    uint32    n;
    uint16    i;

    for ( n = 0UL; ( RIIC_CR2 & CR2_BBSY ) != 0U; n ++ )
    {
        if ( n >= TIMEOUT_LOOP )
        {
            return RIIC_RESULT_TIMEOUT;
        }
    }

    RIIC0_ClearStatus( );
    RIIC_CR2 = ( uint8 )( RIIC_CR2 | CR2_ST );

    result = RIIC0_WaitSet( SR2_START );

    if ( result == RIIC_RESULT_OK )
    {
        result = RIIC0_WaitSet( SR2_TDRE );
    }

    if ( result == RIIC_RESULT_OK )
    {
        RIIC_DRT = ( uint8 )( address7 << 1U );
        result   = RIIC0_WaitSet( SR2_TDRE );
    }

    for ( i = 0U; ( result == RIIC_RESULT_OK ) && ( i < size ); i ++ )
    {
        RIIC_DRT = data[ i ];
        result   = RIIC0_WaitSet( SR2_TDRE );
    }

    if ( result == RIIC_RESULT_OK )
    {
        result = RIIC0_WaitSet( SR2_TEND );
    }

    if ( ( RIIC_CR2 & CR2_MST ) != 0U )
    {
        RIIC_Result stopResult;
        stopResult = RIIC0_Stop( );
        if ( stopResult != RIIC_RESULT_OK )
        {
            result = stopResult;
        }
    }

    return result;
}
