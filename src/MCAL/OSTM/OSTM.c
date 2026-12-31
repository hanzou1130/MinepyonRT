/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "OSTM.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define OSTM_UNIT               1
#define OSTM0_BASE              0xFFD70000UL

#define OSTM_CMP REG32( 0xFFD70000UL )
#define OSTM_TE  REG8( 0xFFD70010UL )
#define OSTM_TS  REG8( 0xFFD70014UL )
#define OSTM_TT  REG8( 0xFFD70018UL )
#define OSTM_CTL REG8( 0xFFD70020UL )
#define OSTM_EIC REG16( 0xFFFFB0A8UL )

#define OSTMnTE                 0x01U
#define OSTMnTS                 0x01U
#define OSTMnTT                 0x01U

#define TIMER_WAIT_LIMIT 100000UL

/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
uint32 OSTM0_Start( uint32 compare )
{
    uint32 wait;

    OSTM_TT = OSTMnTT;
    for ( wait = 0U ; ( OSTM_TE & OSTMnTE ) != 0U ; wait++ )
    {
        if ( wait >= TIMER_WAIT_LIMIT )
        {
            Kernel_Fail( );
            return OSTM_RESULT_TIMEOUT;
        }
    }
    OSTM_CTL = 0U;
    OSTM_CMP = compare;
    OSTM_EIC = ( uint16 )( ( OSTM_EIC | 0x0040U ) & ( 0xFFFFU ^ 0x1080U ) );
    OSTM_TS  = OSTMnTS;
    for ( wait = 0U ; ( OSTM_TE & OSTMnTE ) == 0U ; wait++ )
    {
        if ( wait >= TIMER_WAIT_LIMIT )
        {
            OSTM_EIC = ( uint16 )( OSTM_EIC | 0x0080U );
            Kernel_Fail( );
            return OSTM_RESULT_TIMEOUT;
        }
    }
    return OSTM_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    OSTM0_Stop
-------------------------------------------------------------------------------------------------*/
uint32 OSTM0_Stop( void )
{
    uint32 wait;

    OSTM_EIC = ( uint16 )( OSTM_EIC | 0x0080U );
    OSTM_TT = OSTMnTT;
    for ( wait = 0U ; ( OSTM_TE & OSTMnTE ) != 0U ; wait++ )
    {
        if ( wait >= TIMER_WAIT_LIMIT )
        {
            Kernel_Fail( );
            return OSTM_RESULT_TIMEOUT;
        }
    }
    OSTM0_ClearInterrupt( );
    return OSTM_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    OSTM0_ClearInterrupt
-------------------------------------------------------------------------------------------------*/
void OSTM0_ClearInterrupt( void )
{
    OSTM_EIC = ( uint16 )( OSTM_EIC & ( 0xFFFFU ^ 0x1000U ) );
}
