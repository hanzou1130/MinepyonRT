/*-------------------------------------------------------------------------------------------------
    LAYER   :   MCAL
    FILE    :   STBC.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Stand-by Controller
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "type.h"
#include    "STBC.h"
#include    "CGC.h"
#include    "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define STBC_WUF0           REG32( 0xFFF80400UL )
#define STBC_WUFMSK0        REG32( 0xFFF80404UL )
#define STBC_WUFC0          REG32( 0xFFF80408UL )
#define STBC_WUF1           REG32( 0xFFF80410UL )
#define STBC_WUFMSK1        REG32( 0xFFF80414UL )
#define STBC_WUFC1          REG32( 0xFFF80418UL )
#define STBC_WUF20          REG32( 0xFFF80520UL )
#define STBC_WUFMSK20       REG32( 0xFFF80524UL )
#define STBC_WUFC20         REG32( 0xFFF80528UL )
#define STBC_STBC0PSC       REG32( 0xFFF80100UL )
#define STBC_IOHOLD         REG32( 0xFFF80B00UL )
#define STBC_BUTTON_WAKE    0x00100000UL
#define STBC_DEEPSTOP       0x00000002UL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static uint8 deepstopWakeup;

/*-------------------------------------------------------------------------------------------------
    STBC_Constructor
-------------------------------------------------------------------------------------------------*/
void    STBC_Constructor    ( void )
{
    deepstopWakeup = 0U;
}

/*-------------------------------------------------------------------------------------------------
    STBC_ArmDeepstop
-------------------------------------------------------------------------------------------------*/
void STBC_ArmDeepstop( void )
{
    STBC_WUFMSK0 = 0xFFFFFFFFUL;
    STBC_WUFMSK1 = 0xFFFFFFFFUL;
    STBC_WUFMSK20 = 0xFFFFFFFFUL;
    STBC_WUFC0 = STBC_WUF0;
    STBC_WUFC1 = STBC_WUF1;
    STBC_WUFC20 = STBC_WUF20;
    STBC_WUFMSK0 = ~STBC_BUTTON_WAKE;
}

/*-------------------------------------------------------------------------------------------------
    STBC_DeepstopPending
-------------------------------------------------------------------------------------------------*/
uint8 STBC_DeepstopPending( void )
{
    return ( uint8 )( ( STBC_WUF0 & STBC_BUTTON_WAKE ) != 0UL );
}

/*-------------------------------------------------------------------------------------------------
    STBC_DisarmDeepstop
-------------------------------------------------------------------------------------------------*/
void STBC_DisarmDeepstop( void )
{
    STBC_WUFMSK0 = 0xFFFFFFFFUL;
    STBC_WUFC0 = STBC_WUF0;
}

/*-------------------------------------------------------------------------------------------------
    STBC_Deepstop
-------------------------------------------------------------------------------------------------*/
void    STBC_Deepstop   ( void )
{
    PROTCMD0 = _WRITE_PROTECT_COMMAND;
    STBC_STBC0PSC = STBC_DEEPSTOP;
    STBC_STBC0PSC = ~STBC_DEEPSTOP;
    STBC_STBC0PSC = STBC_DEEPSTOP;
    for ( ; ; )
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    STBC_Wakeup
-------------------------------------------------------------------------------------------------*/
void    STBC_Wakeup     ( void )
{
    if ( ( STBC_IOHOLD & 1UL ) != 0UL )
    {
        deepstopWakeup = 1U;
        PROTCMD0 = _WRITE_PROTECT_COMMAND;
        STBC_IOHOLD = 0UL;
        STBC_IOHOLD = ~0UL;
        STBC_IOHOLD = 0UL;
        if ( ( PROTS0 & 1UL ) != 0UL || ( STBC_IOHOLD & 1UL ) != 0UL )
        {
            KernelFail( );
        }
        STBC_DisarmDeepstop( );
    }
}

/*-------------------------------------------------------------------------------------------------
    STBC_WasDeepstopWakeup
-------------------------------------------------------------------------------------------------*/
uint8 STBC_WasDeepstopWakeup( void )
{
    return deepstopWakeup;
}
