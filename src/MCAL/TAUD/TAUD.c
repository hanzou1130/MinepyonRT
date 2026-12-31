/*-------------------------------------------------------------------------------------------------
    Layer       : MCAL
    Module      : TAUD
    CPU         : R7F701684 RH850F1KMS-1
    Description : TAUD Interval Timer Driver
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stdint.h>
#include    <stddef.h>
#include    "type.h"
#include    "ICU.h"
#include    "TAUD.h"

/*-------------------------------------------------------------------------------------------------
    register
-------------------------------------------------------------------------------------------------*/
#define TAUD0_BASE_ADDR         0xFFE20000UL
#define TAUD_CHANNEL_MAX        16U

#define TAUD_CH_OFFSET(m) ((uint32_t)(m) * 4UL)

#define TAUD_CDR(m)     REG16( TAUD0_BASE_ADDR + 0x0000UL + TAUD_CH_OFFSET(m) )
#define TAUD_CNT(m)     REG16( TAUD0_BASE_ADDR + 0x0080UL + TAUD_CH_OFFSET(m) )
#define TAUD_CMUR(m)    REG8 ( TAUD0_BASE_ADDR + 0x00C0UL + TAUD_CH_OFFSET(m) )
#define TAUD_CSR(m)     REG8 ( TAUD0_BASE_ADDR + 0x0140UL + TAUD_CH_OFFSET(m) )
#define TAUD_CSC(m)     REG8 ( TAUD0_BASE_ADDR + 0x0180UL + TAUD_CH_OFFSET(m) )
#define TAUD_CMOR(m)    REG16( TAUD0_BASE_ADDR + 0x0200UL + TAUD_CH_OFFSET(m) )

#define TAUD_TPS        REG16( TAUD0_BASE_ADDR + 0x0240UL )
#define TAUD_TE         REG16( TAUD0_BASE_ADDR + 0x01C0UL )
#define TAUD_TS         REG16( TAUD0_BASE_ADDR + 0x01C4UL )
#define TAUD_TT         REG16( TAUD0_BASE_ADDR + 0x01C8UL )

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define TAUD_TPS_DEFAULT            0x0000U
#define TAUD_CMOR_INTERVAL_DEFAULT  0x0000U
#define TAUD_CMUR_INTERVAL_DEFAULT  0x0000U
#define TAUD_CSC_CLOV               0x0001U

/*-------------------------------------------------------------------------------------------------
    local
-------------------------------------------------------------------------------------------------*/
static TAUD        *s_taudInstance[ TAUD_CHANNEL_MAX ];

static const uint16_t s_taudToIcuChannel[ TAUD_CHANNEL_MAX ] =
{
    8U,  48U,
    9U,  49U,
    10U, 50U,
    11U, 51U,
    12U, 52U,
    13U, 53U,
    14U, 54U,
    15U, 55U
};

static const uint16_t s_taudToIcuChannelAlt[ TAUD_CHANNEL_MAX ] =
{
    132U, 0xFFFFU,
    158U, 0xFFFFU,
    133U, 0xFFFFU,
    134U, 0xFFFFU,
    135U, 0xFFFFU,
    159U, 0xFFFFU,
    160U, 0xFFFFU,
    161U, 0xFFFFU
};

/*-------------------------------------------------------------------------------------------------
    signature
-------------------------------------------------------------------------------------------------*/
static void TAUD_IrqDispatch( void *context );

/*-------------------------------------------------------------------------------------------------
    InitConfig
-------------------------------------------------------------------------------------------------*/
void     TAUD_InitConfig               ( TAUD * const this )
{
    this->channel = 0U;
    this->clock   = 0U;
    this->reload  = 0x0000U;
    this->cmor    = TAUD_CMOR_INTERVAL_DEFAULT;
    this->cmur    = TAUD_CMUR_INTERVAL_DEFAULT;
    this->callback = NULL;
}

/*-------------------------------------------------------------------------------------------------
    Constructor
-------------------------------------------------------------------------------------------------*/
void     TAUD_Constructor              ( TAUD * const this )
{
    uint8_t channel;
    uint16_t tpsValue;

    channel = this->channel;

    tpsValue  = TAUD_TPS;
    tpsValue &= ( uint16_t )~0x000FU;
    tpsValue |= ( uint16_t )( this->clock & 0x0FU );

    TAUD_TPS       = tpsValue;
    TAUD_TT        = ( uint16_t )( 1U << channel );
    TAUD_CDR(channel)  = this->reload;
    TAUD_CMOR(channel) = this->cmor;
    TAUD_CMUR(channel) = ( uint8_t )this->cmur;
    TAUD_CSC(channel)  = TAUD_CSC_CLOV;

    this->callback = NULL;

    s_taudInstance[ channel ] = this;
}

