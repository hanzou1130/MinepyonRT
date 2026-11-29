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
#define I2C_CLOCK_HZ        100000UL

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static volatile uint32_t counterA;
static volatile uint32_t counterB;

/*-------------------------------------------------------------------------------------------------
    TestThread
-------------------------------------------------------------------------------------------------*/
static void ThreadA( void )
{
    for ( ; ; )
    {
        counterA++;
    }
}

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
static void FormatCounter( char *line , char thread , uint32_t value )
{
    static const char digits[] = "0123456789ABCDEF";
    uint8_t i;

    line[0] = 'T';
    line[1] = 'H';
    line[2] = 'R';
    line[3] = 'E';
    line[4] = 'A';
    line[5] = 'D';
    line[6] = ' ';
    line[7] = thread;
    line[8] = ':';
    line[9] = ' ';
    for (  i = 0U ; i < 8U ; i++ )
    {
        line[10U + i] = digits[ (value >> (28U - 4U * i)) & 0xFU ];
    }
    line[18] = '\0';
}

/*-------------------------------------------------------------------------------------------------
    DisplayThread
-------------------------------------------------------------------------------------------------*/
static void DisplayThread( void )
{
    char line[ 19 ];

    for ( ; ; )
    {
        FormatCounter(line, 'A', counterA);
        if (LCD_WriteString(1U, line) != RIIC_RESULT_OK)
        {
            return;
        }
        FormatCounter(line, 'B', counterB);
        if (LCD_WriteString(2U, line) != RIIC_RESULT_OK)
        {
            return;
        }
        if (Kernel_Sleep(200U) != KERNEL_OK)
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
    static const uint8_t candidates[2] = { 0x27U, 0x3FU };
    static const uint8_t probe = 0x08U;
    uint8_t i;
    uint8_t address = 0U;
    RIIC_Result result;

    RIIC0_Initialize(I2C_CLOCK_HZ);

    for (i = 0U; i < 2U; i++)
    {
        result = RIIC0_Write(candidates[i], &probe, 1U);
        if (result == RIIC_RESULT_OK)
        {
            address = candidates[i];
            break;
        }
        if (result != RIIC_RESULT_NACK)
        {
            break;
        }
    }

    if (address == 0U)
    {
        for (;;)
        {
        }
    }

    if ((LCD_Initialize(address) != RIIC_RESULT_OK) ||
        (LCD_WriteString(0U, "MinepyonRT" ) != RIIC_RESULT_OK) )
    {
        for (;;)
        {
        }
    }

    Kernel_Init();
    if ( ( Kernel_Create( DisplayThread , 0U ) != KERNEL_OK) ||
         ( Kernel_Create( ThreadA       , 1U ) != KERNEL_OK) ||
         ( Kernel_Create( ThreadB       , 1U ) != KERNEL_OK) ||
         ( Kernel_Start ( ) != KERNEL_OK))
    {
        for (;;)
        {
        }
    }

    for (;;)
    {
    }
}
