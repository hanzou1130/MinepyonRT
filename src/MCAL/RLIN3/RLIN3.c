/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"
#include "RLIN3.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define RLIN3_BASE_ADDRESS       0xFFCE2000UL
#define RLIN3_TIMEOUT_LOOP       200000UL
#define RLIN3_OVERSAMPLE_COUNT   13UL
#define RLIN3_TX_TIMEOUT_TICKS_PER_BYTE 20UL

#define RLIN3_REG_LWBR           0x01UL
#define RLIN3_REG_LBRP01         0x02UL
#define RLIN3_REG_LMD            0x08UL
#define RLIN3_REG_LBFC           0x09UL
#define RLIN3_REG_LUOR1          0x21UL
#define RLIN3_REG_LEDE           0x0DUL
#define RLIN3_REG_LCUC           0x0EUL
#define RLIN3_REG_LMST           0x11UL
#define RLIN3_REG_LST            0x12UL
#define RLIN3_REG_LEST           0x13UL
#define RLIN3_REG_LUOER          0x20UL
#define RLIN3_REG_LUTDR          0x24UL
#define RLIN3_REG_LURDR          0x26UL

#define RLIN3_LMST_OMM0          0x01U
#define RLIN3_LST_UTS            0x10U
#define RLIN3_LMD_UART           0x01U
#define RLIN3_LBFC_8N1           0x00U
#define RLIN3_LUOER_TX_ENABLE    0x01U
#define RLIN3_LUOER_RX_ENABLE    0x02U
#define RLIN3_LUOR1_UTIGTS       0x08U
#define RLIN3_RX_ERRORS          0x0CU
#define RLIN3_TX_CHANNEL         34U
#define RLIN3_RX_CHANNEL         35U
#define RLIN3_STATUS_CHANNEL     36U

#define PORT_BASE                0xFFC10000UL
#define PORT_PPCMD_UNLOCK        0x000000A5UL
#define PORT_NO                  0U
#define PORT_PIN_TX              2U
#define PORT_PIN_RX              3U
#define PORT_PIN_MASK            ( ( 1U << PORT_PIN_TX ) | ( 1U << PORT_PIN_RX ) )
#define PORT_PIN_TX_MASK         ( 1U << PORT_PIN_TX )
#define PORT_PIN_RX_MASK         ( 1U << PORT_PIN_RX )
#define PORT_ADDRESS( offset )   ( PORT_BASE + ( offset ) + PORT_NO * 4UL )
#define PORT_PM                  REG16( PORT_ADDRESS( 0x0300UL ) )
#define PORT_PMC                 REG16( PORT_ADDRESS( 0x0400UL ) )
#define PORT_PFC                 REG16( PORT_ADDRESS( 0x0500UL ) )
#define PORT_PFCE                REG16( PORT_ADDRESS( 0x0600UL ) )
#define PORT_PFCAE               REG16( PORT_ADDRESS( 0x0A00UL ) )
#define PORT_PIBC                REG16( PORT_ADDRESS( 0x4000UL ) )
#define PORT_PBDC                REG16( PORT_ADDRESS( 0x4100UL ) )
#define PORT_PIPC                REG16( PORT_ADDRESS( 0x4200UL ) )
#ifndef PORT_PPCMD
#define PORT_PPCMD               REG32( PORT_ADDRESS( 0x4C00UL ) )
#endif

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static Mutex serialMutex = Mutex_INITIALIZER;
static Mutex receiveMutex = Mutex_INITIALIZER;
static RLIN3 * receiveDevice;
static RLIN3 * transmitDevice;

