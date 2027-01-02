/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "BME.h"
#include "CSIH.h"
#include "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define BME_SPI_TIMEOUT_TICKS       20U
#define BME_RESET_DELAY_TICKS       11U
#define BME_MEASUREMENT_DELAY_TICKS 20U
#define BME_POLL_DELAY_TICKS        10U
#define BME_POLL_LIMIT              10U
#define BME_REGISTER_STATUS         0x73U
#define BME_REGISTER_CHIP_ID        0xD0U
#define BME_REGISTER_RESET          0xE0U
#define BME_REGISTER_CONTROL_GAS    0x71U
#define BME_REGISTER_CONTROL_HUM    0x72U
#define BME_REGISTER_CONTROL_MEAS   0x74U
#define BME_REGISTER_CONFIG         0x75U
#define BME_REGISTER_MEAS_STATUS    0x1DU
#define BME_REGISTER_PRESSURE       0x1FU
#define BME_REGISTER_COEFF1         0x8AU
#define BME_REGISTER_COEFF2         0xE1U
#define BME_PAGE_BIT                0x10U
#define BME_CONTROL_SLEEP           0x24U
#define BME_CONTROL_FORCED          0x25U

/*-------------------------------------------------------------------------------------------------
    BME_Transfer
-------------------------------------------------------------------------------------------------*/
static uint32 BME_Transfer( BME *this , uint8 address , uint8 data , uint8 read , uint8 *received )
{
    uint16 transmit;
    uint16 receive;

    transmit = ( uint16 )( ( ( uint16 )( address | ( read != 0U ? 0x80U : 0U ) ) << 8U ) | data );
    this->busResult = CSIH_Transfer( this->bus , &transmit , &receive , 1U , BME_SPI_TIMEOUT_TICKS );
    if ( this->busResult != CSIH_RESULT_OK )
    {
        this->initialized = 0U;
        return BME_BUS_ERROR;
    }
    if ( received != NULL )
    {
        *received = ( uint8 )receive;
    }
    return BME_OK;
}

