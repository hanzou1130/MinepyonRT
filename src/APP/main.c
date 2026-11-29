/*-------------------------------------------------------------------------------------------------
    LAYER   :   APP
    FILE    :   Main.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   MCAL
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "LCD2004.h"
#include    "RIIC.h"
#include    "Kernel/Kernel.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define I2C_CLOCK_HZ        555556UL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static volatile uint32 counterA;
static volatile uint32 counterB;

/*-------------------------------------------------------------------------------------------------
    ThreadA
-------------------------------------------------------------------------------------------------*/
static void ThreadA( void )
{
    for ( ; ; )
    {
        counterA++;
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadB
-------------------------------------------------------------------------------------------------*/
static void ThreadB( void )
{
    for ( ; ; )
    {
        counterB++;
    }
}

/*-------------------------------------------------------------------------------------------------
    FormatCounter
-------------------------------------------------------------------------------------------------*/
static void FormatCounter( char * line, uint32 value )
{
    static const char digits[ ] = "0123456789ABCDEF";
    uint8 i;

    for ( i = 0U; i < 8U; i ++ )
    {
        line[ i ] = digits[ ( value >> ( 28U - 4U * i ) ) & 0xFU ];
    }
    line[ 8 ] = '\0';
}

/*-------------------------------------------------------------------------------------------------
    DisplayThread
-------------------------------------------------------------------------------------------------*/
static void DisplayThread( void )
{
    char line[ 9 ];

    LCD_WriteString ( 1U, "THREAD A: " );
    LCD_WriteString ( 2U, "THREAD B: " );

    for ( ; ; )
    {
        FormatCounter       ( line  , counterA   );
        LCD_WriteStringAt   ( 1U    , 10U , line );
        FormatCounter       ( line  , counterB   );
        LCD_WriteStringAt   ( 2U    , 10U , line );

        if ( KernelSleep( 200U ) != KERNEL_OK )
        {
            return;
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
void    main( void )
{
    static const uint8 candidates[ 2 ] = { 0x27U, 0x3FU };
    static const uint8 probe = 0x08U;
    uint8 i;
    uint8 address = 0U;
    RIIC_Result result;

    RIIC0_Initialize( I2C_CLOCK_HZ );

    for ( i = 0U; i < 2U; i++ )
    {
        result = RIIC0_Write( candidates[ i ], &probe, 1U );
        if ( result == RIIC_RESULT_OK )
        {
            address = candidates[ i ];
            break;
        }
        if ( result != RIIC_RESULT_NACK )
        {
            break;
        }
    }

    if ( address == 0U )
    {
        KernelFail( );
    }

    if ( LCD_Initialize( address ) != RIIC_RESULT_OK )
    {
      KernelFail( );
    }
    LCD_WriteString( 0U, "MinepyonRT" );

    Kernel_Init( );
    if ( ( Kernel_Create( DisplayThread , 0U ) != KERNEL_OK ) ||
         ( Kernel_Create( ThreadA       , 1U ) != KERNEL_OK ) ||
         ( Kernel_Create( ThreadB       , 1U ) != KERNEL_OK ) ||
         ( KernelStart  ( ) != KERNEL_OK ) )
    {
      KernelFail( );
    }

    for ( ; ; )
    {
    }
}
