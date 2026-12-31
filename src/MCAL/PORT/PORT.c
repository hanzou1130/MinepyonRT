/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "Kernel.h"
#include    "Mutex.h"
#include    "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define PORT_BASE       0xFFC10000UL
#define PORT_PSR        0x0100UL
#define PORT_PPR        0x0200UL
#define PORT_PM         0x0300UL
#define PORT_PMC        0x0400UL
#define PORT_PFC        0x0500UL
#define PORT_PFCE       0x0600UL
#define PORT_PNOT       0x0700UL
#define PORT_PFCAE      0x0A00UL
#define PORT_PIBC       0x4000UL
#define PORT_PBDC       0x4100UL
#define PORT_PIPC       0x4200UL
#define PORT_PU         0x4300UL
#define PORT_PD         0x4400UL
#define PORT_PODC       0x4500UL
#define PORT_PDSC       0x4600UL
#define PORT_PPROTS     0x4B00UL
#define PORT_PPCMD      0x4C00UL

/*-------------------------------------------------------------------------------------------------
    prototype
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetModeImpl           ( PORT *this, PORT_Mode mode );
static uint32 PORT_SetDirectionImpl      ( PORT *this, uint8 dir );
static uint32 PORT_SetPullupImpl         ( PORT *this, uint8 enable );
static uint32 PORT_SetDriveImpl          ( PORT *this, PORT_DriveStrength strength );
static uint32 PORT_SetFunctionImpl       ( PORT *this, uint8 functionNo );
static uint32 PORT_SetInputBufferImpl    ( PORT *this, uint8 enable );
static uint32 PORT_SetBidirectionImpl    ( PORT *this, uint8 enable );
static uint32 PORT_SetPeripheralInputImpl( PORT *this, uint8 enable );
static uint32 PORT_SetOpenDrainImpl      ( PORT *this, uint8 enable );
static uint32 PORT_WriteImpl             ( PORT *this, PORT_Level level );
static uint32 PORT_ReadImpl              ( PORT *this, PORT_Level *level );
static uint32 PORT_ToggleImpl            ( PORT *this );

/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static const PORT_VMT portVmt =
{
    PORT_SetModeImpl,
    PORT_SetDirectionImpl,
    PORT_SetPullupImpl,
    PORT_SetDriveImpl,
    PORT_SetFunctionImpl,
    PORT_SetInputBufferImpl,
    PORT_SetBidirectionImpl,
    PORT_SetPeripheralInputImpl,
    PORT_SetOpenDrainImpl,
    PORT_WriteImpl,
    PORT_ReadImpl,
    PORT_ToggleImpl
};
static PORT ports[ 12 ][ PORT_PIN_MAX ];
static Mutex portMutex = MUTEX_INITIALIZER;

/*-------------------------------------------------------------------------------------------------
    PORT_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_CheckResult( uint32 result )
{
    if ( result != PORT_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    PORT_Address
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_Address( uint8 channel, uint32 offset )
{
    return PORT_BASE + offset + ( uint32 )channel * 4UL;
}

/*-------------------------------------------------------------------------------------------------
    PORT_PinMask
-------------------------------------------------------------------------------------------------*/
static uint16 PORT_PinMask( uint8 channel )
{
    switch ( channel )
    {
        case 0U:  return 0x7FFFU;
        case 8U:  return 0x1FFFU;
        case 9U:  return 0x007FU;
        case 10U: return 0xFFFFU;
        case 11U: return 0x00FFU;
        default:  return 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    PORT_FunctionMask
-------------------------------------------------------------------------------------------------*/
static uint16 PORT_FunctionMask( uint8 channel, uint32 offset )
{
    if ( offset == PORT_PFC )
    {
        return PORT_PinMask( channel );
    }
    if ( offset == PORT_PFCE )
    {
        switch ( channel )
        {
            case 0U:  return 0x7FFFU;
            case 8U:  return 0x1BFFU;
            case 9U:  return 0x003BU;
            case 10U: return 0xFFFFU;
            case 11U: return 0x00EFU;
            default:  return 0U;
        }
    }
    switch ( channel )
    {
        case 0U:  return 0x67FFU;
        case 8U:  return 0x0003U;
        case 9U:  return 0x0003U;
        case 10U: return 0x2FFFU;
        case 11U: return 0x006CU;
        default:  return 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    PORT_PeripheralInputMask
-------------------------------------------------------------------------------------------------*/
static uint16 PORT_PeripheralInputMask( uint8 channel )
{
    switch ( channel )
    {
        case 0U:  return 0x606CU;
        case 10U: return 0x00FFU;
        case 11U: return 0x00CCU;
        default:  return 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    PORT_Valid
-------------------------------------------------------------------------------------------------*/
static uint8 PORT_Valid( const PORT * this )
{
    return ( uint8 )( ( this->pin < PORT_PIN_MAX )
                      && ( ( PORT_PinMask( this->channel ) &
                             ( uint16 )( 1UL << this->pin ) ) != 0U ) );
}

/*-------------------------------------------------------------------------------------------------
    PORT_WriteBit
-------------------------------------------------------------------------------------------------*/
static void PORT_WriteBit( uint8 channel, uint8 pin, uint32 offset, uint8 value )
{
    uint32 address = PORT_Address( channel, offset );
    uint16 mask = ( uint16 )( 1UL << pin );
    uint16 current = REG16( address );
    current = ( value != 0U ) ? ( uint16 )( current | mask ) : ( uint16 )( current & ~mask );
    REG16( address ) = current;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetBit
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetBit( PORT * this, uint32 offset, uint8 value )
{
    if ( ( PORT_Valid( this ) == 0U )
         || ( value > 1U ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    MutexLock( &portMutex );
    PORT_WriteBit( this->channel, this->pin, offset, value );
    MutexUnlock( &portMutex );
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_ProtectedBit
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_ProtectedBit( PORT * this, uint32 offset, uint8 value )
{
    uint32 address;
    uint32 mask;
    uint32 current;
    uint32 result;

    if ( ( PORT_Valid( this ) == 0U )
         || ( value > 1U ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    MutexLock( &portMutex );
    address = PORT_Address( this->channel, offset );
    mask = 1UL << this->pin;
    current = REG32( address );
    current = ( value != 0U ) ? ( current | mask ) : ( current & ~mask );
    REG32( PORT_Address( this->channel, PORT_PPCMD ) ) = 0xA5UL;
    REG32( address ) = current;
    REG32( address ) = ~current;
    REG32( address ) = current;
    result = ( REG32( PORT_Address( this->channel, PORT_PPROTS ) ) & 1UL ) != 0UL ?
        PORT_RESULT_ERROR : PORT_RESULT_OK;
    MutexUnlock( &portMutex );
    return PORT_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    GetPORT
-------------------------------------------------------------------------------------------------*/
PORT * GetPORT( uint8 channel, uint8 pin )
{
    if ( ( pin >= PORT_PIN_MAX )
         || ( ( PORT_PinMask( channel ) & ( uint16 )( 1UL << pin ) ) == 0U ) )
    {
        Kernel_Fail( );
        return NULL;
    }
    return & ports[ channel ][ pin ];
}

/*-------------------------------------------------------------------------------------------------
    PORT_Constructor
-------------------------------------------------------------------------------------------------*/
void PORT_Constructor( PORT * this, uint8 channel, uint8 pin, uint8 dir )
{
    this->vmt = &portVmt;
    this->channel = channel;
    this->pin = pin;
    this->dir = dir;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetMode
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetMode( PORT * this, PORT_Mode mode )
{
    return this->vmt->SetMode( this, mode );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDirection
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetDirection( PORT * this, uint8 dir )
{
    return this->vmt->SetDirection( this, dir );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetPullup
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetPullup( PORT * this, uint8 enable )
{
    return this->vmt->SetPullup( this, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDrive
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetDrive( uint8 channel, uint8 pin, PORT_DriveStrength strength )
{
    PORT port;

    PORT_Constructor( &port, channel, pin, PORT_OUTPUT );
    return port.vmt->SetDrive( &port, strength );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetFunction
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetFunction( PORT * this, uint8 functionNo )
{
    return this->vmt->SetFunction( this, functionNo );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetInputBuffer
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetInputBuffer( PORT * this, uint8 enable )
{
    return this->vmt->SetInputBuffer( this, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetBidirection
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetBidirection( PORT * this, uint8 enable )
{
    return this->vmt->SetBidirection( this, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetPeripheralInput
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetPeripheralInput( PORT * this, uint8 enable )
{
    return this->vmt->SetPeripheralInput( this, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetOpenDrain
-------------------------------------------------------------------------------------------------*/
uint32 PORT_SetOpenDrain( PORT * this, uint8 enable )
{
    return this->vmt->SetOpenDrain( this, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_Write
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Write( PORT * this, PORT_Level level )
{
    return this->vmt->Write( this, level );
}

/*-------------------------------------------------------------------------------------------------
    PORT_Read
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Read( PORT * this, PORT_Level * level )
{
    return this->vmt->Read( this, level );
}

/*-------------------------------------------------------------------------------------------------
    PORT_Toggle
-------------------------------------------------------------------------------------------------*/
uint32 PORT_Toggle( PORT * this )
{
    return this->vmt->Toggle( this );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetModeImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetModeImpl( PORT * this, PORT_Mode mode )
{
    if ( ( mode != PORT_MODE_GPIO )
         && ( mode != PORT_MODE_PERIPHERAL ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    return PORT_SetBit( this, PORT_PMC, ( uint8 )mode );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDirectionImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetDirectionImpl( PORT * this, uint8 dir )
{
    uint32 result = PORT_SetBit( this, PORT_PM, dir );
    if ( result == PORT_RESULT_OK )
    {
        this->dir = dir;
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetPullupImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetPullupImpl( PORT * this, uint8 enable )
{
    uint16 mask;
    uint32 result = PORT_RESULT_OK;

    if ( ( PORT_Valid( this ) == 0U )
         || ( enable > 1U ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    MutexLock( &portMutex );
    mask = ( uint16 )( 1UL << this->pin );
    if ( ( enable != 0U )
         && ( ( REG16( PORT_Address( this->channel, PORT_PD ) ) & mask ) != 0U ) )
    {
        result = PORT_RESULT_ERROR;
    }
    else
    {
        PORT_WriteBit( this->channel, this->pin, PORT_PU, enable );
    }
    MutexUnlock( &portMutex );
    return PORT_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetDriveImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetDriveImpl( PORT *this, PORT_DriveStrength strength )
{
    if ( ( strength != PORT_DRIVE_NORMAL )
         && ( strength != PORT_DRIVE_HIGH ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    if ( PORT_Valid( this ) == 0U )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    if ( ( this->channel == 8U )
         || ( this->channel == 9U ) )
    {
        return PORT_CheckResult( PORT_RESULT_UNSUPPORTED );
    }
    return PORT_ProtectedBit( this, PORT_PDSC, ( uint8 )strength );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetFunctionImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetFunctionImpl( PORT * this, uint8 functionNo )
{
    uint16 mask;
    uint8 select;
    uint8 i;
    const uint32 offsets[ 3 ] = { PORT_PFC, PORT_PFCE, PORT_PFCAE };

    if ( ( PORT_Valid( this ) == 0U )
         || ( functionNo < 1U )
         || ( functionNo > 7U ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    mask = ( uint16 )( 1UL << this->pin );
    select = ( uint8 )( functionNo - 1U );
    for ( i = 0U ; i < 3U ; i ++ )
    {
        if ( ( ( select & ( 1U << i ) ) != 0U )
             && ( ( PORT_FunctionMask( this->channel, offsets[ i ] ) & mask ) == 0U ) )
        {
            return PORT_CheckResult( PORT_RESULT_UNSUPPORTED );
        }
    }
    MutexLock( &portMutex );
    for ( i = 0U ; i < 3U ; i ++ )
    {
        if ( ( PORT_FunctionMask( this->channel, offsets[ i ] ) & mask ) != 0U )
        {
            PORT_WriteBit( this->channel, this->pin, offsets[ i ], ( uint8 )( ( select >> i ) & 1U ) );
        }
    }
    MutexUnlock( &portMutex );
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetInputBufferImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetInputBufferImpl( PORT * this, uint8 enable )
{
    return PORT_SetBit( this, PORT_PIBC, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetBidirectionImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetBidirectionImpl( PORT * this, uint8 enable )
{
    return PORT_SetBit( this, PORT_PBDC, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetPeripheralInputImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetPeripheralInputImpl( PORT * this, uint8 enable )
{
    if ( ( PORT_Valid( this ) == 0U )
         || ( enable > 1U ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    if ( ( PORT_PeripheralInputMask( this->channel ) & ( uint16 )( 1UL << this->pin ) ) == 0U )
    {
        if ( enable == 0U )
        {
            /* An unavailable optional input buffer is already disabled. */
            return PORT_RESULT_UNSUPPORTED;
        }
        return PORT_CheckResult( PORT_RESULT_UNSUPPORTED );
    }
    return PORT_SetBit( this, PORT_PIPC, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_SetOpenDrainImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_SetOpenDrainImpl( PORT * this, uint8 enable )
{
    return PORT_ProtectedBit( this, PORT_PODC, enable );
}

/*-------------------------------------------------------------------------------------------------
    PORT_WriteImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_WriteImpl( PORT * this, PORT_Level level )
{
    uint32 mask;
    if ( ( PORT_Valid( this ) == 0U )
         || ( ( level != PORT_LEVEL_LOW )
             && ( level != PORT_LEVEL_HIGH ) ) )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    mask = 1UL << this->pin;
    REG32( PORT_Address( this->channel, PORT_PSR ) ) =
        ( mask << 16U ) | ( level == PORT_LEVEL_HIGH ? mask : 0UL );
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_ReadImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_ReadImpl( PORT * this, PORT_Level * level )
{
    if ( PORT_Valid( this ) == 0U )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    * level = ( REG16( PORT_Address( this->channel, PORT_PPR ) ) & ( 1UL << this->pin ) ) != 0U ?
        PORT_LEVEL_HIGH : PORT_LEVEL_LOW;
    return PORT_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    PORT_ToggleImpl
-------------------------------------------------------------------------------------------------*/
static uint32 PORT_ToggleImpl( PORT * this )
{
    if ( PORT_Valid( this ) == 0U )
    {
        return PORT_CheckResult( PORT_RESULT_INVALID );
    }
    REG16( PORT_Address( this->channel, PORT_PNOT ) ) = ( uint16 )( 1UL << this->pin );
    return PORT_RESULT_OK;
}
