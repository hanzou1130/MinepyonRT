/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stdio.h>
#include "type.h"
#include "ENC.h"
#include "Kernel.h"
#include "LCD.h"
#include "PORT.h"
#include "STBC.h"
#include "ThreadENC.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define THREAD_ENC_INTERVAL_TICKS    10U
#define THREAD_ENC_LCD_ROW           3U
#define THREAD_ENC_COUNTS_PER_NOTCH  4U
#define THREAD_ENC_RETENTION_MAGIC   0x454E4331UL
#define THREAD_ENC_LED_PORT          11U
#define THREAD_ENC_LED_BLUE_PIN      5U

/*-------------------------------------------------------------------------------------------------
    ThreadENC_RetentionState
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint32 magic;
    uint32 counter;
    int32 displayCount;
    int32 countRemainder;
    uint32 checksum;
} ThreadENC_RetentionState;

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
extern volatile ThreadENC_RetentionState ThreadENC_Retention;
static ENC threadEncoder;
static PORT threadEncLed;
static LCD *threadEncDisplay;
static volatile int32 threadEncCount;
static volatile uint8 threadEncCountValid;

/*-------------------------------------------------------------------------------------------------
    ThreadENC_RetentionChecksum
-------------------------------------------------------------------------------------------------*/
static uint32 ThreadENC_RetentionChecksum( uint16 count, int32 displayCount, int32 countRemainder )
{
    uint32 checksum;

    checksum = 2166136261UL;
    checksum = ( checksum ^ ( uint32 )count ) * 16777619UL;
    checksum = ( checksum ^ ( uint32 )displayCount ) * 16777619UL;
    checksum = ( checksum ^ ( uint32 )countRemainder ) * 16777619UL;
    return checksum;
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_LoadRetention
-------------------------------------------------------------------------------------------------*/
static uint8 ThreadENC_LoadRetention( uint16 *count, int32 *displayCount, int32 *countRemainder )
{
    uint32 retainedCount;
    int32 retainedDisplayCount;
    int32 retainedCountRemainder;
    uint32 checksum;

    if ( ThreadENC_Retention.magic != THREAD_ENC_RETENTION_MAGIC )
    {
        return 0U;
    }
    retainedCount = ThreadENC_Retention.counter;
    retainedDisplayCount = ThreadENC_Retention.displayCount;
    retainedCountRemainder = ThreadENC_Retention.countRemainder;
    checksum = ThreadENC_Retention.checksum;
    if ( ( retainedCount > 0xFFFFUL )
         || ( retainedCountRemainder <= -( int32 )THREAD_ENC_COUNTS_PER_NOTCH )
         || ( retainedCountRemainder >= ( int32 )THREAD_ENC_COUNTS_PER_NOTCH )
         || ( checksum != ThreadENC_RetentionChecksum( ( uint16 )retainedCount,
                                                        retainedDisplayCount,
                                                        retainedCountRemainder ) ) )
    {
        return 0U;
    }
    *count = ( uint16 )retainedCount;
    *displayCount = retainedDisplayCount;
    *countRemainder = retainedCountRemainder;
    return 1U;
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_ClearRetention
-------------------------------------------------------------------------------------------------*/
static void ThreadENC_ClearRetention( void )
{
    Kernel_DI( );
    ThreadENC_Retention.magic = 0U;
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_SaveRetention
-------------------------------------------------------------------------------------------------*/
static void ThreadENC_SaveRetention( uint16 count, int32 displayCount, int32 countRemainder )
{
    uint32 checksum = ThreadENC_RetentionChecksum( count, displayCount, countRemainder );

    Kernel_DI( );
    ThreadENC_Retention.magic = 0U;
    ThreadENC_Retention.counter = ( uint32 )count;
    ThreadENC_Retention.displayCount = displayCount;
    ThreadENC_Retention.countRemainder = countRemainder;
    ThreadENC_Retention.checksum = checksum;
    ThreadENC_Retention.magic = THREAD_ENC_RETENTION_MAGIC;
    threadEncCount = displayCount;
    threadEncCountValid = 1U;
    Kernel_EI( );
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Report
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Report( void ( *transmit )( const char *text ) )
{
    char message[ 24 ];
    int32 count;
    uint8 valid;

    Kernel_DI( );
    count = threadEncCount;
    valid = threadEncCountValid;
    Kernel_EI( );
    if ( valid != 0U )
    {
        sprintf( message , "ENC: %+ld\r\n" , ( long )count );
        transmit( message );
    }
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadENC_Configure( LCD *lcd )
{
    threadEncDisplay = lcd;
}

/*-------------------------------------------------------------------------------------------------
    ThreadENC
-------------------------------------------------------------------------------------------------*/
void ThreadENC( void )
{
    uint16 count;
    uint16 previousCount;
    int32 countDifference;
    int32 countRemainder;
    int32 displayCount;
    int32 lcdCount;

    previousCount = 0U;
    countRemainder = 0;
    displayCount = 0;
    if ( STBC_WasDeepstopWakeup( ) != 0U )
    {
        if ( ThreadENC_LoadRetention( &previousCount, &displayCount, &countRemainder ) == 0U )
        {
            ThreadENC_ClearRetention( );
        }
    }
    else
    {
        ThreadENC_ClearRetention( );
    }

    PORT_Constructor  ( &threadEncLed , THREAD_ENC_LED_PORT , THREAD_ENC_LED_BLUE_PIN , PORT_OUTPUT );
    PORT_Write        ( &threadEncLed , PORT_LEVEL_LOW );
    PORT_SetMode      ( &threadEncLed , PORT_MODE_GPIO );
    PORT_SetDirection ( &threadEncLed , PORT_OUTPUT );
    ENC_Constructor   ( &threadEncoder );
    if ( ENC_Initialize( &threadEncoder, previousCount ) != ENC_RESULT_OK )
    {
        Kernel_Fail( );
        return;
    }
    if ( ENC_Start( &threadEncoder ) != ENC_RESULT_OK )
    {
        ENC_Destructor( &threadEncoder );
        Kernel_Fail( );
        return;
    }
    PORT_Write( &threadEncLed , PORT_LEVEL_HIGH );
    lcdCount = displayCount + 1;

    for ( ; ; )
    {
        if ( ENC_GetCount( &threadEncoder, &count ) != ENC_RESULT_OK )
        {
            PORT_Write( &threadEncLed , PORT_LEVEL_LOW );
            ENC_Destructor( &threadEncoder );
            Kernel_Fail( );
            return;
        }
        countDifference = ( int32 )count - ( int32 )previousCount;
        if ( countDifference > 0x7FFF )
        {
            countDifference -= 0x10000L;
        }
        else if ( countDifference < -0x8000 )
        {
            countDifference += 0x10000L;
        }
        previousCount = count;
        countRemainder -= countDifference;
        displayCount += countRemainder / ( int32 )THREAD_ENC_COUNTS_PER_NOTCH;
        countRemainder %= ( int32 )THREAD_ENC_COUNTS_PER_NOTCH;
        ThreadENC_SaveRetention( previousCount, displayCount, countRemainder );
        if ( displayCount != lcdCount )
        {
            lcdCount = displayCount;
            if ( LCD_Cprintf( threadEncDisplay, THREAD_ENC_LCD_ROW, 0U,
                              "ENC: %+ld ", ( long )displayCount ) != RIIC_RESULT_OK )
            {
                PORT_Write( &threadEncLed , PORT_LEVEL_LOW );
                ENC_Destructor( &threadEncoder );
                Kernel_Fail( );
                return;
            }
        }
        if ( Kernel_Wait( THREAD_ENC_INTERVAL_TICKS ) != KERNEL_OK )
        {
            PORT_Write( &threadEncLed , PORT_LEVEL_LOW );
            ENC_Destructor( &threadEncoder );
            Kernel_Fail( );
            return;
        }
    }
}
