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
static ICU_Callback callbacks[ ICU_CHANNEL_MAX ];
static void *       contexts[ ICU_CHANNEL_MAX ];
volatile uint16     ICU_DiagLastChannel;
volatile uint32     ICU_DiagHitCount;

/*-------------------------------------------------------------------------------------------------
    ICU_ValidateChannel
-------------------------------------------------------------------------------------------------*/
static ICU_Result   ICU_ValidateChannel( uint16 channel )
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
    return ( uint8 )( channel <= 13U && channel != 9U );
}

/*-------------------------------------------------------------------------------------------------
    ICU_CheckResult
-------------------------------------------------------------------------------------------------*/
static ICU_Result ICU_CheckResult( ICU_Result result )
{
    if ( result != ICU_RESULT_OK )
    {
        KernelFail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Constructor
-------------------------------------------------------------------------------------------------*/
void    ICU_Constructor( void )
{
    uint16 channel;

    for ( channel = 0U; channel < ICU_CHANNEL_MAX; channel ++ )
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
ICU_Result  ICU_SetCallback( uint16 channel, ICU_Callback callback, void * context )
{
    uint32      psw;
    ICU_Result  result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    psw = Kernel_ArchLock( );
    callbacks[ channel ] = callback;
    contexts[ channel ] = context;
    Kernel_ArchUnlock( psw );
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
    ICU_Enable
-------------------------------------------------------------------------------------------------*/
ICU_Result  ICU_Enable( uint16 channel )
{
    uint32      address;
    uint32      psw;
    ICU_Result  result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    psw = Kernel_ArchLock( );
    if ( callbacks[ channel ] == NULL )
    {
        Kernel_ArchUnlock( psw );
        return ICU_CheckResult( ICU_RESULT_INVALID );
    }
    address = ICU_Address( channel );
    REG8( address ) = ( uint8 )( ( REG8( address ) | ICU_TB ) & ~ICU_MK );
    Kernel_ArchUnlock( psw );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
ICU_Result  ICU_Disable( uint16 channel )
{
    uint32      address;
    uint32      psw;
    ICU_Result  result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    psw = Kernel_ArchLock( );
    address = ICU_Address( channel );
    REG8( address ) = ( uint8 )( REG8( address ) | ICU_MK );
    Kernel_ArchUnlock( psw );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
ICU_Result  ICU_ClrRF( uint16 channel )
{
    uint32      address;
    uint32      psw;
    ICU_Result  result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    psw = Kernel_ArchLock( );
    address = ICU_Address( channel ) + 1UL;
    if ( ( REG8( address ) & ICU_CT ) != 0U )
    {
        Kernel_ArchUnlock( psw );
        return ICU_CheckResult( ICU_RESULT_UNSUPPORTED );
    }
    REG8( address ) = ( uint8 )( REG8( address ) & ~ICU_RF );
    Kernel_ArchUnlock( psw );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_SetRF
-------------------------------------------------------------------------------------------------*/
ICU_Result  ICU_SetRF( uint16 channel )
{
    uint32      address;
    uint32      psw;
    ICU_Result  result = ICU_ValidateChannel( channel );

    if ( result != ICU_RESULT_OK )
    {
        return ICU_CheckResult( result );
    }
    psw = Kernel_ArchLock( );
    address = ICU_Address( channel ) + 1UL;
    if ( ( REG8( address ) & ICU_CT ) != 0U )
    {
        Kernel_ArchUnlock( psw );
        return ICU_CheckResult( ICU_RESULT_UNSUPPORTED );
    }
    REG8( address ) = ( uint8 )( REG8( address ) | ICU_RF );
    Kernel_ArchUnlock( psw );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_GetRF
-------------------------------------------------------------------------------------------------*/
ICU_Result ICU_GetRF( uint16 channel, uint8 *pending )
{
    ICU_Result result = ICU_ValidateChannel( channel );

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
ICU_Result  ICU_SetExternalSense( uint8 channel, ICU_ExternalSense sense )
{
    uint32 address;
    uint32 psw;

    if ( ICU_ExternalChannelValid( channel ) == 0U ||
         sense < ICU_EXT_SENSE_DISABLE || sense > ICU_EXT_SENSE_HIGH_LEVEL )
    {
        return ICU_CheckResult( ICU_RESULT_INVALID );
    }
    address = ICU_FCLA_BASE + ( uint32 )channel * 4UL;
    psw = Kernel_ArchLock( );
    REG8( address ) = ( uint8 )( ( REG8( address ) & ~0x07U ) | ( uint8 )sense );
    Kernel_ArchUnlock( psw );
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_GetExternalSenseRaw
-------------------------------------------------------------------------------------------------*/
ICU_Result  ICU_GetExternalSenseRaw( uint8 channel, uint8 * value )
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
    ICU_Callback callback;

    if ( ICU_ValidateChannel( channel ) != ICU_RESULT_OK )
    {
        KernelFail( );
        return;
    }
    ICU_DiagLastChannel = channel;
    ICU_DiagHitCount ++;
    callback = callbacks[ channel ];
    if ( callback == NULL )
    {
        KernelFail( );
        return;
    }
    callback( contexts[ channel ] );
}
