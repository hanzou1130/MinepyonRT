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
static uint8 eventInitialized;
static uint8 intpStage;
static uint8 interruptSignals;
static uint8 released;
static uint8 deepstopWakeup;
static uint8 wakeupDisplays;
static ICU_Callback buttonCallback;
static void * buttonContext;

uint32 Kernel_ArchLock( void )
{
    return 0U;
}

void Kernel_ArchUnlock( uint32 psw )
{
    ( void )psw;
}

void STBC_ArmDeepstop( void )
{
}

void STBC_DisarmDeepstop( void )
{
}

uint8 STBC_WasDeepstopWakeup( void )
{
    return deepstopWakeup;
}

ICU_Result ICU_GetRF( uint16 channel, uint8 *pending )
{
    assert( channel == BUTTON_ICU_CHANNEL );
    *pending = 0U;
    return ICU_RESULT_OK;
}

void RIIC_Constructor( RIIC * device, uint8 unit )
{
    assert( device == & lcdBus && unit == UNIT1 );
}

uint32 RIIC_Initialize( RIIC * device, uint32 clockHz )
{
    assert( device == & lcdBus && clockHz == I2C_CLOCK_HZ );
    return RIIC_RESULT_OK;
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

void LCD_Constructor( LCD2004 * device, RIIC * riic, uint8 address )
{
    assert( device == & lcd && riic == & lcdBus && address == LCD_ADDRESS );
}

uint32 LCD_Initialize( LCD2004 * device )
{
    assert( device == & lcd && lcdLocked != 0U );
    initialized = 1U;
    return RIIC_RESULT_OK;
}

uint32 LCD_Transmit( LCD2004 * device, uint8 row, const char * text )
{
    static const char * labels[ ] = { "MinepyonRT", "THREAD A: ", "THREAD B: " };
    assert( device == & lcd && lcdLocked != 0U && initialized != 0U && row == labelCount );
    assert( labelCount < 3U && strcmp( text, labels[ labelCount ] ) == 0 );
    labelCount ++;
    return RIIC_RESULT_OK;
}

uint32 LCD_WriteStringAt( LCD2004 * device, uint8 row, uint8 column, const char * text )
{
    assert( device == & lcd && lcdLocked != 0U && deepstopWakeup != 0U && labelCount == 3U );
    assert( row == 3U && column == 0U && strcmp( text, "WAKEUP  " ) == 0 );
    wakeupDisplays++;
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

void Kernel_Constructor( Kernel_Event * event )
{
    assert( initialized == 0U );
    Kernel_EventInit( event );
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventInit
-------------------------------------------------------------------------------------------------*/
void Kernel_EventInit( Kernel_Event * event )
{
    assert( event == & buttonEvent );
    eventInitialized = 1U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventSignalFromISR
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventSignalFromISR( Kernel_Event * event )
{
    assert( event == & buttonEvent && eventInitialized != 0U );
    interruptSignals ++;
    event->signaled = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EventWait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_EventWait( Kernel_Event * event, uint32 timeout )
{
    assert( event == & buttonEvent && timeout == KERNEL_EVENT_WAIT_FOREVER );
    assert( intpStage == 5U && initialized != 0U && event->signaled != 0U );
    longjmp( startupJump, 2 );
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
    assert( eventInitialized != 0U && intpStage == 0U );
    intpStage = 1U;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Initialize
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Initialize( INTP * device )
{
    assert( device == & button && intpStage == 1U );
    intpStage = 2U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetSense
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetSense( INTP * device, ICU_ExternalSense sense )
{
    assert( device == & button && sense == ICU_EXT_SENSE_BOTH_EDGE && intpStage == 2U );
    intpStage = 3U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetCallback
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetCallback( INTP * device, ICU_Callback callback, void * context )
{
    assert( device == & button && callback == ButtonInterrupt && intpStage == 3U );
    assert( context == & buttonEvent );
    buttonCallback = callback;
    buttonContext = context;
    intpStage = 4U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Enable
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Enable( INTP * device )
{
    assert( device == & button && intpStage == 4U && buttonCallback != NULL );
    intpStage = 5U;
    buttonCallback( buttonContext );
    return INTP_RESULT_OK;
}

INTP_Result INTP_Disable( INTP * device )
{
    assert( device == &button );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Read
-------------------------------------------------------------------------------------------------*/
PORT_Result PORT_Read( PORT * port, PORT_Level * level )
{
    assert( port == INTP_AsPort( & button ) && ( intpStage == 4U || intpStage == 5U ) );
    * level = PORT_LEVEL_HIGH;
    return PORT_RESULT_OK;
}

uint32 Kernel_Create( Kernel_Thread entry, uint8 priority )
{
    assert( createdCount == 0U && entry == InitializeLcd && priority == 0U );
    created[ createdCount ] = entry;
    priorities[ createdCount ] = priority;
    createdCount ++;
    return KERNEL_OK;
}

uint32 Kernel_CreateDeferred( Kernel_Thread entry, uint8 priority )
{
    assert( createdCount > 0U && createdCount < 5U && priority == 1U );
    created[ createdCount ] = entry;
    priorities[ createdCount ] = priority;
    createdCount ++;
    return KERNEL_OK;
}

uint32 Kernel_ReleaseDeferred( void )
{
    assert( initialized != 0U && labelCount == 3U && lcdLocked == 0U && released == 0U );
    released = 1U;
    return KERNEL_OK;
}

uint32 KernelStart( void )
{
    assert( initialized == 0U && labelCount == 0U && intpStage == 0U && released == 0U );
    longjmp( startupJump, 1 );
}

uint32 Kernel_Wait( uint32 ticks )
{
    ( void )ticks;
    return KERNEL_OK;
}

void Kernel_Deepstop( struct RLIN3 * device, struct RIIC * riic )
{
    assert( device == & usb && riic == & lcdBus );
}

void Kernel_Wakeup( struct RLIN3 * device, struct RIIC * riic )
{
    assert( device == & usb && riic == & lcdBus );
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

uint32 RIIC_Resume( RIIC * device )
{
    assert( device == & lcdBus );
    return RIIC_RESULT_OK;
}

void KernelFail( void )
{
    assert( 0 );
}

int main( void )
{
    Kernel_Constructor( & buttonEvent );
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
    assert( initialized != 0U && labelCount == 3U && lcdLocked == 0U && released != 0U );
    assert( wakeupDisplays == 0U );
    labelCount = 0U;
    released = 0U;
    deepstopWakeup = 1U;
    created[ 0 ]( );
    assert( wakeupDisplays == 1U && released != 0U );
    if ( setjmp( startupJump ) == 0 )
    {
        created[ 4 ]( );
        assert( 0 );
    }
    assert( intpStage == 5U && interruptSignals == 1U );
    return 0;
}
