/*-------------------------------------------------------------------------------------------------
    LAYER   :   MCAL
    FILE    :   ICU.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Interrupt Control Unit
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "ICU.h"
#include    "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define ICU_INTC1_BASE  0xFFFEEA00UL
#define ICU_INTC2_BASE  0xFFFFB000UL
#define ICU_FCLA_BASE   0xFFC34020UL
#define ICU_TB          0x40U
#define ICU_MK          0x80U
#define ICU_RF          0x10U
#define ICU_CT          0x80U

/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static ICU_CCALLBACK callbacks[ ICU_CHANNEL_MAX ];
static void *       contexts[ ICU_CHANNEL_MAX ];
volatile uint16     ICU_DiagLastChannel;
volatile uint32     ICU_DiagHitCount;

/*-------------------------------------------------------------------------------------------------
    ICU_ValidateChannel
-------------------------------------------------------------------------------------------------*/
static uint32       ICU_ValidateChannel( uint16 channel )
{
    if ( channel >= ICU_CHANNEL_MAX )
    {
        return ICU_RESULT_INVALID;
    }
    if ( channel == ICU_KERNEL_TICK_CHANNEL )
    {
        return ICU_RESULT_RESERVED;
    }
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Address
-------------------------------------------------------------------------------------------------*/
static uint32   ICU_Address( uint16 channel )
{
    return ( channel < 32U ? ICU_INTC1_BASE : ICU_INTC2_BASE ) + ( uint32 )channel * 2UL;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ExternalChannelValid
-------------------------------------------------------------------------------------------------*/
static uint8    ICU_ExternalChannelValid( uint8 channel )
{
    return ( uint8 )( ( channel <= 13U )
                      && ( channel != 9U ) );
}

/*-------------------------------------------------------------------------------------------------
    ICU_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 ICU_CheckResult( uint32 result )
{
    if ( result != ICU_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Constructor
-------------------------------------------------------------------------------------------------*/
void    ICU_Constructor( void )
{
    uint16 channel;

    for ( channel = 0U ; channel < ICU_CHANNEL_MAX ; channel ++ )
    {
        callbacks[ channel ] = NULL;
        contexts[ channel ] = NULL;
    }
    ICU_DiagLastChannel = 0U;
    ICU_DiagHitCount    = 0U;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetCallback
-------------------------------------------------------------------------------------------------*/
uint32      ICU_SetCallback( uint16 channel, ICU_CCALLBACK callback, void * context )
{
    uint32      result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    Kernel_DI( );
    callbacks[ channel ] = callback;
    contexts[ channel ] = context;
    Kernel_EI( );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_GetContext
-------------------------------------------------------------------------------------------------*/
void * ICU_GetContext( uint16 channel )
{
    if ( ICU_ValidateChannel( channel ) != ICU_RESULT_OK )
    {
        return NULL;
    }
    return contexts[ channel ];
}

/*-------------------------------------------------------------------------------------------------
    ICU_IsRegistered
-------------------------------------------------------------------------------------------------*/
uint8 ICU_IsRegistered( uint16 channel )
{
    if ( ICU_ValidateChannel( channel ) != ICU_RESULT_OK )
    {
        return 0U;
    }
    return ( uint8 )( callbacks[ channel ] != NULL );
}

/*-------------------------------------------------------------------------------------------------
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
uint32      ICU_Enable( uint16 channel )
{
    uint32      address;
    uint32      result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    Kernel_DI( );
    if ( callbacks[ channel ] == NULL )
    {
        Kernel_EI( );
        return ICU_CheckResult( ICU_RESULT_INVALID );
    }
    address = ICU_Address( channel );
    REG8( address ) = ( uint8 )( ( REG8( address ) | ICU_TB ) & ~ICU_MK );
    Kernel_EI( );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32      ICU_Disable( uint16 channel )
{
    uint32      address;
    uint32      result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    Kernel_DI( );
    address = ICU_Address( channel );
    REG8( address ) = ( uint8 )( REG8( address ) | ICU_MK );
    Kernel_EI( );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32      ICU_ClrRF( uint16 channel )
{
    uint32      address;
    uint32      result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    Kernel_DI( );
    address = ICU_Address( channel ) + 1UL;
    if ( ( REG8( address ) & ICU_CT ) != 0U )
    {
        Kernel_EI( );
        return ICU_CheckResult( ICU_RESULT_UNSUPPORTED );
    }
    REG8( address ) = ( uint8 )( REG8( address ) & ~ICU_RF );
    Kernel_EI( );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetRF
-------------------------------------------------------------------------------------------------*/
uint32      ICU_SetRF( uint16 channel )
{
    uint32      address;
    uint32      result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    Kernel_DI( );
    address = ICU_Address( channel ) + 1UL;
    if ( ( REG8( address ) & ICU_CT ) != 0U )
    {
        Kernel_EI( );
        return ICU_CheckResult( ICU_RESULT_UNSUPPORTED );
    }
    REG8( address ) = ( uint8 )( REG8( address ) | ICU_RF );
    Kernel_EI( );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_GetRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_GetRF( uint16 channel, uint8 *pending )
{
    uint32 result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    *pending = ( uint8 )( ( REG8( ICU_Address( channel ) + 1UL ) & ICU_RF ) != 0U );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetExternalSense
-------------------------------------------------------------------------------------------------*/
uint32      ICU_SetExternalSense( uint8 channel, ICU_ExternalSense sense )
{
    uint32 address;

    if ( ( ICU_ExternalChannelValid( channel ) == 0U )
         || ( sense < ICU_EXT_SENSE_DISABLE )
         || ( sense > ICU_EXT_SENSE_HIGH_LEVEL ) )
    {
        return ICU_CheckResult( ICU_RESULT_INVALID );
    }
    address = ICU_FCLA_BASE + ( uint32 )channel * 4UL;
    Kernel_DI( );
    REG8( address ) = ( uint8 )( ( REG8( address ) & ~0x07U ) | ( uint8 )sense );
    Kernel_EI( );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_GetExternalSenseRaw
-------------------------------------------------------------------------------------------------*/
uint32      ICU_GetExternalSenseRaw( uint8 channel, uint8 * value )
{
    if ( ICU_ExternalChannelValid( channel ) == 0U )
    {
        return ICU_CheckResult( ICU_RESULT_INVALID );
    }
    * value = REG8( ICU_FCLA_BASE + ( uint32 )channel * 4UL );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Handler
-------------------------------------------------------------------------------------------------*/
void    ICU_Handler( uint16 channel )
{
    ICU_CCALLBACK callback;

    if ( ICU_ValidateChannel( channel ) != ICU_RESULT_OK )
    {
        Kernel_Fail( );
        return;
    }
    ICU_DiagLastChannel = channel;
    ICU_DiagHitCount ++;
    callback = callbacks[ channel ];
    if ( callback == NULL )
    {
        Kernel_Fail( );
        return;
    }
    callback( contexts[ channel ] );
}