/*-------------------------------------------------------------------------------------------------
    RLIN3_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 RLIN3_CheckResult( uint32 result )
{
    if ( result != VDI_OK )
    {
        KernelFail( );
    }
    return result;
}

#ifndef RLIN3_WRITE_BYTE
#define RLIN3_WRITE_BYTE( device, byte ) ( * RLIN3_Reg8( device, RLIN3_REG_LUTDR ) = ( byte ) )
#endif

/*-------------------------------------------------------------------------------------------------
    RLIN3_Reg8
-------------------------------------------------------------------------------------------------*/
static volatile uint8 * RLIN3_Reg8( RLIN3 * this, uint32 offset )
{
    return ( volatile uint8 * )( uintptr )( ( uintptr )this->registers + offset );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Reg16
-------------------------------------------------------------------------------------------------*/
static volatile uint16 * RLIN3_Reg16( RLIN3 * this, uint32 offset )
{
    return ( volatile uint16 * )( uintptr )( ( uintptr )this->registers + offset );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_ReceiveFault
-------------------------------------------------------------------------------------------------*/
static void RLIN3_ReceiveFault( RLIN3 * this )
{
    this->rxDiscardTo = this->rxWrite;
    this->rxErrorGeneration ++;
    this->rxDropping = 1U;
    this->rxLastCR = 0U;
    if ( Kernel_EventSignalFromISR( & this->rxEvent ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_ReceiveByte
-------------------------------------------------------------------------------------------------*/
static void RLIN3_ReceiveByte( RLIN3 * this, uint8 byte )
{
    /* The ISR owns rxWrite; RLIN3_Receive owns rxRead. */
    uint16 next;

    if ( this->rxDropping == 0U )
    {
        next = ( uint16 )( ( this->rxWrite + 1U ) % RLIN3_RX_BUFFER_SIZE );
        if ( next != this->rxRead )
        {
            uint8 wasEmpty = ( uint8 )( this->rxRead == this->rxWrite );

            this->rxBuffer[ this->rxWrite ] = byte;
            this->rxWrite = next;
            this->rxLastCR = ( uint8 )( byte == '\r' );
            if ( wasEmpty != 0U && Kernel_EventSignalFromISR( & this->rxEvent ) != KERNEL_OK )
            {
                KernelFail( );
            }
            return;
        }
        this->rxDiscardTo = this->rxWrite;
        this->rxErrorGeneration ++;
        this->rxDropping = 1U;
        if ( Kernel_EventSignalFromISR( & this->rxEvent ) != KERNEL_OK )
        {
            KernelFail( );
        }
    }
    if ( this->rxLastCR != 0U && byte == '\n' )
    {
        this->rxDropping = 0U;
        this->rxResyncAfterStop = 0U;
    }
    this->rxLastCR = ( uint8 )( byte == '\r' );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_StartTransmitByte
-------------------------------------------------------------------------------------------------*/
static void RLIN3_StartTransmitByte( RLIN3 * this )
{
    const char * text = this->txText;

    this->txText = text + 1;
    RLIN3_WRITE_BYTE( this, ( uint8 )* text );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_TransmitInterrupt
-------------------------------------------------------------------------------------------------*/
static void RLIN3_TransmitInterrupt( void )
{
    RLIN3 * device = transmitDevice;

    if ( device == NULL )
    {
        KernelFail( );
        return;
    }
    if ( ICU_ClrRF( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK )
    {
        KernelFail( );
    }
    if ( device->txActive == 0U )
    {
        return;
    }
    if ( * device->txText != '\0' )
    {
        RLIN3_StartTransmitByte( device );
        return;
    }

    device->txActive = 0U;
    device->txText = NULL;
    if ( ICU_Disable( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
         Kernel_EventSignalFromISR( & device->txEvent ) != KERNEL_OK )
    {
        KernelFail( );
    }
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_ReceiveInterrupt
-------------------------------------------------------------------------------------------------*/
static void RLIN3_ReceiveInterrupt( void )
{
    RLIN3 * device = receiveDevice;
    uint8 byte = * RLIN3_Reg8( device, RLIN3_REG_LURDR );
    uint8 errors = * RLIN3_Reg8( device, RLIN3_REG_LEST ) & RLIN3_RX_ERRORS;

    if ( errors != 0U )
    {
        * RLIN3_Reg8( device, RLIN3_REG_LEST ) = 0U;
        /* Restart may catch a frame in progress; discard until CRLF. */
        if ( device->rxResyncAfterStop != 0U )
        {
            device->rxLastCR = 0U;
        }
        else
        {
            RLIN3_ReceiveFault( device );
        }
    }
    else
    {
        RLIN3_ReceiveByte( device, byte );
    }
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_StatusInterrupt
-------------------------------------------------------------------------------------------------*/
static void RLIN3_StatusInterrupt( void )
{
    RLIN3 * device = receiveDevice;
    uint8 errors = * RLIN3_Reg8( device, RLIN3_REG_LEST ) & RLIN3_RX_ERRORS;

    if ( errors != 0U )
    {
        uint8 byte = * RLIN3_Reg8( device, RLIN3_REG_LURDR );
        ( void )byte;
        * RLIN3_Reg8( device, RLIN3_REG_LEST ) = 0U;
        if ( device->rxResyncAfterStop != 0U )
        {
            device->rxLastCR = 0U;
        }
        else
        {
            RLIN3_ReceiveFault( device );
        }
        if ( ICU_ClrRF( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK )
        {
            KernelFail( );
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    Port_Write
-------------------------------------------------------------------------------------------------*/
static void Port_Write( volatile uint16 * reg, uint16 value )
{
    PORT_PPCMD = PORT_PPCMD_UNLOCK;
    * reg = value;
    * reg = ( uint16 )~value;
    * reg = value;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_WaitForMode
-------------------------------------------------------------------------------------------------*/
static uint32 RLIN3_WaitForMode( RLIN3 * this, uint8 resetMode )
{
    uint32 count;

    for ( count = 0UL; count < RLIN3_TIMEOUT_LOOP; count ++ )
    {
        if ( resetMode != 0U )
        {
            if ( ( * RLIN3_Reg8( this, RLIN3_REG_LMST ) & RLIN3_LMST_OMM0 ) == 0U )
            {
                return VDI_OK;
            }
        }
        else if ( ( * RLIN3_Reg8( this, RLIN3_REG_LMST ) & RLIN3_LMST_OMM0 ) != 0U )
        {
            return VDI_OK;
        }
    }

    return VDI_TIMEOUT;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_SetupPins
-------------------------------------------------------------------------------------------------*/
static void RLIN3_SetupPins( void )
{
    uint16 value;

    Port_Write( & PORT_PMC, ( uint16 )( PORT_PMC & ~PORT_PIN_MASK ) );
    Port_Write( & PORT_PIPC, ( uint16 )( PORT_PIPC & ~PORT_PIN_MASK ) );
    Port_Write( & PORT_PBDC, ( uint16 )( PORT_PBDC & ~PORT_PIN_MASK ) );

    /* RLIN30TX and RLIN30RX are the second alternate function. */
    value = ( uint16 )( PORT_PFC | PORT_PIN_MASK );
    Port_Write( & PORT_PFC, value );
    value = ( uint16 )( PORT_PFCE & ~PORT_PIN_MASK );
    Port_Write( & PORT_PFCE, value );
    value = ( uint16 )( PORT_PFCAE & ~PORT_PIN_MASK );
    Port_Write( & PORT_PFCAE, value );

    value = ( uint16 )( ( PORT_PM | PORT_PIN_RX_MASK ) & ~PORT_PIN_TX_MASK );
    Port_Write( & PORT_PM, value );
    Port_Write( & PORT_PIBC, ( uint16 )( PORT_PIBC | PORT_PIN_RX_MASK ) );
    Port_Write( & PORT_PMC, ( uint16 )( PORT_PMC | PORT_PIN_MASK ) );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Initialize
-------------------------------------------------------------------------------------------------*/
static uint32 RLIN3_Initialize( RLIN3 * this )
{
    uint32 result;

    RLIN3_SetupPins( );

    * RLIN3_Reg8( this, RLIN3_REG_LCUC ) = 0U;
    result = RLIN3_WaitForMode( this, 1U );
    if ( result != VDI_OK )
    {
        return result;
    }

    /* 40 MHz / 13 samples gives 3.077 Mbps, the closest RLIN30 divisor to 3 Mbps. */
    * RLIN3_Reg8( this, RLIN3_REG_LWBR ) = ( uint8 )( RLIN3_OVERSAMPLE_COUNT - 1UL ) << 4U;
    * RLIN3_Reg16( this, RLIN3_REG_LBRP01 ) = 0U;
    * RLIN3_Reg8( this, RLIN3_REG_LMD ) = RLIN3_LMD_UART;
    * RLIN3_Reg8( this, RLIN3_REG_LBFC ) = RLIN3_LBFC_8N1;
    * RLIN3_Reg8( this, RLIN3_REG_LUOR1 ) = RLIN3_LUOR1_UTIGTS;
    * RLIN3_Reg8( this, RLIN3_REG_LEDE ) = RLIN3_RX_ERRORS;

    * RLIN3_Reg8( this, RLIN3_REG_LCUC ) = 1U;
    result = RLIN3_WaitForMode( this, 0U );
    if ( result != VDI_OK )
    {
        return result;
    }

    receiveDevice = this;
    if ( ICU_SetCallback( RLIN3_TX_CHANNEL, RLIN3_TransmitInterrupt ) != ICU_RESULT_OK ||
         ICU_SetCallback( RLIN3_RX_CHANNEL, RLIN3_ReceiveInterrupt ) != ICU_RESULT_OK ||
         ICU_SetCallback( RLIN3_STATUS_CHANNEL, RLIN3_StatusInterrupt ) != ICU_RESULT_OK ||
         ICU_ClrRF( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_ClrRF( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_ClrRF( RLIN3_STATUS_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Disable( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Enable( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK )
    {
        return VDI_INVALID;
    }
    if ( ICU_Enable( RLIN3_STATUS_CHANNEL ) != ICU_RESULT_OK )
    {
        if ( ICU_Disable( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK )
        {
            KernelFail( );
        }
        return VDI_INVALID;
    }
    * RLIN3_Reg8( this, RLIN3_REG_LUOER ) = RLIN3_LUOER_TX_ENABLE | RLIN3_LUOER_RX_ENABLE;
    return VDI_OK;
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Stop
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Stop( RLIN3 * this )
{
    uint32 psw;
    uint32 result = VDI_OK;
    uint32 count;

    if ( this == NULL || Kernel_IsThreadContext( ) == 0U )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    if ( MutexLock( & serialMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    if ( this->initialized == 0U || this != receiveDevice || this->stopped != 0U )
    {
        result = VDI_INVALID;
    }
    else
    {
        for ( count = 0UL; count < RLIN3_TIMEOUT_LOOP; count ++ )
        {
            if ( ( * RLIN3_Reg8( this, RLIN3_REG_LST ) & RLIN3_LST_UTS ) == 0U )
            {
                break;
            }
        }
        if ( count == RLIN3_TIMEOUT_LOOP )
        {
            result = VDI_TIMEOUT;
        }
        else
        {
            psw = Kernel_ArchLock( );
            if ( ICU_Disable( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
                 ICU_Disable( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK ||
                 ICU_Disable( RLIN3_STATUS_CHANNEL ) != ICU_RESULT_OK )
            {
                result = VDI_INVALID;
            }
            else
            {
                * RLIN3_Reg8( this, RLIN3_REG_LCUC ) = 0U;
                result = RLIN3_WaitForMode( this, 1U );
                if ( result == VDI_OK )
                {
                    this->rxStopDiscardTo = this->rxWrite;
                    this->rxRead = this->rxWrite;
                    this->rxStopGeneration ++;
                    this->rxDropping = 1U;
                    this->rxLastCR = 0U;
                    this->rxResyncAfterStop = 1U;
                    this->stopped = 1U;
                }
            }
            Kernel_ArchUnlock( psw );
        }
    }
    if ( MutexUnlock( & serialMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    return RLIN3_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Resume
-------------------------------------------------------------------------------------------------*/
uint32 RLIN3_Resume( RLIN3 * this )
{
    uint32 psw;
    uint32 result = VDI_OK;

    if ( this == NULL || Kernel_IsThreadContext( ) == 0U )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    if ( MutexLock( & serialMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    psw = Kernel_ArchLock( );
    if ( this->initialized == 0U || this != receiveDevice || this->stopped == 0U )
    {
        result = VDI_INVALID;
    }
    else
    {
        * RLIN3_Reg8( this, RLIN3_REG_LCUC ) = 1U;
        result = RLIN3_WaitForMode( this, 0U );
        if ( result == VDI_OK )
        {
            if ( ICU_ClrRF( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
                 ICU_ClrRF( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK ||
                 ICU_ClrRF( RLIN3_STATUS_CHANNEL ) != ICU_RESULT_OK ||
                 ICU_Enable( RLIN3_RX_CHANNEL ) != ICU_RESULT_OK ||
                 ICU_Enable( RLIN3_STATUS_CHANNEL ) != ICU_RESULT_OK )
            {
                result = VDI_INVALID;
            }
            else
            {
                this->stopped = 0U;
                * RLIN3_Reg8( this, RLIN3_REG_LUOER ) = RLIN3_LUOER_TX_ENABLE | RLIN3_LUOER_RX_ENABLE;
            }
        }
    }
    Kernel_ArchUnlock( psw );
    if ( MutexUnlock( & serialMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    return RLIN3_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_TransmitUnlocked
-------------------------------------------------------------------------------------------------*/
static uint32 RLIN3_TransmitUnlocked( VDI * this, const char * text )
{
    RLIN3 * device;
    uint32 length = 0U;
    uint32 count;
    uint32 timeoutTicks;
    uint32 waitResult;
    uint32 psw;

    if ( ( this == NULL ) || ( text == NULL ) || ( this->context == NULL ) )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }

    device = ( RLIN3 * )this->context;
    if ( device->initialized == 0U || device->stopped != 0U )
    {
        return RLIN3_CheckResult( VDI_NOT_INITIALIZED );
    }

    while ( text[ length ] != '\0' )
    {
        if ( length >= 0x7FFFFFFFUL )
        {
            return RLIN3_CheckResult( VDI_INVALID );
        }
        length ++;
    }
    if ( length == 0U )
    {
        return VDI_OK;
    }

    for ( count = 0UL; count < RLIN3_TIMEOUT_LOOP; count ++ )
    {
        if ( ( * RLIN3_Reg8( device, RLIN3_REG_LST ) & RLIN3_LST_UTS ) == 0U )
        {
            break;
        }
    }
    if ( count >= RLIN3_TIMEOUT_LOOP )
    {
        return RLIN3_CheckResult( VDI_TIMEOUT );
    }

    if ( Kernel_EventReset( & device->txEvent ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }

    psw = Kernel_ArchLock( );
    device->txText = text;
    device->txActive = 1U;
    transmitDevice = device;
    if ( ICU_ClrRF( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_Enable( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK )
    {
        device->txActive = 0U;
        device->txText = NULL;
        Kernel_ArchUnlock( psw );
        return RLIN3_CheckResult( VDI_INVALID );
    }
    RLIN3_StartTransmitByte( device );
    Kernel_ArchUnlock( psw );

    if ( length > 0x7FFFFFFFUL / RLIN3_TX_TIMEOUT_TICKS_PER_BYTE )
    {
        timeoutTicks = 0x7FFFFFFFUL;
    }
    else
    {
        timeoutTicks = length * RLIN3_TX_TIMEOUT_TICKS_PER_BYTE;
    }
    waitResult = Kernel_EventWait( & device->txEvent, timeoutTicks );
    if ( waitResult == KERNEL_OK )
    {
        return VDI_OK;
    }

    psw = Kernel_ArchLock( );
    if ( device->txActive == 0U )
    {
        Kernel_ArchUnlock( psw );
        return VDI_OK;
    }
    device->txActive = 0U;
    device->txText = NULL;
    Kernel_ArchUnlock( psw );
    if ( ICU_Disable( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK ||
         ICU_ClrRF( RLIN3_TX_CHANNEL ) != ICU_RESULT_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    return RLIN3_CheckResult( waitResult == KERNEL_TIMEOUT ? VDI_TIMEOUT : VDI_INVALID );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Transmit
-------------------------------------------------------------------------------------------------*/
static uint32 RLIN3_Transmit( VDI * this, const char * text )
{
    uint32 result;

    if ( MutexLock( & serialMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    result = RLIN3_TransmitUnlocked( this, text );
    if ( MutexUnlock( & serialMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    return RLIN3_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Receive
-------------------------------------------------------------------------------------------------*/
static uint32 RLIN3_Receive( VDI *this, char *text, uint32 size )
{
    RLIN3   *device;
    uint32  length      = 0U;
    uint32  result      = VDI_OK;
    uint8   pendingCR   = 0U;
    uint32  errorGeneration;
    uint32  psw;

    if ( this == NULL || this->context == NULL || text == NULL || size == 0U )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }

    device = ( RLIN3 * )this->context;
    if ( device->initialized == 0U )
    {
        return RLIN3_CheckResult( VDI_NOT_INITIALIZED );
    }

    if ( MutexLock( & receiveMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }
    errorGeneration = device->rxHandledErrorGeneration;
    text[ 0 ] = '\0';
    for ( ; ; )
    {
        uint8 byte = 0U;

        psw = Kernel_ArchLock( );
        if ( device->rxHandledStopGeneration != device->rxStopGeneration )
        {
            device->rxHandledStopGeneration = device->rxStopGeneration;
            device->rxRead = device->rxStopDiscardTo;
            length = 0U;
            pendingCR = 0U;
            text[ 0 ] = '\0';
        }
        if ( device->rxErrorGeneration != errorGeneration )
        {
            errorGeneration = device->rxErrorGeneration;
            device->rxHandledErrorGeneration = errorGeneration;
            device->rxRead = device->rxDiscardTo;
            text[ 0 ] = '\0';
            result = VDI_RECEIVE_ERROR;
            Kernel_ArchUnlock( psw );
            break;
        }
        if ( device->rxRead == device->rxWrite || device->stopped != 0U )
        {
            Kernel_ArchUnlock( psw );
            if ( Kernel_EventWait( & device->rxEvent, KERNEL_EVENT_WAIT_FOREVER ) != KERNEL_OK )
            {
                text[ 0 ] = '\0';
                result = VDI_INVALID;
                break;
            }
            continue;
        }

        byte = device->rxBuffer[ device->rxRead ];
        device->rxRead = ( uint16 )( ( device->rxRead + 1U ) % RLIN3_RX_BUFFER_SIZE );
        Kernel_ArchUnlock( psw );
        if ( pendingCR != 0U )
        {
            if ( byte == '\n' )
            {
                psw = Kernel_ArchLock( );
                if ( device->rxHandledStopGeneration != device->rxStopGeneration )
                {
                    Kernel_ArchUnlock( psw );
                    continue;
                }
                if ( device->rxErrorGeneration != errorGeneration )
                {
                    errorGeneration = device->rxErrorGeneration;
                    device->rxHandledErrorGeneration = errorGeneration;
                    device->rxRead = device->rxDiscardTo;
                    text[ 0 ] = '\0';
                    result = VDI_RECEIVE_ERROR;
                }
                else
                {
                    text[ length ] = '\0';
                }
                Kernel_ArchUnlock( psw );
                break;
            }
            if ( length < size - 1U )
            {
                text[ length ++ ] = '\r';
            }
        }
        pendingCR = ( uint8 )( byte == '\r' );
        if ( pendingCR == 0U && length < size - 1U )
        {
            text[ length ++ ] = ( char )byte;
        }
    }
    if ( MutexUnlock( & receiveMutex ) != KERNEL_OK )
    {
        return RLIN3_CheckResult( VDI_INVALID );
    }

    return RLIN3_CheckResult( result );
}

/*-------------------------------------------------------------------------------------------------
    RLIN3_Constructor
-------------------------------------------------------------------------------------------------*/
void RLIN3_Constructor( RLIN3 * this, uint8 unit )
{
    uint32 result;

    if ( this == NULL )
    {
        KernelFail( );
        return;
    }

    this->vdi.Transmit  = RLIN3_Transmit;
    this->vdi.Receive   = RLIN3_Receive;
    this->vdi.context   = this;

    Kernel_EventInit( & this->rxEvent );
    Kernel_EventInit( & this->txEvent );
    this->registers     = ( volatile uint8 * )( uintptr )RLIN3_BASE_ADDRESS;
    this->unit          = unit;
    this->initialized   = 0U;
    this->stopped       = 0U;
    this->rxRead        = 0U;
    this->rxWrite       = 0U;
    this->rxDiscardTo   = 0U;
    this->rxStopDiscardTo = 0U;
    this->rxErrorGeneration = 0U;
    this->rxHandledErrorGeneration = 0U;
    this->rxStopGeneration = 0U;
    this->rxHandledStopGeneration = 0U;
    this->rxDropping    = 0U;
    this->rxLastCR      = 0U;
    this->rxResyncAfterStop = 0U;
    this->txText        = NULL;
    this->txActive      = 0U;

    if ( unit != UNIT0 )
    {
        KernelFail( );
        return;
    }

    result = RLIN3_Initialize( this );
    if ( result == VDI_OK )
    {
        this->initialized = 1U;
    }
    else
    {
        KernelFail( );
    }
}
