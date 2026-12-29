/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "Kernel.h"
#include    "INTP.h"
#include    "ICU.h"
#include    "PORT.h"

/*-------------------------------------------------------------------------------------------------
    extern
-------------------------------------------------------------------------------------------------*/
extern uint32   Kernel_ArchLock  ( void );
extern void     Kernel_ArchUnlock( uint32 psw );

/*-------------------------------------------------------------------------------------------------
    INTP_Pin
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint8   port;
    uint8   pin;
    uint8   intp;
    uint16  icu;
    uint8   function;
} INTP_Pin;

/*-------------------------------------------------------------------------------------------------
    INTP_CheckResult
-------------------------------------------------------------------------------------------------*/
static INTP_Result INTP_CheckResult( INTP_Result result )
{
    if ( result != INTP_RESULT_OK )
    {
        KernelFail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static const INTP_Pin pins[ ] =
{
    { 0U, 1U, 0U, 37U, 3U },
    { 0U, 2U, 1U, 38U, 5U },
    { 0U, 5U, 2U, 39U, 1U },
    { 0U, 6U, 2U, 39U, 1U },
    { 0U, 7U, 3U, 43U, 5U },
    { 0U, 10U, 3U, 43U, 1U },
    { 0U, 9U, 4U, 44U, 5U },
    { 0U, 13U, 5U, 45U, 5U },
    { 8U, 0U, 4U, 44U, 3U },
    { 8U, 1U, 5U, 45U, 3U },
    { 8U, 2U, 6U, 128U, 3U },
    { 8U, 3U, 7U, 129U, 3U },
    { 8U, 4U, 8U, 130U, 3U },
    { 0U, 3U, 10U, 46U, 5U },
    { 0U, 4U, 11U, 47U, 2U },
    { 9U, 1U, 11U, 47U, 1U },
    { 0U, 9U, 12U, 131U, 1U },
    { 0U, 13U, 12U, 131U, 2U },
    { 10U, 0U, 0U, 37U, 2U },
    { 10U, 6U, 1U, 38U, 4U },
    { 10U, 9U, 10U, 46U, 2U },
    { 10U, 11U, 11U, 47U, 2U },
    { 10U, 13U, 12U, 131U, 2U },
    { 11U, 2U, 12U, 131U, 2U },
    { 11U, 3U, 3U, 43U, 2U },
    { 11U, 5U, 5U, 45U, 1U },
    { 11U, 6U, 13U, 206U, 1U },
    { 11U, 7U, 5U, 45U, 1U }
};

/*-------------------------------------------------------------------------------------------------
    INTP_FindPin
-------------------------------------------------------------------------------------------------*/
static const INTP_Pin * INTP_FindPin( const INTP * this )
{
    uint32 i;
    for ( i = 0U; i < sizeof( pins ) / sizeof( pins[ 0 ] ); i ++ )
    {
        if ( pins[ i ].port == this->base.channel && pins[ i ].pin == this->base.pin &&
             pins[ i ].intp == this->intpChannel && pins[ i ].icu == this->icuChannel )
        {
            return & pins[ i ];
        }
    }
    return NULL;
}

/*-------------------------------------------------------------------------------------------------
    INTP_InitConfig
-------------------------------------------------------------------------------------------------*/
void INTP_InitConfig( INTP * this )
{
    if ( this != NULL )
    {
        PORT_Constructor( & this->base, 255U, 255U, PORT_INPUT );
        this->intpChannel = 255U;
        this->icuChannel = ICU_CHANNEL_MAX;
        this->sense = ICU_EXT_SENSE_DISABLE;
        this->callback = NULL;
        this->initialized = 0U;
        this->enabled = 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    INTP_Constructor
-------------------------------------------------------------------------------------------------*/
void INTP_Constructor( INTP * this, uint8 port, uint8 pin, uint8 intpChannel, uint16 icuChannel )
{
    if ( this != NULL )
    {
        INTP_InitConfig( this );
        PORT_Constructor( & this->base, port, pin, PORT_INPUT );
        this->intpChannel = intpChannel;
        this->icuChannel = icuChannel;
    }
}

/*-------------------------------------------------------------------------------------------------
    INTP_Initialize
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Initialize( INTP * this )
{
    const INTP_Pin * pin;
    PORT_Result result;

    if ( this == NULL || ( pin = INTP_FindPin( this ) ) == NULL )
    {
        return INTP_CheckResult( INTP_RESULT_INVALID );
    }
    if ( this->enabled != 0U )
    {
        return INTP_CheckResult( INTP_RESULT_BUSY );
    }
    this->initialized = 0U;
    if ( ICU_Disable( this->icuChannel ) != ICU_RESULT_OK ||
         PORT_SetInputBuffer( & this->base, 0U ) != PORT_RESULT_OK ||
         PORT_SetBidirection( & this->base, 0U ) != PORT_RESULT_OK ||
         PORT_SetDirection( & this->base, PORT_INPUT ) != PORT_RESULT_OK ||
         PORT_SetMode( & this->base, PORT_MODE_GPIO ) != PORT_RESULT_OK ||
         PORT_SetFunction( & this->base, pin->function ) != PORT_RESULT_OK )
    {
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    result = PORT_SetPeripheralInput( & this->base, 0U );
    if ( result != PORT_RESULT_OK && result != PORT_RESULT_UNSUPPORTED )
    {
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    if ( PORT_SetPullup( & this->base, 1U ) != PORT_RESULT_OK ||
         PORT_SetMode( & this->base, PORT_MODE_PERIPHERAL ) != PORT_RESULT_OK ||
         ICU_SetExternalSense( this->intpChannel, this->sense ) != ICU_RESULT_OK ||
         ICU_SetCallback( this->icuChannel, this->callback ) != ICU_RESULT_OK )
    {
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    this->initialized = 1U;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetSense
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetSense( INTP * this, ICU_ExternalSense sense )
{
    if ( this == NULL || this->initialized == 0U ||
         sense < ICU_EXT_SENSE_DISABLE || sense > ICU_EXT_SENSE_HIGH_LEVEL )
    {
        return INTP_CheckResult( INTP_RESULT_INVALID );
    }
    if ( this->enabled != 0U )
    {
        return INTP_CheckResult( INTP_RESULT_BUSY );
    }
    if ( ICU_SetExternalSense( this->intpChannel, sense ) != ICU_RESULT_OK )
    {
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    this->sense = sense;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_SetCallback
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_SetCallback( INTP * this, ICU_Callback callback )
{
    if ( this == NULL || this->initialized == 0U || callback == NULL )
    {
        return INTP_CheckResult( INTP_RESULT_INVALID );
    }
    if ( this->enabled != 0U )
    {
        return INTP_CheckResult( INTP_RESULT_BUSY );
    }
    if ( ICU_SetCallback( this->icuChannel, callback ) != ICU_RESULT_OK )
    {
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    this->callback = callback;
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Enable
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Enable( INTP * this )
{
    uint32 psw;

    if ( this == NULL || this->initialized == 0U || this->callback == NULL ||
         this->sense == ICU_EXT_SENSE_DISABLE )
    {
        return INTP_CheckResult( INTP_RESULT_INVALID );
    }
    if ( this->enabled != 0U )
    {
        return INTP_CheckResult( INTP_RESULT_BUSY );
    }
    psw = Kernel_ArchLock( );
    if ( ICU_ClrRF( this->icuChannel ) != ICU_RESULT_OK ||
         ICU_Enable( this->icuChannel ) != ICU_RESULT_OK )
    {
        Kernel_ArchUnlock( psw );
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    this->enabled = 1U;
    Kernel_ArchUnlock( psw );
    return INTP_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    INTP_Disable
-------------------------------------------------------------------------------------------------*/
INTP_Result INTP_Disable( INTP * this )
{
    uint32 psw;

    if ( this == NULL || this->initialized == 0U )
    {
        return INTP_CheckResult( INTP_RESULT_INVALID );
    }
    psw = Kernel_ArchLock( );
    if ( ICU_Disable( this->icuChannel ) != ICU_RESULT_OK )
    {
        Kernel_ArchUnlock( psw );
        return INTP_CheckResult( INTP_RESULT_ERROR );
    }
    this->enabled = 0U;
    Kernel_ArchUnlock( psw );
    return INTP_RESULT_OK;
}
