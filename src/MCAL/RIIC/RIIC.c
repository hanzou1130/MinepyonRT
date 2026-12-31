/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stddef.h>
#include    "type.h"
#include    "Kernel.h"
#include    "Mutex.h"
#include    "PORT.h"
#include    "RIIC.h"
#include    "ICU.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define RIIC_UNIT_COUNT             2
#define RIIC_INTERNAL_CLOCK_HZ      40000000UL
#define RIIC_TIMEOUT_TICKS_PER_BYTE 20UL
#define RIIC_POLL_TIMEOUT           2000000UL

#define RIIC_REG8( this, offset ) \
    REG8( ( uintptr )( ( this )->registers ) + ( offset ) )
#define RIIC_CR1( this )       RIIC_REG8( this, 0x00UL )
#define RIIC_CR2( this )       RIIC_REG8( this, 0x04UL )
#define RIIC_MR1( this )       RIIC_REG8( this, 0x08UL )
#define RIIC_MR2( this )       RIIC_REG8( this, 0x0CUL )
#define RIIC_MR3( this )       RIIC_REG8( this, 0x10UL )
#define RIIC_FER( this )       RIIC_REG8( this, 0x14UL )
#define RIIC_SER( this )       RIIC_REG8( this, 0x18UL )
#define RIIC_IER( this )       RIIC_REG8( this, 0x1CUL )
#define RIIC_SR2( this )       RIIC_REG8( this, 0x24UL )
#define RIIC_BRL( this )       RIIC_REG8( this, 0x34UL )
#define RIIC_BRH( this )       RIIC_REG8( this, 0x38UL )
#define RIIC_DRT( this )       RIIC_REG8( this, 0x3CUL )

#define CR1_ICE                 0x80U
#define CR1_IICRST              0x40U
/* SOWP=1 keeps SCLO/SDAO unchanged so the bus is not driven low by a CR1 write */
#define CR1_SOWP                0x10U
#define CR2_BBSY                0x80U
#define CR2_MST                 0x40U
#define CR2_SP                  0x08U
#define CR2_ST                  0x02U
#define MR1_DEFAULT             0x08U
#define MR1_CKS_MASK            0x70U
#define MR2_DEFAULT             0x06U
#define FER_DEFAULT             0x72U
#define IER_TIE                 0x80U
#define IER_TEIE                0x40U
#define IER_NAKIE               0x10U
#define IER_SPIE                0x08U
#define IER_ALIE                0x02U
#define IER_TMOIE               0x01U
#define IER_ERRORS              ( IER_NAKIE | IER_ALIE | IER_TMOIE )
#define SR2_TDRE                0x80U
#define SR2_TEND                0x40U
#define SR2_NACKF               0x10U
#define SR2_STOP                0x08U
#define SR2_START               0x04U
#define SR2_AL                  0x02U
#define SR2_TMOF                0x01U
#define SR2_CLEAR_MASK          ( SR2_NACKF | SR2_STOP | SR2_START | SR2_AL | SR2_TMOF )

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint32 baseAddress;
    uint16 transmitChannel;
    uint16 eventChannel;
    uint16 endChannel;
    uint8 port;
    uint8 sdaPin;
    uint8 sclPin;
    uint8 functionNo;
} RIIC_Config;

/* RH850/F1KM-S1 100-pin mux selections and ICU channels for both RIIC units. */
static const RIIC_Config riicConfig[ RIIC_UNIT_COUNT ] =
{
    { 0xFFCA0000UL, 76U, 77U, 79U, 0U, 11U, 12U, 1U },
    { 0xFFCA0080UL, 240U, 241U, 243U, 9U, 0U, 1U, 7U }
};
static Mutex riicMutex = MUTEX_INITIALIZER;

static uint32 RIIC_CheckResult( uint32 result );

