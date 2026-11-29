/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "OSTM.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#ifndef OSTM_REG8
#define OSTM_REG8( address ) ( * ( volatile uint8 * )( address ) )
#endif
#ifndef OSTM_REG16
#define OSTM_REG16( address ) ( * ( volatile uint16 * )( address ) )
#endif
#ifndef OSTM_REG32
#define OSTM_REG32( address ) ( * ( volatile uint32 * )( address ) )
#endif

#define OSTM_CMP OSTM_REG32( 0xFFD70000UL )
#define OSTM_TE  OSTM_REG8( 0xFFD70010UL )
#define OSTM_TS  OSTM_REG8( 0xFFD70014UL )
#define OSTM_TT  OSTM_REG8( 0xFFD70018UL )
#define OSTM_CTL OSTM_REG8( 0xFFD70020UL )
#define OSTM_EIC OSTM_REG16( 0xFFFFB0A8UL )
#define TIMER_WAIT_LIMIT 100000UL

/*-------------------------------------------------------------------------------------------------
    OSTM0_Start
-------------------------------------------------------------------------------------------------*/
OSTM_Result OSTM0_Start( uint32 compare )
{
    uint32 wait;

    OSTM_TT = 1U;
    for ( wait = 0U ; ( OSTM_TE & 1U ) != 0U ; wait++ )
    {
        if ( wait >= TIMER_WAIT_LIMIT )
        {
            return OSTM_RESULT_TIMEOUT;
        }
    }
    OSTM_CTL = 0U;
    OSTM_CMP = compare;
    OSTM_EIC = ( uint16 )( ( OSTM_EIC | 0x0040U ) & ( 0xFFFFU ^ 0x1080U ) );
    OSTM_TS  = 1U;
    for ( wait = 0U ; ( OSTM_TE & 1U ) == 0U ; wait++ )
    {
        if ( wait >= TIMER_WAIT_LIMIT )
        {
            OSTM_EIC = ( uint16 )( OSTM_EIC | 0x0080U );
            return OSTM_RESULT_TIMEOUT;
        }
    }
    return OSTM_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    OSTM0_ClearInterrupt
-------------------------------------------------------------------------------------------------*/
void OSTM0_ClearInterrupt( void )
{
    OSTM_EIC = ( uint16 )( OSTM_EIC & ( 0xFFFFU ^ 0x1000U ) );
}
