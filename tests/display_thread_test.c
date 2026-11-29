#include <assert.h>
#include <string.h>

#define main firmware_main
#include "../src/APP/main.c"
#undef main

static unsigned int labelCalls;
static unsigned int valueCalls;
static unsigned int sleepCalls;

RIIC_Result LCD_WriteString( uint8 row, const char * text )
{
    if ( labelCalls == 0U )
    {
        assert( row == 1U && strcmp( text, "THREAD A: " ) == 0 );
    }
    else
    {
        assert( labelCalls == 1U && row == 2U && strcmp( text, "THREAD B: " ) == 0 );
    }
    labelCalls ++;
    return RIIC_RESULT_OK;
}

RIIC_Result LCD_WriteStringAt( uint8 row, uint8 column, const char * text )
{
    assert( labelCalls == 2U && column == 10U );
    if ( ( valueCalls % 2U ) == 0U )
    {
        assert( row == 1U && strcmp( text, "1234ABCD" ) == 0 );
    }
    else
    {
        assert( row == 2U && strcmp( text, "00000002" ) == 0 );
    }
    valueCalls ++;
    return RIIC_RESULT_OK;
}

Kernel_Result KernelSleep( uint32 ticks )
{
    assert( ticks == 200U );
    sleepCalls ++;
    return sleepCalls < 2U ? KERNEL_OK : KERNEL_INVALID;
}

void RIIC0_Initialize( uint32 clockHz ) { ( void )clockHz; }
RIIC_Result RIIC0_Write( uint8 address7, const uint8 * data, uint16 size )
{
    ( void )address7; ( void )data; ( void )size;
    return RIIC_RESULT_OK;
}
RIIC_Result LCD_Initialize( uint8 address7 ) { ( void )address7; return RIIC_RESULT_OK; }
void Kernel_Init( void ) {}
Kernel_Result Kernel_Create( Kernel_Thread entry, uint8 priority )
{
    ( void )entry; ( void )priority;
    return KERNEL_OK;
}
Kernel_Result KernelStart( void ) { return KERNEL_INVALID; }
void KernelFail( void ) { assert( 0 ); }

int main( void )
{
    counterA = 0x1234ABCDUL;
    counterB = 2UL;
    DisplayThread( );
    assert( labelCalls == 2U && valueCalls == 4U && sleepCalls == 2U );
    return 0;
}