/*-------------------------------------------------------------------------------------------------
    BME_SelectPage
-------------------------------------------------------------------------------------------------*/
static uint32 BME_SelectPage( BME *this , uint8 address )
{
    uint8 page;
    uint8 status;
    uint32 result;

    page = ( address & 0x80U ) != 0U ? 0U : 1U;
    if ( page == this->page )
    {
        return BME_OK;
    }
    result = BME_Transfer( this , BME_REGISTER_STATUS , 0xFFU , 1U , &status );
    if ( result != BME_OK )
    {
        return result;
    }
    status = ( uint8 )( status & ( uint8 )~BME_PAGE_BIT );
    if ( page != 0U )
    {
        status |= BME_PAGE_BIT;
    }
    result = BME_Transfer( this , BME_REGISTER_STATUS , status , 0U , NULL );
    if ( result == BME_OK )
    {
        this->page = page;
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    BME_ReadRegister
-------------------------------------------------------------------------------------------------*/
static uint32 BME_ReadRegister( BME *this , uint8 address , uint8 *value )
{
    uint32 result;

    result = BME_SelectPage( this , address );
    if ( result != BME_OK )
    {
        return result;
    }
    return BME_Transfer( this , ( uint8 )( address & 0x7FU ) , 0xFFU , 1U , value );
}

/*-------------------------------------------------------------------------------------------------
    BME_WriteRegister
-------------------------------------------------------------------------------------------------*/
static uint32 BME_WriteRegister( BME *this , uint8 address , uint8 value )
{
    uint32 result;

    result = BME_SelectPage( this , address );
    if ( result != BME_OK )
    {
        return result;
    }
    return BME_Transfer( this , ( uint8 )( address & 0x7FU ) , value , 0U , NULL );
}

/*-------------------------------------------------------------------------------------------------
    BME_Unsigned16
-------------------------------------------------------------------------------------------------*/
static uint16 BME_Unsigned16( const uint8 *bytes )
{
    return ( uint16 )( ( uint16 )bytes[ 0 ] | ( ( uint16 )bytes[ 1 ] << 8U ) );
}

/*-------------------------------------------------------------------------------------------------
    BME_Signed8
-------------------------------------------------------------------------------------------------*/
static int32 BME_Signed8( uint8 value )
{
    return value < 0x80U ? ( int32 )value : ( int32 )value - 256;
}

/*-------------------------------------------------------------------------------------------------
    BME_Signed16
-------------------------------------------------------------------------------------------------*/
static int32 BME_Signed16( const uint8 *bytes )
{
    uint16 value;

    value = BME_Unsigned16( bytes );
    return value < 0x8000U ? ( int32 )value : ( int32 )value - 65536L;
}

/*-------------------------------------------------------------------------------------------------
    BME_Compensate
-------------------------------------------------------------------------------------------------*/
static uint32 BME_Compensate( const BME *this , const uint8 *raw , BME_Sample *sample )
{
    const uint8 *a = this->coefficients1;
    const uint8 *b = this->coefficients2;
    uint32 rawTemperature;
    uint32 rawPressure;
    uint32 rawHumidity;
    double temperatureOffset;
    double fineTemperature;
    double temperature;
    double pressureOffset;
    double pressureScale;
    double pressure;
    double humidityOffset;
    double humidityScale;
    double humidity;

    rawPressure = ( ( uint32 )raw[ 0 ] << 12U ) | ( ( uint32 )raw[ 1 ] << 4U ) | ( raw[ 2 ] >> 4U );
    rawTemperature = ( ( uint32 )raw[ 3 ] << 12U ) | ( ( uint32 )raw[ 4 ] << 4U ) | ( raw[ 5 ] >> 4U );
    rawHumidity = ( ( uint32 )raw[ 6 ] << 8U ) | raw[ 7 ];

    temperatureOffset = ( double )rawTemperature / 16384.0 - ( double )BME_Unsigned16( &b[ 8 ] ) / 1024.0;
    fineTemperature = temperatureOffset * ( double )BME_Signed16( &a[ 0 ] )
                    + temperatureOffset * temperatureOffset * ( double )BME_Signed8( a[ 2 ] ) / 4.0;
    temperature = fineTemperature / 5120.0;

    pressureOffset = fineTemperature / 2.0 - 64000.0;
    pressureScale = 1.0 + ( ( double )BME_Signed8( a[ 8 ] ) * pressureOffset * pressureOffset / 16384.0
                           + ( double )BME_Signed16( &a[ 6 ] ) * pressureOffset ) / 17179869184.0;
    pressureScale *= ( double )BME_Unsigned16( &a[ 4 ] );
    if ( ( temperature < -100.0 )
         || ( temperature > 150.0 )
         || ( pressureScale < 1.0 ) )
    {
        return BME_CALIBRATION_ERROR;
    }
    pressure = ( 1048576.0 - ( double )rawPressure
                 - ( pressureOffset * pressureOffset * ( double )BME_Signed8( a[ 15 ] ) / 131072.0
                     + pressureOffset * ( double )BME_Signed16( &a[ 12 ] ) * 2.0
                     + ( double )BME_Signed16( &a[ 10 ] ) * 262144.0 ) / 16384.0 )
               * 6250.0 / pressureScale;
    pressure += ( ( double )BME_Signed16( &a[ 20 ] ) * pressure * pressure / 2147483648.0
                  + pressure * ( double )BME_Signed16( &a[ 18 ] ) / 32768.0
                  + ( double )a[ 22 ] * pressure * pressure * pressure / 2199023255552.0
                  + ( double )BME_Signed8( a[ 14 ] ) * 128.0 ) / 16.0;
    if ( ( pressure < 0.0 )
         || ( pressure > 200000.0 ) )
    {
        return BME_CALIBRATION_ERROR;
    }

    humidityOffset = ( double )rawHumidity
                   - ( double )( ( ( uint16 )b[ 2 ] << 4U ) | ( b[ 1 ] & 0x0FU ) ) * 16.0
                   - ( double )BME_Signed8( b[ 3 ] ) * temperature / 2.0;
    humidityScale = ( double )( ( ( uint16 )b[ 0 ] << 4U ) | ( b[ 1 ] >> 4U ) ) / 262144.0;
    humidityScale *= 1.0 + ( double )BME_Signed8( b[ 4 ] ) * temperature / 16384.0
                    + ( double )BME_Signed8( b[ 5 ] ) * temperature * temperature / 1048576.0;
    humidity = humidityOffset * humidityScale;
    humidity += ( ( double )b[ 6 ] / 16384.0
                  + ( double )BME_Signed8( b[ 7 ] ) * temperature / 2097152.0 ) * humidity * humidity;
    if ( humidity < 0.0 )
    {
        humidity = 0.0;
    }
    if ( humidity > 100.0 )
    {
        humidity = 100.0;
    }
    sample->temperature = ( int32 )( temperature * 100.0 + ( temperature < 0.0 ? -0.5 : 0.5 ) );
    sample->pressure = ( uint32 )( pressure + 0.5 );
    sample->humidity = ( uint32 )( humidity * 1000.0 + 0.5 );
    return BME_OK;
}

/*-------------------------------------------------------------------------------------------------
    BME_Constructor
-------------------------------------------------------------------------------------------------*/
void BME_Constructor( BME *this , CSIH *bus )
{
    this->bus = bus;
    this->page = 0U;
    this->initialized = 0U;
    this->busResult = CSIH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    BME_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 BME_Initialize( BME *this )
{
    uint8 value;
    uint8 i;
    uint32 result;

    this->initialized = 0U;
    result = BME_Transfer( this , BME_REGISTER_STATUS , 0xFFU , 1U , &value );
    if ( result != BME_OK )
    {
        return result;
    }
    this->page = ( value & BME_PAGE_BIT ) != 0U ? 1U : 0U;
    result = BME_WriteRegister( this , BME_REGISTER_RESET , 0xB6U );
    if ( result != BME_OK )
    {
        return result;
    }
    if ( Kernel_Wait( BME_RESET_DELAY_TICKS ) != KERNEL_OK )
    {
        return BME_KERNEL_ERROR;
    }
    this->page = 0U;
    result = BME_ReadRegister( this , BME_REGISTER_CHIP_ID , &value );
    if ( result != BME_OK )
    {
        return result;
    }
    if ( value != 0x61U )
    {
        return BME_DEVICE_ERROR;
    }
    for ( i = 0U ; i < 23U ; i++ )
    {
        result = BME_ReadRegister( this , ( uint8 )( BME_REGISTER_COEFF1 + i ) , &this->coefficients1[ i ] );
        if ( result != BME_OK )
        {
            return result;
        }
    }
    for ( i = 0U ; i < 10U ; i++ )
    {
        result = BME_ReadRegister( this , ( uint8 )( BME_REGISTER_COEFF2 + i ) , &this->coefficients2[ i ] );
        if ( result != BME_OK )
        {
            return result;
        }
    }
    if ( ( BME_Unsigned16( &this->coefficients1[ 4 ] ) == 0U )
         || ( BME_Unsigned16( &this->coefficients2[ 8 ] ) == 0U ) )
    {
        return BME_CALIBRATION_ERROR;
    }
    result = BME_WriteRegister( this , BME_REGISTER_CONTROL_GAS , 0U );
    if ( result == BME_OK )
    {
        result = BME_WriteRegister( this , BME_REGISTER_CONTROL_HUM , 1U );
    }
    if ( result == BME_OK )
    {
        result = BME_WriteRegister( this , BME_REGISTER_CONFIG , 0U );
    }
    if ( result == BME_OK )
    {
        result = BME_WriteRegister( this , BME_REGISTER_CONTROL_MEAS , BME_CONTROL_SLEEP );
    }
    if ( result == BME_OK )
    {
        this->initialized = 1U;
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    BME_Measure
-------------------------------------------------------------------------------------------------*/
uint32 BME_Measure( BME *this , BME_Sample *sample )
{
    uint8 raw[ 8 ];
    uint8 status;
    uint8 i;
    uint32 result;
    BME_Sample measured;

    if ( this->initialized == 0U )
    {
        return BME_NOT_INITIALIZED;
    }
    result = BME_WriteRegister( this , BME_REGISTER_CONTROL_MEAS , BME_CONTROL_FORCED );
    if ( result != BME_OK )
    {
        return result;
    }
    if ( Kernel_Wait( BME_MEASUREMENT_DELAY_TICKS ) != KERNEL_OK )
    {
        this->initialized = 0U;
        return BME_KERNEL_ERROR;
    }
    for ( i = 0U ; i < BME_POLL_LIMIT ; i++ )
    {
        result = BME_ReadRegister( this , BME_REGISTER_MEAS_STATUS , &status );
        if ( result != BME_OK )
        {
            return result;
        }
        if ( ( status & 0xA0U ) == 0x80U )
        {
            break;
        }
        if ( Kernel_Wait( BME_POLL_DELAY_TICKS ) != KERNEL_OK )
        {
            this->initialized = 0U;
            return BME_KERNEL_ERROR;
        }
    }
    if ( i == BME_POLL_LIMIT )
    {
        this->initialized = 0U;
        return BME_TIMEOUT;
    }
    for ( i = 0U ; i < 8U ; i++ )
    {
        result = BME_ReadRegister( this , ( uint8 )( BME_REGISTER_PRESSURE + i ) , &raw[ i ] );
        if ( result != BME_OK )
        {
            return result;
        }
    }
    result = BME_Compensate( this , raw , &measured );
    if ( result == BME_OK )
    {
        *sample = measured;
    }
    return result;
}
