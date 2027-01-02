/*-------------------------------------------------------------------------------------------------
    LAYER   :   APP
    FILE    :
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Supersonic sensor
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Debug.h"
#include "Kernel.h"
#include "LCD.h"
#include "RIIC.h"
#include "SR04.h"
#include "ThreadUDS.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define THREAD_UDS_INTERVAL_TICKS 100U
#define THREAD_UDS_LCD_ROW        1U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static SR04 threadUdsSensor;
static LCD *threadUdsDisplay;

/*-------------------------------------------------------------------------------------------------
    ThreadUDS_Configure
-------------------------------------------------------------------------------------------------*/
void ThreadUDS_Configure( LCD *lcd )
{
    threadUdsDisplay = lcd;
    SR04_Constructor( &threadUdsSensor );
}

/*-------------------------------------------------------------------------------------------------
    ThreadUDS
-------------------------------------------------------------------------------------------------*/
void ThreadUDS( void )
{
    uint32 start;
    uint32 elapsed;
    uint32 distance;
    uint32 result;
    uint32 lcdDistance;

    lcdDistance = 0xFFFFFFFFUL;
    for ( ; ; )
    {
        start = Kernel_GetTicks( );
        result = SR04_Measure( &threadUdsSensor, &distance );
        switch ( result )
        {
            case SR04_OK:
            break;
        case SR04_TIMEOUT:
        case SR04_OUT_OF_RANGE:
            distance = 0U;
            break;
        default:
            Kernel_Fail( );
            return;
        }
        if ( distance != lcdDistance )
        {
            lcdDistance = distance;
            if ( distance != 0U )
            {
                Debug_CPrintf( &threadUdsDisplay->vdi, THREAD_UDS_LCD_ROW, 0U, "UDS: %3lu cm         ", ( unsigned long )distance );
            }
            else
            {
                Debug_CPrintf( &threadUdsDisplay->vdi , THREAD_UDS_LCD_ROW , 0U , "UDS: --- cm         " );
            }
        }

        elapsed = Kernel_GetTicks( ) - start;
        if ( ( elapsed < THREAD_UDS_INTERVAL_TICKS )
          && ( Kernel_Wait( THREAD_UDS_INTERVAL_TICKS - elapsed ) != KERNEL_OK ) )
        {
            Kernel_Fail( );
            return;
        }
    }
}
