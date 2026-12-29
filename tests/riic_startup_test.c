#include <assert.h>
#include <setjmp.h>
#include <string.h>

#include "type.h"
#include "Debug.h"
#include "Kernel.h"
#include "LCD2004.h"
#include "Mutex.h"
#include "RIIC.h"
#include "RLIN3.h"

#define main firmware_main
#include "../src/APP/main.c"
#undef main

static jmp_buf startupJump;
static Kernel_Thread created[ 5 ];
static uint8 priorities[ 5 ];
static uint8 createdCount;
static uint8 lcdLocked;
static uint8 initialized;
static uint8 labelCount;

void RIIC0_Initialize( uint32 clockHz )
{
    assert( clockHz == I2C_CLOCK_HZ );
}

void RLIN3_Constructor( RLIN3 * device, uint8 unit )
{
    assert( device == & usb && unit == UNIT0 );
}

void Debug_Constructor( Debug * object, VDI * device )
{
    assert( object == & UsbDebug && device == & usb.vdi );
}

uint32 Debug_Transmit( Debug * object, const char * text )
{
    ( void )object;
    ( void )text;
    return VDI_OK;
}

uint32 Debug_Receive( Debug * object, char * text, uint32 size )
{
    ( void )object;
    ( void )text;
    ( void )size;
    return VDI_OK;
}

RIIC_Result LCD_Initialize( uint8 address )
{
    assert( lcdLocked != 0U && address == LCD_ADDRESS );
    initialized = 1U;
    return RIIC_RESULT_OK;
}

RIIC_Result LCD_Transmit( uint8 row, const char * text )
{
    static const char * labels[ ] = { "MinepyonRT", "THREAD A: ", "THREAD B: " };
    assert( lcdLocked != 0U && initialized != 0U && row == labelCount );
    assert( labelCount < 3U && strcmp( text, labels[ labelCount ] ) == 0 );
    labelCount ++;
    return RIIC_RESULT_OK;
}

RIIC_Result LCD_WriteStringAt( uint8 row, uint8 column, const char * text )
{
    ( void )row;
    ( void )column;
    ( void )text;
    return RIIC_RESULT_OK;
}

uint32 MutexLock( Mutex * mutex )
{
    assert( mutex == & lcdStartupMutex && lcdLocked == 0U );
    lcdLocked = 1U;
    return KERNEL_OK;
}

uint32 MutexUnlock( Mutex * mutex )
{
    assert( mutex == & lcdStartupMutex && lcdLocked != 0U );
    lcdLocked = 0U;
    return KERNEL_OK;
}

void Kernel_Init( void )
{
    assert( initialized == 0U );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    assert( event == & buttonEvent );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    assert( event == & buttonEvent );
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeout )
{
    ( void )event;
    ( void )timeout;
    return KERNEL_TIMEOUT;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    return 0U;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Constructor
-------------------------------------------------------------------------------------------------*/
void INTP_Constructor( INTP * device, uint8 port, uint8 pin, uint8 channel, uint16 icu )
{
    assert( device == & button && port == 8U && pin == 2U && channel == 6U && icu == 128U );
}

/*-------------------------------------------------------------------------------------------------
    INTP_Initialize
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Initialize( INTP * device )
{
    assert( device == & button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetSense
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetSense( INTP * device, ICU_ExternalSense sense )
{
    assert( device == & button && sense == ICU_EXT_SENSE_BOTH_EDGE );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetCallback
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetCallback( INTP * device, ICU_Callback callback )
{
    assert( device == & button && callback == ButtonInterrupt );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Enable
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Enable( INTP * device )
{
    assert( device == & button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Read
-------------------------------------------------------------------------------------------------*/
PORT_Result PORT_Read( PORT * port, PORT_Level * level )
{
    assert( port == INTP_AsPort( & button ) );
    * level = PORT_LEVEL_HIGH;
    return PORT_RESULT_OK;
}

uint32 Kernel_Create( Kernel_Thread entry, uint8 priority )
{
    assert( createdCount < 5U );
    created[ createdCount ] = entry;
    priorities[ createdCount ] = priority;
    createdCount ++;
    return KERNEL_OK;
}

uint32 KernelStart( void )
{
    assert( initialized == 0U && labelCount == 0U );
    longjmp( startupJump, 1 );
}

uint32 Kernel_Wait( uint32 ticks )
{
    ( void )ticks;
    return KERNEL_OK;
}

uint32 Kernel_Sleep( struct RLIN3 * device )
{
    assert( device == & usb );
    return KERNEL_OK;
}

uint32 Kernel_ResumeLedTimer( void )
{
    return KERNEL_OK;
}

uint32 RLIN3_Resume( RLIN3 * device )
{
    assert( device == & usb );
    return VDI_OK;
}

RIIC_Result RIIC0_Resume( void )
{
    return RIIC_RESULT_OK;
}

void KernelFail( void )
{
    assert( 0 );
}

int main( void )
{
    if ( setjmp( startupJump ) == 0 )
    {
        firmware_main( );
    }
    assert( createdCount == 5U );
    assert( created[ 0 ] == InitializeLcd && priorities[ 0 ] == 0U );
    assert( created[ 1 ] == ThreadA && priorities[ 1 ] == 1U );
    assert( created[ 2 ] == ThreadB && priorities[ 2 ] == 1U );
    assert( created[ 3 ] == ThreadC && priorities[ 3 ] == 1U );
    assert( created[ 4 ] == ThreadINT && priorities[ 4 ] == 1U );
    created[ 0 ]( );
    assert( initialized != 0U && labelCount == 3U && lcdLocked == 0U );
    WaitForLcdStartup( );
    assert( lcdLocked == 0U );
    return 0;
}
