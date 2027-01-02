#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "type.h"
#include "BME.h"
#include "CSIH.h"
#include "Kernel.h"

static uint8 registers[ 256 ];
static uint8 page;
static uint8 stuck;
static uint32 transfers;
static uint32 failTransfer;
static uint32 resets;
static uint32 waits;

/*-------------------------------------------------------------------------------------------------
    CSIH_Transfer
-------------------------------------------------------------------------------------------------*/
uint32 CSIH_Transfer( CSIH *bus , const uint16 *transmit , uint16 *receive ,
                      uint16 size , uint32 timeoutTicks )
{
    uint8 command;
    uint8 address;
    uint8 value;

    assert( bus != NULL && size == 1U && timeoutTicks == 20U );
    transfers++;
    if ( transfers == failTransfer )
    {
        return CSIH_RESULT_TIMEOUT;
    }
    command = ( uint8 )( transmit[ 0 ] >> 8U );
    address = command & 0x7FU;
    value = ( uint8 )transmit[ 0 ];
    if ( ( command & 0x80U ) != 0U )
    {
        assert( value == 0xFFU );
        if ( address == 0x73U )
        {
            value = ( uint8 )( 0x05U | ( page != 0U ? 0x10U : 0U ) );
        }
        else
        {
            address |= page != 0U ? 0U : 0x80U;
            value = registers[ address ];
        }
        receive[ 0 ] = value;
        return CSIH_RESULT_OK;
    }
    if ( address == 0x73U )
    {
        assert( value == 0x05U || value == 0x15U );
        page = ( value & 0x10U ) != 0U ? 1U : 0U;
    }
    else
    {
        address |= page != 0U ? 0U : 0x80U;
        if ( address == 0xE0U )
        {
            assert( value == 0xB6U );
            page = 0U;
            resets++;
        }
        else
        {
            registers[ address ] = value;
            if ( address == 0x74U && value == 0x25U )
            {
                registers[ 0x1DU ] = 0x20U;
            }
        }
    }
    receive[ 0 ] = 0U;
    return CSIH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Wait
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_Wait( uint32 ticks )
{
    assert( ticks == 10U || ticks == 11U || ticks == 20U );
    waits++;
    if ( ( ticks == 20U ) && ( stuck == 0U ) )
    {
        registers[ 0x1DU ] = 0x80U;
    }
    return KERNEL_OK;
}

#include "../src/VDI/BME/BME.c"

/*-------------------------------------------------------------------------------------------------
    Put16
-------------------------------------------------------------------------------------------------*/
static void Put16( uint8 address , uint16 value )
{
    registers[ address ] = ( uint8 )value;
    registers[ address + 1U ] = ( uint8 )( value >> 8U );
}

/*-------------------------------------------------------------------------------------------------
    Put20
-------------------------------------------------------------------------------------------------*/
static void Put20( uint8 address , uint32 value )
{
    registers[ address ] = ( uint8 )( value >> 12U );
    registers[ address + 1U ] = ( uint8 )( value >> 4U );
    registers[ address + 2U ] = ( uint8 )( value << 4U );
}

/*-------------------------------------------------------------------------------------------------
    SetFixture
-------------------------------------------------------------------------------------------------*/
static void SetFixture( void )
{
    memset( registers , 0 , sizeof( registers ) );
    registers[ 0xD0U ] = 0x61U;
    Put16( 0xE9U , 27504U );
    Put16( 0x8AU , 26435U );
    registers[ 0x8CU ] = 3U;
    Put16( 0x8EU , 36477U );
    Put16( 0x90U , ( uint16 )-10685 );
    registers[ 0x92U ] = 88U;
    Put16( 0x94U , 3024U );
    Put16( 0x96U , 2855U );
    registers[ 0x99U ] = 30U;
    registers[ 0x98U ] = ( uint8 )-100;
    Put16( 0x9CU , ( uint16 )-14600 );
    Put16( 0x9EU , 6000U );
    registers[ 0xA0U ] = 30U;
    registers[ 0xE1U ] = 62U;
    registers[ 0xE2U ] = 0x8EU;
    registers[ 0xE3U ] = 46U;
    registers[ 0xE4U ] = 0U;
    registers[ 0xE5U ] = 45U;
    registers[ 0xE6U ] = 20U;
    registers[ 0xE7U ] = 120U;
    registers[ 0xE8U ] = ( uint8 )-100;
    Put20( 0x1FU , 415148UL );
    Put20( 0x22U , 519888UL );
    registers[ 0x25U ] = ( uint8 )( 22000U >> 8U );
    registers[ 0x26U ] = ( uint8 )22000U;
    page = 1U;
    transfers = 0U;
    failTransfer = 0U;
    resets = 0U;
    waits = 0U;
    stuck = 0U;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    CSIH bus;
    BME sensor;
    BME_Sample sample = { -1 , 2U , 3U };

    SetFixture( );
    BME_Constructor( &sensor , &bus );
    assert( BME_Measure( &sensor , &sample ) == BME_NOT_INITIALIZED );
    assert( BME_Initialize( &sensor ) == BME_OK );
    assert( resets == 1U && page == 1U );
    assert( registers[ 0x71U ] == 0U && registers[ 0x72U ] == 1U );
    assert( registers[ 0x74U ] == 0x24U && registers[ 0x75U ] == 0U );
    assert( BME_Measure( &sensor , &sample ) == BME_OK );
    assert( sample.temperature == 2516 );
    assert( sample.pressure == 99265UL );
    assert( sample.humidity == 51661UL );

    Put20( 0x22U , 350000UL );
    assert( BME_Measure( &sensor , &sample ) == BME_OK );
    assert( sample.temperature == -2838 );
    Put20( 0x22U , 519888UL );
    registers[ 0x25U ] = ( uint8 )( 30000U >> 8U );
    registers[ 0x26U ] = ( uint8 )30000U;
    assert( BME_Measure( &sensor , &sample ) == BME_OK );
    assert( sample.humidity == 100000UL );

    stuck = 1U;
    sample.temperature = -1;
    sample.pressure = 2U;
    sample.humidity = 3U;
    assert( BME_Measure( &sensor , &sample ) == BME_TIMEOUT );
    assert( sample.temperature == -1 && sample.pressure == 2U && sample.humidity == 3U );
    assert( BME_Measure( &sensor , &sample ) == BME_NOT_INITIALIZED );

    SetFixture( );
    registers[ 0xD0U ] = 0U;
    assert( BME_Initialize( &sensor ) == BME_DEVICE_ERROR );
    assert( BME_Measure( &sensor , &sample ) == BME_NOT_INITIALIZED );

    SetFixture( );
    Put16( 0x8EU , 0U );
    assert( BME_Initialize( &sensor ) == BME_CALIBRATION_ERROR );
    assert( BME_Measure( &sensor , &sample ) == BME_NOT_INITIALIZED );

    SetFixture( );
    failTransfer = 4U;
    assert( BME_Initialize( &sensor ) == BME_BUS_ERROR );
    assert( sensor.busResult == CSIH_RESULT_TIMEOUT );
    assert( BME_Measure( &sensor , &sample ) == BME_NOT_INITIALIZED );
    return 0;
}