/*-------------------------------------------------------------------------------------------------
    Destructor
-------------------------------------------------------------------------------------------------*/
void     TAUD_Destructor               ( TAUD * const this )
{
    TAUD_Stop( this );
    s_taudInstance[ this->channel ] = NULL;
    this->callback = NULL;
}

/*-------------------------------------------------------------------------------------------------
    Start
-------------------------------------------------------------------------------------------------*/
void     TAUD_Start                    ( TAUD * const this )
{
    TAUD_TS = ( uint16_t )( 1U << this->channel );
}

/*-------------------------------------------------------------------------------------------------
    Stop
-------------------------------------------------------------------------------------------------*/
void     TAUD_Stop                     ( TAUD * const this )
{
    TAUD_TT = ( uint16_t )( 1U << this->channel );
}

/*-------------------------------------------------------------------------------------------------
    GetCounter
-------------------------------------------------------------------------------------------------*/
uint16_t TAUD_GetCounter               ( TAUD * const this )
{
    return TAUD_CNT( this->channel );
}

/*-------------------------------------------------------------------------------------------------
    GetReload
-------------------------------------------------------------------------------------------------*/
uint16_t TAUD_GetReload                ( TAUD * const this )
{
    return TAUD_CDR( this->channel );
}

/*-------------------------------------------------------------------------------------------------
    SetReload
-------------------------------------------------------------------------------------------------*/
void     TAUD_SetReload                ( TAUD * const this , uint16_t reload )
{
    this->reload = reload;
    TAUD_CDR( this->channel ) = reload;
}

/*-------------------------------------------------------------------------------------------------
    SetMode
-------------------------------------------------------------------------------------------------*/
void     TAUD_SetMode                  ( TAUD * const this , uint16_t cmor , uint16_t cmur )
{
    TAUD_CMOR( this->channel ) = cmor;
    TAUD_CMUR( this->channel ) = ( uint8_t )cmur;
    this->cmor = cmor;
    this->cmur = ( uint8_t )cmur;
}

/*-------------------------------------------------------------------------------------------------
    IsRunning
-------------------------------------------------------------------------------------------------*/
uint8_t  TAUD_IsRunning                ( TAUD * const this )
{
    return ( ( TAUD_TE & ( uint16_t )( 1U << this->channel ) ) != 0U ) ? 1U : 0U;
}

/*-------------------------------------------------------------------------------------------------
    SetCallback
-------------------------------------------------------------------------------------------------*/
void     TAUD_SetCallback              ( TAUD * const this , CALLBACK callback )
{
    uint16_t icuChannel;
    uint16_t icuChannelAlt;

    icuChannel = s_taudToIcuChannel[ this->channel ];
    icuChannelAlt = s_taudToIcuChannelAlt[ this->channel ];

    this->callback = callback;
    if ( ( ICU_SetCallback( icuChannel, TAUD_IrqDispatch, &s_taudInstance[ this->channel ] ) != ICU_RESULT_OK )
         || ( ICU_ClrRF( icuChannel ) != ICU_RESULT_OK )
         || ( ICU_Enable( icuChannel ) != ICU_RESULT_OK ) )
    {
        return;
    }

    if ( icuChannelAlt < ICU_CHANNEL_MAX )
    {
        if ( ( ICU_SetCallback( icuChannelAlt, TAUD_IrqDispatch, &s_taudInstance[ this->channel ] ) != ICU_RESULT_OK )
             || ( ICU_ClrRF( icuChannelAlt ) != ICU_RESULT_OK )
             || ( ICU_Enable( icuChannelAlt ) != ICU_RESULT_OK ) )
        {
            return;
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    HandleInterrupt
-------------------------------------------------------------------------------------------------*/
void     TAUD_HandleInterrupt          ( TAUD * const this )
{
    TAUD_CSC( this->channel ) = TAUD_CSC_CLOV;

    if ( this->callback != NULL )
    {
        this->callback();
    }
}

/*-------------------------------------------------------------------------------------------------
    IrqDispatch
-------------------------------------------------------------------------------------------------*/
static void TAUD_IrqDispatch( void *context )
{
    TAUD **instance = context;

    if ( *instance != NULL )
    {
        TAUD_HandleInterrupt( *instance );
    }
}