/*-------------------------------------------------------------------------------------------------
    RIIC_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 RIIC_CheckResult( uint32 result )
{
    if ( result != RIIC_RESULT_OK )
    {
        Kernel_Fail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_SetInterrupts
-------------------------------------------------------------------------------------------------*/
static void RIIC_SetInterrupts( RIIC * this, uint8 mask )
{
    RIIC_IER( this ) = this->polling != 0U ? 0U : mask;
    ( void )RIIC_IER( this );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_SetupPins
-------------------------------------------------------------------------------------------------*/
static void RIIC_SetupPins( RIIC * this )
{
    PORT * sda = & this->sda;
    PORT * scl = & this->scl;

    PORT_SetDirection( sda, PORT_INPUT );
    PORT_SetDirection( scl, PORT_INPUT );
    PORT_SetMode( sda, PORT_MODE_GPIO );
    PORT_SetMode( scl, PORT_MODE_GPIO );
    PORT_SetFunction( sda, this->functionNo );
    PORT_SetFunction( scl, this->functionNo );
    PORT_SetPullup( sda, 1U );
    PORT_SetPullup( scl, 1U );
    PORT_SetInputBuffer( sda, 1U );
    PORT_SetInputBuffer( scl, 1U );
    PORT_SetOpenDrain( sda, 1U );
    PORT_SetOpenDrain( scl, 1U );
    PORT_SetBidirection( sda, 1U );
    PORT_SetBidirection( scl, 1U );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_ClearStatus
-------------------------------------------------------------------------------------------------*/
static void RIIC_ClearStatus( RIIC * this )
{
    ( void )RIIC_SR2( this );
    RIIC_SR2( this ) = ( uint8 )( 0xFFU ^ SR2_CLEAR_MASK );
    ( void )RIIC_SR2( this );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Finish
-------------------------------------------------------------------------------------------------*/
static void RIIC_Finish( RIIC * this, uint32 result )
{
    RIIC_SetInterrupts( this, 0U );
    this->result = result;
    this->state = RIIC_IDLE;
    if ( ( this->polling == 0U )
         && ( Kernel_EventSignalFromISR( & this->event ) != KERNEL_OK ) )
    {
        Kernel_Fail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Start
-------------------------------------------------------------------------------------------------*/
static void RIIC_Start( RIIC * this )
{
    this->state = RIIC_SEND_ADDRESS;
    RIIC_SetInterrupts( this, IER_TIE | IER_ERRORS );
    RIIC_CR2( this ) = ( uint8 )( RIIC_CR2( this ) | CR2_ST );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_TransmitInterrupt
-------------------------------------------------------------------------------------------------*/
static void RIIC_TransmitInterrupt( void * context )
{
    RIIC * this = ( RIIC * )context;
    uint8 status = RIIC_SR2( this );

    if ( ( status & ( SR2_AL | SR2_NACKF | SR2_TMOF ) ) != 0U )
    {
        return;
    }
    if ( this->state == RIIC_SEND_ADDRESS )
    {
        RIIC_DRT( this ) = ( uint8 )( this->address << 1U );
        this->state = RIIC_SEND_DATA;
    }
    else if ( ( this->state == RIIC_SEND_DATA )
              && ( this->index < this->size ) )
    {
        RIIC_DRT( this ) = this->data[ this->index ];
        this->index ++;
    }
    if ( ( this->state == RIIC_SEND_DATA )
         && ( this->index == this->size ) )
    {
        this->state = RIIC_WAIT_END;
        RIIC_SetInterrupts( this, IER_TEIE | IER_ERRORS );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC_EndInterrupt
-------------------------------------------------------------------------------------------------*/
static void RIIC_EndInterrupt( void * context )
{
    RIIC * this = ( RIIC * )context;
    uint8 status = RIIC_SR2( this );

    if ( ( status & ( SR2_AL | SR2_NACKF | SR2_TMOF ) ) != 0U )
    {
        RIIC_SetInterrupts( this, ( uint8 )( RIIC_IER( this ) & ~ IER_TEIE ) );
    }
    else if ( ( this->state == RIIC_WAIT_END )
              && ( ( status & SR2_TEND ) != 0U ) )
    {
        RIIC_SR2( this ) = ( uint8 )( 0xFFU ^ ( SR2_TEND | SR2_STOP ) );
        ( void )RIIC_SR2( this );
        this->state = RIIC_WAIT_STOP;
        RIIC_SetInterrupts( this, IER_SPIE | IER_ERRORS );
        RIIC_CR2( this ) = ( uint8 )( RIIC_CR2( this ) | CR2_SP );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC_EventInterrupt
-------------------------------------------------------------------------------------------------*/
static void RIIC_EventInterrupt( void * context )
{
    RIIC * this = ( RIIC * )context;
    uint8 status = RIIC_SR2( this );

    if ( ( status & SR2_AL ) != 0U )
    {
        RIIC_ClearStatus( this );
        RIIC_Finish( this, RIIC_RESULT_ARBITRATION_LOST );
    }
    else if ( ( status & SR2_TMOF ) != 0U )
    {
        RIIC_SetInterrupts( this, 0U );
        RIIC_CR1( this ) = CR1_ICE | CR1_IICRST | CR1_SOWP;
        RIIC_Finish( this, RIIC_RESULT_TIMEOUT );
    }
    else if ( ( this->state == RIIC_WAIT_BUS )
              && ( ( status & SR2_STOP ) != 0U ) )
    {
        RIIC_ClearStatus( this );
        if ( ( RIIC_CR2( this ) & CR2_BBSY ) == 0U )
        {
            RIIC_Start( this );
        }
    }
    else
    {
        if ( ( status & SR2_NACKF ) != 0U )
        {
            this->result = RIIC_RESULT_NACK;
            RIIC_SetInterrupts( this, IER_SPIE | IER_ALIE | IER_TMOIE );
            if ( this->state != RIIC_WAIT_STOP )
            {
                this->state = RIIC_WAIT_STOP;
                ( void )RIIC_SR2( this );
                RIIC_SR2( this ) = ( uint8 )( 0xFFU ^ SR2_STOP );
                ( void )RIIC_SR2( this );
                RIIC_CR2( this ) = ( uint8 )( RIIC_CR2( this ) | CR2_SP );
            }
        }
        if ( ( ( status & SR2_STOP ) != 0U )
             && ( this->state == RIIC_WAIT_STOP ) )
        {
            uint32 result = this->result;
            RIIC_ClearStatus( this );
            RIIC_Finish( this, result );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC_PollStep
-------------------------------------------------------------------------------------------------*/
static void RIIC_PollStep( RIIC * this )
{
    uint8 status = RIIC_SR2( this );

    if ( ( ( status & ( SR2_AL | SR2_NACKF | SR2_TMOF ) ) != 0U )
         || ( ( this->state == RIIC_WAIT_STOP )
             && ( ( status & SR2_STOP ) != 0U ) ) )
    {
        RIIC_EventInterrupt( this );
    }
    else if ( this->state == RIIC_WAIT_BUS )
    {
        if ( ( RIIC_CR2( this ) & CR2_BBSY ) == 0U )
        {
            RIIC_ClearStatus( this );
            RIIC_Start( this );
        }
    }
    else if ( ( ( this->state == RIIC_SEND_ADDRESS )
                  || ( this->state == RIIC_SEND_DATA ) )
              && ( ( status & SR2_TDRE ) != 0U ) )
    {
        RIIC_TransmitInterrupt( this );
    }
    else if ( ( this->state == RIIC_WAIT_END )
              && ( ( status & SR2_TEND ) != 0U ) )
    {
        RIIC_EndInterrupt( this );
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC_PollTransfer
-------------------------------------------------------------------------------------------------*/
static void RIIC_PollTransfer( RIIC * this )
{
    uint32 remaining = RIIC_POLL_TIMEOUT;
    uint32 previousState;
    uint16 previousIndex;

    while ( ( this->state != RIIC_IDLE )
         && ( remaining != 0UL ) )
    {
        previousState = this->state;
        previousIndex = this->index;
        RIIC_PollStep( this );
        if ( ( previousState != this->state )
             || ( previousIndex != this->index ) )
        {
            remaining = RIIC_POLL_TIMEOUT;
        }
        else
        {
            remaining--;
        }
    }
    if ( this->state != RIIC_IDLE )
    {
        if ( this->state != RIIC_WAIT_BUS )
        {
            RIIC_CR1( this ) = CR1_ICE | CR1_IICRST | CR1_SOWP;
        }
        this->state = RIIC_IDLE;
        this->result = RIIC_RESULT_TIMEOUT;
    }
}

/*-------------------------------------------------------------------------------------------------
    RIIC_CalculateBitRate
-------------------------------------------------------------------------------------------------*/
static void RIIC_CalculateBitRate ( uint32 clockHz, uint32 * clockSelect, uint32 * bitRate )
{
    uint32 cks;
    uint32 br;

    br = 0x1FUL;
    for ( cks = 0UL ; cks < 8UL ; cks ++ )
    {
        uint32 iicClock;
        uint32 cycles;
        uint32 halfPeriod;
        uint32 overhead;

        iicClock = RIIC_INTERNAL_CLOCK_HZ >> cks;
        cycles = iicClock / clockHz;
        halfPeriod = cycles / 2UL;
        if ( ( ( cycles & 1UL ) != 0UL )
             || ( ( iicClock % clockHz ) != 0UL ) )
        {
            halfPeriod ++;
        }

        /* SCLE and NFE are enabled; MR3 selects one noise-filter cycle. */
        overhead = ( cks == 0UL ) ? 4UL : 3UL;
        br = ( halfPeriod > overhead ) ? ( halfPeriod - overhead ) : 0UL;

        if ( br <= 0x1FUL )
        {
            break;
        }
    }

    if ( cks >= 8UL )
    {
        cks = 7UL;
        br  = 0x1FUL;
    }

    * clockSelect = cks;
    * bitRate = br;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_DisableInterrupts
-------------------------------------------------------------------------------------------------*/
static void RIIC_DisableInterrupts( RIIC * this )
{
    ICU_Disable( this->transmitChannel );
    ICU_Disable( this->eventChannel );
    ICU_Disable( this->endChannel );
    ICU_ClrRF( this->transmitChannel );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Configure
-------------------------------------------------------------------------------------------------*/
static uint32 RIIC_Configure( RIIC * this, uint32 clockHz )
{
    uint32 cks;
    uint32 br;

    RIIC_DisableInterrupts( this );
    this->state = RIIC_IDLE;
    Kernel_EventInit( & this->event );
    RIIC_SetupPins( this );

    RIIC_CR1( this ) = ( uint8 )( CR1_IICRST | CR1_SOWP );
    RIIC_CR1( this ) = ( uint8 )( CR1_IICRST | CR1_ICE | CR1_SOWP );

    RIIC_CalculateBitRate( clockHz, & cks, & br );

    RIIC_MR1( this ) = ( uint8 )( ( MR1_DEFAULT & ~ MR1_CKS_MASK ) | ( cks << 4U ) );
    RIIC_MR2( this ) = MR2_DEFAULT;
    RIIC_MR3( this ) = 0x00U;
    RIIC_FER( this ) = FER_DEFAULT;
    RIIC_SER( this ) = 0x00U;
    RIIC_SetInterrupts( this, 0U );
    RIIC_BRL( this ) = ( uint8 )br;
    RIIC_BRH( this ) = ( uint8 )br;

    RIIC_ClearStatus( this );
    RIIC_CR1( this ) = ( uint8 )( CR1_ICE | CR1_SOWP );
    PORT_SetMode( & this->sda, PORT_MODE_PERIPHERAL );
    PORT_SetMode( & this->scl, PORT_MODE_PERIPHERAL );
    PORT_SetDirection( & this->sda, PORT_OUTPUT );
    PORT_SetDirection( & this->scl, PORT_OUTPUT );

    /* Publish the callbacks before an ISR can run. */
    Kernel_DI( );
    ICU_SetCallback( this->transmitChannel, RIIC_TransmitInterrupt, this );
    ICU_SetCallback( this->eventChannel, RIIC_EventInterrupt, this );
    ICU_SetCallback( this->endChannel, RIIC_EndInterrupt, this );
    ICU_ClrRF( this->transmitChannel );
    ICU_Enable( this->transmitChannel );
    ICU_Enable( this->eventChannel );
    ICU_Enable( this->endChannel );
    Kernel_EI( );
    return RIIC_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_ReleaseInterrupts
-------------------------------------------------------------------------------------------------*/
static void RIIC_ReleaseInterrupts( RIIC * this )
{
    ICU_SetCallback( this->transmitChannel, NULL, NULL );
    ICU_SetCallback( this->eventChannel, NULL, NULL );
    ICU_SetCallback( this->endChannel, NULL, NULL );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Constructor
-------------------------------------------------------------------------------------------------*/
void    RIIC_Constructor( RIIC * this , uint8 unit )
{
    static const Mutex unlocked = MUTEX_INITIALIZER;
    const RIIC_Config * config;
    uint8   i;

    for ( i = 0U ; i < RIIC_UNIT_COUNT ; i ++ )
    {
        if ( ICU_GetContext( riicConfig[ i ].transmitChannel ) == this )
        {
            Kernel_Fail( );
            return;
        }
    }

    this->registers = NULL;
    this->transferMutex = unlocked;
    this->data = NULL;
    this->clockHz = 0UL;
    this->size = 0U;
    this->index = 0U;
    this->transmitChannel = ICU_CHANNEL_MAX;
    this->eventChannel = ICU_CHANNEL_MAX;
    this->endChannel = ICU_CHANNEL_MAX;
    this->address = 0U;
    this->functionNo = 0U;
    this->state = RIIC_IDLE;
    this->result = RIIC_RESULT_INVALID;
    this->owned = 0U;
    this->stopping = 0U;
    this->stopped = 0U;
    this->polling = 0U;
    Kernel_EventInit( & this->event );

    if ( ( uint32 )unit >= ( uint32 )RIIC_UNIT_COUNT )
    {
        return;
    }
    config = & riicConfig[ unit ];
    this->registers = ( volatile uint8 * )( uintptr )config->baseAddress;
    PORT_Constructor( & this->sda, config->port, config->sdaPin, PORT_INPUT );
    PORT_Constructor( & this->scl, config->port, config->sclPin, PORT_INPUT );
    this->transmitChannel = config->transmitChannel;
    this->eventChannel = config->eventChannel;
    this->endChannel = config->endChannel;
    this->functionNo = config->functionNo;

    RIIC_Initialize     ( this  , I2C_CLOCK_HZ );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Initialize( RIIC * this, uint32 clockHz )
{
    uint32 result = RIIC_RESULT_INVALID;
    void * owner;

    if ( ( this->registers == NULL )
         || ( clockHz == 0UL ) )
    {
        return RIIC_RESULT_INVALID;
    }
    MutexLock( &riicMutex );
    owner = ICU_GetContext( this->transmitChannel );
    if ( ( ( owner == NULL )
             || ( owner == this ) )
         && ( this->owned == 0U )
         && ( this->stopping == 0U )
         && ( this->stopped == 0U ) )
    {
        result = RIIC_Configure( this, clockHz );
        if ( result == RIIC_RESULT_OK )
        {
            this->clockHz = clockHz;
        }
        else
        {
            RIIC_ReleaseInterrupts( this );
        }
    }
    MutexUnlock( &riicMutex );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Stop
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Stop( RIIC * this )
{
    uint32 waitResult;
    uint32 result = RIIC_RESULT_OK;

    if ( ( ICU_GetContext( this->transmitChannel ) != this )
         || ( Kernel_IsThreadContext( ) == 0U ) )
    {
        return RIIC_CheckResult( RIIC_RESULT_INVALID );
    }
    MutexLock( &riicMutex );
    if ( ( this->stopping != 0U )
         || ( this->stopped != 0U ) )
    {
        result = RIIC_RESULT_INVALID;
    }
    else
    {
        this->stopping = 1U;
        while ( this->owned != 0U )
        {
            MutexUnlock( &riicMutex );
            waitResult = Kernel_Wait( 1U );
            MutexLock( &riicMutex );
            if ( waitResult != KERNEL_OK )
            {
                result = RIIC_RESULT_INVALID;
                break;
            }
        }
        if ( result == RIIC_RESULT_OK )
        {
            Kernel_DI( );
            if ( ( RIIC_CR2( this ) & CR2_BBSY ) != 0U )
            {
                result = RIIC_RESULT_INVALID;
            }
            else
            {
                RIIC_SetInterrupts( this, 0U );
                RIIC_DisableInterrupts( this );
                RIIC_CR1( this ) = ( uint8 )( CR1_ICE | CR1_IICRST | CR1_SOWP );
            }
            Kernel_EI( );
        }
        if ( result == RIIC_RESULT_OK )
        {
            PORT_SetDirection( & this->sda, PORT_INPUT );
            PORT_SetDirection( & this->scl, PORT_INPUT );
            PORT_SetMode( & this->sda, PORT_MODE_GPIO );
            PORT_SetMode( & this->scl, PORT_MODE_GPIO );
            RIIC_CR1( this ) = ( uint8 )( CR1_IICRST | CR1_SOWP );
            this->stopped = 1U;
        }
        this->stopping = 0U;
    }
    MutexUnlock( &riicMutex );
    return RIIC_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Wakeup
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Wakeup( RIIC * this )
{
    uint32 result = RIIC_RESULT_INVALID;

    if ( ( ICU_GetContext( this->transmitChannel ) != this )
         || ( Kernel_IsThreadContext( ) == 0U ) )
    {
        return RIIC_CheckResult( RIIC_RESULT_INVALID );
    }
    MutexLock( &riicMutex );
    if ( ( this->stopped != 0U )
         && ( this->stopping == 0U )
         && ( this->owned == 0U ) )
    {
        result = RIIC_Configure( this, this->clockHz );
        if ( result == RIIC_RESULT_OK )
        {
            this->stopped = 0U;
        }
    }
    MutexUnlock( &riicMutex );
    return RIIC_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RIIC_Write
-------------------------------------------------------------------------------------------------*/
uint32 RIIC_Write( RIIC * this, uint8 address7, const uint8 * data, uint16 size )
{
    uint32 waitResult;
    uint32 result;

    if ( ( ICU_GetContext( this->transmitChannel ) != this )
         || ( address7 > 0x7FU )
         || ( ( Kernel_IsRunning( ) != 0U )
             && ( Kernel_IsThreadContext( ) == 0U ) ) )
    {
        return RIIC_CheckResult( RIIC_RESULT_INVALID );
    }
    MutexLock( &this->transferMutex );
    MutexLock( &riicMutex );
    if ( ( this->owned != 0U )
         || ( this->stopping != 0U )
         || ( this->stopped != 0U ) )
    {
        MutexUnlock( &riicMutex );
        MutexUnlock( &this->transferMutex );
        return RIIC_CheckResult( RIIC_RESULT_INVALID );
    }
    this->owned = 1U;
    this->polling = ( uint8 )( Kernel_IsRunning( ) == 0U );
    MutexUnlock( &riicMutex );
    if ( Kernel_EventReset( & this->event ) != KERNEL_OK )
    {
        MutexLock( &riicMutex );
        this->owned = 0U;
        this->polling = 0U;
        MutexUnlock( &riicMutex );
        MutexUnlock( &this->transferMutex );
        return RIIC_CheckResult( RIIC_RESULT_INVALID );
    }
    ICU_ClrRF( this->transmitChannel );
    this->address = address7;
    this->data = data;
    this->size = size;
    this->index = 0U;
    this->result = RIIC_RESULT_OK;
    Kernel_DI( );
    RIIC_ClearStatus( this );
    if ( ( RIIC_CR2( this ) & CR2_BBSY ) != 0U )
    {
        this->state = RIIC_WAIT_BUS;
        RIIC_SetInterrupts( this, IER_SPIE );
    }
    else
    {
        RIIC_Start( this );
    }
    Kernel_EI( );
    if ( this->polling != 0U )
    {
        RIIC_PollTransfer( this );
        waitResult = KERNEL_OK;
    }
    else
    {
        waitResult = Kernel_EventWait( & this->event,
                                       ( ( uint32 )size + 1UL ) * RIIC_TIMEOUT_TICKS_PER_BYTE );
    }
    Kernel_DI( );
    if ( this->state != RIIC_IDLE )
    {
        RIIC_SetInterrupts( this, 0U );
        if ( this->state != RIIC_WAIT_BUS )
        {
            RIIC_CR1( this ) = CR1_ICE | CR1_IICRST | CR1_SOWP;
        }
        this->state = RIIC_IDLE;
        this->result = ( waitResult == KERNEL_TIMEOUT ) ? RIIC_RESULT_TIMEOUT : RIIC_RESULT_INVALID;
    }
    result = this->result;
    this->data = NULL;
    this->polling = 0U;
    Kernel_EI( );
    MutexLock( &riicMutex );
    this->owned = 0U;
    MutexUnlock( &riicMutex );
    MutexUnlock( &this->transferMutex );
    return RIIC_CheckResult( result );
}
