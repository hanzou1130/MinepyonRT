/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <builtin.h>
#include <stddef.h>
#include "type.h"
#include "Flash.h"
#include "ICU.h"
#include "Kernel.h"
#include "Mutex.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define FLASH_DATA_BASE         0xFF200000UL
#define FLASH_FACI              0xFFA20000UL
#define FLASH_FASTAT            REG8( 0xFFA10010UL )
#define FLASH_FAEINT            REG8( 0xFFA10014UL )
#define FLASH_FSADDR            REG32( 0xFFA10030UL )
#define FLASH_FEADDR            REG32( 0xFFA10034UL )
#define FLASH_FSTATR            REG32( 0xFFA10080UL )
#define FLASH_FENTRYR           REG16( 0xFFA10084UL )
#define FLASH_FRTSTAT           REG8( 0xFFA10098UL )
#define FLASH_FBCCNT            REG8( 0xFFA100D0UL )
#define FLASH_FBCSTAT           REG8( 0xFFA100D4UL )
#define FLASH_FPSADDR           REG32( 0xFFA100D8UL )
#define FLASH_FPCKAR            REG16( 0xFFA100E4UL )
#define FLASH_DFECCCTL          REG16( 0xFFC62A00UL )
#define FLASH_DFERSTR           REG8( 0xFFC62A04UL )
#define FLASH_DFERSTC           REG8( 0xFFC62A08UL )
#define FLASH_DFOVFSTR          REG8( 0xFFC62A0CUL )
#define FLASH_DFOVFSTC          REG8( 0xFFC62A10UL )
#define FLASH_DFERRINT          REG8( 0xFFC62A14UL )
#define FLASH_DFEADR            REG32( 0xFFC62A18UL )
#define FLASH_DFTSTCTL          REG16( 0xFFC62A1CUL )
#define FLASH_READY            0x00008000UL
#define FLASH_STATUS_ERRORS    0x0003733CUL
#define FLASH_ACCESS_ERRORS    0x98U
#define FLASH_DATA_PE_MODE      0x0080U
#define FLASH_ERROR_IRQ         110U
#define FLASH_READY_IRQ         111U
#define FLASH_BLANKCHECK_WORDS  512U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static Mutex flashMutex = MUTEX_INITIALIZER;
static Flash *flashOwner;
static uint8 flashSavedFaeint;
static uint8 flashConfigured;
static uint8 flashResetRequired;

/*-------------------------------------------------------------------------------------------------
    Flash_Unlock
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Unlock( uint32 result )
{
    if ( MutexUnlock( &flashMutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
        return FLASH_RESULT_KERNEL_ERROR;
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Lock
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Lock( Flash *this )
{
    if ( MutexLock( &flashMutex ) != KERNEL_OK )
    {
        return FLASH_RESULT_KERNEL_ERROR;
    }
    if ( ( flashOwner != this )
         || ( this->initialized == 0U ) )
    {
        return Flash_Unlock( FLASH_RESULT_NOT_INITIALIZED );
    }
    return FLASH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Flash_WaitReady
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_WaitReady( Flash *this , uint32 milliseconds )
{
    uint32 start = Kernel_GetTicks( );
    uint32 budget = ( uint32 )this->cpuFrequencyMHz * milliseconds * 1000UL;
    uint8 running = Kernel_IsRunning( );

    while ( ( FLASH_FSTATR & FLASH_READY ) == 0UL )
    {
        if ( ( budget == 0UL )
             || ( ( running != 0U )
                  && ( ( uint32 )( Kernel_GetTicks( ) - start ) > milliseconds ) ) )
        {
            return FLASH_RESULT_TIMEOUT;
        }
        budget--;
    }
    return FLASH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Flash_SetMode
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_SetMode( Flash *this , uint16 mode )
{
    uint32 start = Kernel_GetTicks( );
    uint32 budget = ( uint32 )this->cpuFrequencyMHz * 1000UL;
    uint8 running = Kernel_IsRunning( );

    FLASH_FENTRYR = 0xAA00U | mode;
    __syncp( );
    while ( FLASH_FENTRYR != mode )
    {
        if ( ( budget == 0UL )
             || ( ( running != 0U )
                  && ( ( uint32 )( Kernel_GetTicks( ) - start ) > 1UL ) ) )
        {
            return FLASH_RESULT_TIMEOUT;
        }
        budget--;
    }
    return FLASH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Status
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Status( Flash *this )
{
    this->lastStatus = FLASH_FSTATR;
    this->lastAccessStatus = FLASH_FASTAT;
    if ( ( this->lastStatus & 0x00002000UL ) != 0UL )
    {
        return FLASH_RESULT_ERASE_ERROR;
    }
    if ( ( this->lastStatus & 0x00001000UL ) != 0UL )
    {
        return FLASH_RESULT_WRITE_ERROR;
    }
    if ( ( ( this->lastStatus & ( FLASH_READY | FLASH_STATUS_ERRORS ) ) != FLASH_READY )
         || ( ( this->lastAccessStatus & ( FLASH_ACCESS_ERRORS | 1U ) ) != 0U ) )
    {
        return FLASH_RESULT_HARDWARE_ERROR;
    }
    return FLASH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Recover
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Recover( Flash *this )
{
    uint8 attempt;
    uint8 access;

    if ( FLASH_FENTRYR == 0U )
    {
        if ( ( ( FLASH_FSTATR & ( FLASH_READY | FLASH_STATUS_ERRORS ) ) == FLASH_READY )
             && ( ( FLASH_FASTAT & FLASH_ACCESS_ERRORS ) == 0U ) )
        {
            return FLASH_RESULT_OK;
        }
        flashResetRequired = 1U;
        return FLASH_RESULT_RESET_REQUIRED;
    }
    for ( attempt = 0U ; attempt < 2U ; attempt++ )
    {
        access = FLASH_FASTAT;
        if ( ( access & 0x88U ) != 0U )
        {
            FLASH_FASTAT = 0U;
        }
        REG8( FLASH_FACI ) = 0xB3U;
        __syncp( );
        if ( ( Flash_WaitReady( this , 1UL ) == FLASH_RESULT_OK )
             && ( ( FLASH_FASTAT & FLASH_ACCESS_ERRORS ) == 0U )
             && ( ( FLASH_FSTATR & FLASH_STATUS_ERRORS ) == 0UL ) )
        {
            if ( Flash_SetMode( this , 0U ) == FLASH_RESULT_OK )
            {
                return FLASH_RESULT_OK;
            }
            break;
        }
    }
    flashResetRequired = 1U;
    return FLASH_RESULT_RESET_REQUIRED;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Enter
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Enter( Flash *this )
{
    uint32 result;
    uint16 mode;

    if ( ( FLASH_FENTRYR != 0U )
         || ( ( FLASH_FSTATR & FLASH_READY ) == 0UL ) )
    {
        this->initialized = 0U;
        return FLASH_RESULT_BUSY;
    }
    result = Flash_Status( this );
    if ( result == FLASH_RESULT_OK )
    {
        result = Flash_SetMode( this , FLASH_DATA_PE_MODE );
        if ( result == FLASH_RESULT_OK )
        {
            return FLASH_RESULT_OK;
        }
        this->lastStatus = FLASH_FSTATR;
        this->lastAccessStatus = FLASH_FASTAT;
        mode = FLASH_FENTRYR;
        if ( mode == FLASH_DATA_PE_MODE )
        {
            result = Flash_Recover( this ) == FLASH_RESULT_OK
                     ? FLASH_RESULT_TIMEOUT : FLASH_RESULT_RESET_REQUIRED;
        }
        else if ( mode != 0U )
        {
            flashResetRequired = 1U;
            result = FLASH_RESULT_RESET_REQUIRED;
        }
    }
    this->initialized = 0U;
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Finish
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Finish( Flash *this , uint32 result )
{
    if ( ( result == FLASH_RESULT_OK )
         || ( result == FLASH_RESULT_BLANK )
         || ( result == FLASH_RESULT_NOT_BLANK ) )
    {
        if ( Flash_SetMode( this , 0U ) != FLASH_RESULT_OK )
        {
            result = FLASH_RESULT_TIMEOUT;
        }
    }
    if ( ( result != FLASH_RESULT_OK )
         && ( result != FLASH_RESULT_BLANK )
         && ( result != FLASH_RESULT_NOT_BLANK ) )
    {
        if ( result == FLASH_RESULT_TIMEOUT )
        {
            this->lastStatus = FLASH_FSTATR;
            this->lastAccessStatus = FLASH_FASTAT;
        }
        this->initialized = 0U;
        if ( Flash_Recover( this ) != FLASH_RESULT_OK )
        {
            result = FLASH_RESULT_RESET_REQUIRED;
        }
    }
    ICU_ClrRF( FLASH_ERROR_IRQ );
    ICU_ClrRF( FLASH_READY_IRQ );
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Command
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_Command( Flash *this , uint8 command , uint32 milliseconds )
{
    uint32 result;

    REG8( FLASH_FACI ) = command;
    REG8( FLASH_FACI ) = 0xD0U;
    __syncp( );
    result = Flash_WaitReady( this , milliseconds );
    if ( result == FLASH_RESULT_OK )
    {
        result = Flash_Status( this );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Flash_CheckRange
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_CheckRange( uint32 offset , uint16 wordCount )
{
    if ( ( ( offset % FLASH_WORD_SIZE ) != 0UL )
         || ( offset > FLASH_SIZE_BYTES ) )
    {
        return FLASH_RESULT_RANGE_ERROR;
    }
    if ( wordCount > ( FLASH_SIZE_BYTES - offset ) / FLASH_WORD_SIZE )
    {
        return FLASH_RESULT_RANGE_ERROR;
    }
    return FLASH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Flash_CheckBlank
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_CheckBlank( Flash *this , uint32 offset , uint16 wordCount )
{
    uint16 count;
    uint32 result;

    while ( wordCount != 0U )
    {
        count = FLASH_BLANKCHECK_WORDS;
        if ( count > wordCount )
        {
            count = wordCount;
        }
        FLASH_FBCCNT = 0U;
        FLASH_FSADDR = offset;
        FLASH_FEADDR = offset + ( uint32 )count * FLASH_WORD_SIZE - 1UL;
        result = Flash_Command( this , 0x71U , 7UL );
        if ( result != FLASH_RESULT_OK )
        {
            return result;
        }
        if ( ( FLASH_FBCSTAT & 1U ) != 0U )
        {
            this->errorOffset = FLASH_FPSADDR;
            return FLASH_RESULT_NOT_BLANK;
        }
        offset += ( uint32 )count * FLASH_WORD_SIZE;
        wordCount -= count;
    }
    return FLASH_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Flash_ReadData
-------------------------------------------------------------------------------------------------*/
static uint32 Flash_ReadData( Flash *this , uint32 offset , uint32 *data , uint16 wordCount )
{
    uint32 result = FLASH_RESULT_OK;
    uint32 value;
    uint16 i;
    uint8 notifications = FLASH_DFERRINT;
    uint8 status;

    FLASH_DFERRINT = 0U;
    __syncp( );
    status = FLASH_DFERSTR & 3U;
    if ( ( FLASH_DFOVFSTR & 1U ) != 0U )
    {
        status |= 0x80U;
    }
    if ( status != 0U )
    {
        this->lastEccStatus = status;
        this->errorOffset = FLASH_DFEADR;
        result = ( status & 2U ) != 0U ? FLASH_RESULT_ECC_UNCORRECTABLE
                 : ( status & 1U ) != 0U ? FLASH_RESULT_ECC_CORRECTED
                 : FLASH_RESULT_HARDWARE_ERROR;
    }
    else
    {
        for ( i = 0U ; i < wordCount ; i++ )
        {
            __syncp( );
            value = REG32( FLASH_DATA_BASE + offset );
            __syncp( );
            status = FLASH_DFERSTR & 3U;
            if ( status != 0U )
            {
                FLASH_DFERSTC = 1U;
                if ( ( status & 2U ) != 0U )
                {
                    this->lastEccStatus = status;
                    this->errorOffset = offset;
                    result = FLASH_RESULT_ECC_UNCORRECTABLE;
                    break;
                }
                if ( result == FLASH_RESULT_OK )
                {
                    this->lastEccStatus = status;
                    this->errorOffset = offset;
                    result = FLASH_RESULT_ECC_CORRECTED;
                }
            }
            data[ i ] = value;
            offset += FLASH_WORD_SIZE;
        }
    }
    FLASH_DFERSTC = 1U;
    FLASH_DFOVFSTC = 1U;
    __syncp( );
    FLASH_DFERRINT = notifications;
    __syncp( );
    if ( result != FLASH_RESULT_OK )
    {
        this->initialized = 0U;
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Constructor
-------------------------------------------------------------------------------------------------*/
void Flash_Constructor( Flash *this )
{
    this->initialized = 0U;
    this->lastStatus = 0UL;
    this->errorOffset = 0UL;
    this->cpuFrequencyMHz = 0U;
    this->lastAccessStatus = 0U;
    this->lastEccStatus = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Flash_Destructor
-------------------------------------------------------------------------------------------------*/
void Flash_Destructor( Flash *this )
{
    if ( MutexLock( &flashMutex ) != KERNEL_OK )
    {
        Kernel_Fail( );
        return;
    }
    this->initialized = 0U;
    if ( flashOwner == this )
    {
        ICU_Disable( FLASH_ERROR_IRQ );
        ICU_Disable( FLASH_READY_IRQ );
        ICU_ClrRF( FLASH_ERROR_IRQ );
        ICU_ClrRF( FLASH_READY_IRQ );
        if ( ( flashConfigured != 0U )
             && ( flashResetRequired == 0U ) )
        {
            FLASH_FAEINT = flashSavedFaeint;
        }
        flashConfigured = 0U;
        flashOwner = NULL;
    }
    Flash_Unlock( FLASH_RESULT_OK );
}

/*-------------------------------------------------------------------------------------------------
    Flash_Initialize
-------------------------------------------------------------------------------------------------*/
uint32 Flash_Initialize( Flash *this , uint16 cpuFrequencyMHz )
{
    uint32 result;
    uint16 frequency;

    if ( MutexLock( &flashMutex ) != KERNEL_OK )
    {
        return FLASH_RESULT_KERNEL_ERROR;
    }
    if ( ( flashOwner != NULL )
         && ( flashOwner != this ) )
    {
        return Flash_Unlock( FLASH_RESULT_BUSY );
    }
    if ( flashResetRequired != 0U )
    {
        return Flash_Unlock( FLASH_RESULT_RESET_REQUIRED );
    }
    flashOwner = this;
    this->initialized = 0U;
    this->errorOffset = 0UL;
    this->lastEccStatus = 0U;
    if ( ( cpuFrequencyMHz < 16U )
         || ( cpuFrequencyMHz > 120U )
         || ( ( FLASH_DFECCCTL & 3U ) != 0U )
         || ( ( FLASH_DFTSTCTL & 1U ) != 0U ) )
    {
        return Flash_Unlock( FLASH_RESULT_CONFIGURATION_ERROR );
    }
    if ( ( ICU_IsRegistered( FLASH_ERROR_IRQ ) != 0U )
         || ( ICU_IsRegistered( FLASH_READY_IRQ ) != 0U )
         || ( FLASH_FENTRYR != 0U )
         || ( ( FLASH_FSTATR & FLASH_READY ) == 0UL ) )
    {
        return Flash_Unlock( FLASH_RESULT_BUSY );
    }
    result = Flash_Status( this );
    if ( ( result != FLASH_RESULT_OK )
         || ( ( FLASH_FRTSTAT & 3U ) != 0U ) )
    {
        return Flash_Unlock( FLASH_RESULT_HARDWARE_ERROR );
    }
    if ( flashConfigured == 0U )
    {
        flashSavedFaeint = FLASH_FAEINT;
        flashConfigured = 1U;
    }
    ICU_Disable( FLASH_ERROR_IRQ );
    ICU_Disable( FLASH_READY_IRQ );
    ICU_ClrRF( FLASH_ERROR_IRQ );
    ICU_ClrRF( FLASH_READY_IRQ );
    FLASH_FAEINT = 0U;
    frequency = ( cpuFrequencyMHz + 3U ) / 4U;
    FLASH_FPCKAR = 0x1E00U | frequency;
    if ( ( FLASH_FPCKAR & 0x00FFU ) != frequency )
    {
        return Flash_Unlock( FLASH_RESULT_CONFIGURATION_ERROR );
    }
    this->cpuFrequencyMHz = cpuFrequencyMHz;
    this->initialized = 1U;
    return Flash_Unlock( FLASH_RESULT_OK );
}

/*-------------------------------------------------------------------------------------------------
    Flash_Read
-------------------------------------------------------------------------------------------------*/
uint32 Flash_Read( Flash *this , uint32 offset , uint32 *data , uint16 wordCount )
{
    uint32 result;
    uint32 checkOffset;
    uint16 i;

    result = Flash_Lock( this );
    if ( result != FLASH_RESULT_OK )
    {
        return result;
    }
    result = Flash_CheckRange( offset , wordCount );
    if ( ( result != FLASH_RESULT_OK )
         || ( wordCount == 0U ) )
    {
        return Flash_Unlock( result );
    }
    result = Flash_Enter( this );
    if ( result != FLASH_RESULT_OK )
    {
        return Flash_Unlock( result );
    }
    checkOffset = offset;
    for ( i = 0U ; i < wordCount ; i++ )
    {
        result = Flash_CheckBlank( this , checkOffset , 1U );
        if ( result == FLASH_RESULT_OK )
        {
            this->errorOffset = checkOffset;
            return Flash_Unlock( Flash_Finish( this , FLASH_RESULT_BLANK ) );
        }
        if ( result != FLASH_RESULT_NOT_BLANK )
        {
            return Flash_Unlock( Flash_Finish( this , result ) );
        }
        checkOffset += FLASH_WORD_SIZE;
    }
    result = Flash_Finish( this , FLASH_RESULT_OK );
    if ( result == FLASH_RESULT_OK )
    {
        result = Flash_ReadData( this , offset , data , wordCount );
    }
    return Flash_Unlock( result );
}

/*-------------------------------------------------------------------------------------------------
    Flash_Write
-------------------------------------------------------------------------------------------------*/
uint32 Flash_Write( Flash *this , uint32 offset , const uint32 *data , uint16 wordCount )
{
    uint32 result;
    uint16 i;
    uint32 value;

    result = Flash_Lock( this );
    if ( result != FLASH_RESULT_OK )
    {
        return result;
    }
    result = Flash_CheckRange( offset , wordCount );
    if ( ( result != FLASH_RESULT_OK )
         || ( wordCount == 0U ) )
    {
        return Flash_Unlock( result );
    }
    result = Flash_Enter( this );
    if ( result != FLASH_RESULT_OK )
    {
        return Flash_Unlock( result );
    }
    result = Flash_CheckBlank( this , offset , wordCount );
    if ( result == FLASH_RESULT_OK )
    {
        for ( i = 0U ; i < wordCount ; i++ )
        {
            this->errorOffset = offset;
            FLASH_FSADDR = offset;
            value = data[ i ];
            REG8( FLASH_FACI ) = 0xE8U;
            REG8( FLASH_FACI ) = 0x02U;
            REG16( FLASH_FACI ) = ( uint16 )value;
            REG16( FLASH_FACI ) = ( uint16 )( value >> 16U );
            REG8( FLASH_FACI ) = 0xD0U;
            __syncp( );
            result = Flash_WaitReady( this , 5UL );
            if ( result == FLASH_RESULT_OK )
            {
                result = Flash_Status( this );
            }
            if ( result != FLASH_RESULT_OK )
            {
                break;
            }
            offset += FLASH_WORD_SIZE;
        }
    }
    return Flash_Unlock( Flash_Finish( this , result ) );
}

/*-------------------------------------------------------------------------------------------------
    Flash_Erase
-------------------------------------------------------------------------------------------------*/
uint32 Flash_Erase( Flash *this , uint16 firstBlock , uint16 blockCount )
{
    uint32 result;
    uint16 i;

    result = Flash_Lock( this );
    if ( result != FLASH_RESULT_OK )
    {
        return result;
    }
    if ( ( firstBlock > FLASH_BLOCK_COUNT )
         || ( blockCount > FLASH_BLOCK_COUNT - firstBlock ) )
    {
        return Flash_Unlock( FLASH_RESULT_RANGE_ERROR );
    }
    if ( blockCount == 0U )
    {
        return Flash_Unlock( FLASH_RESULT_OK );
    }
    result = Flash_Enter( this );
    if ( result != FLASH_RESULT_OK )
    {
        return Flash_Unlock( result );
    }
    for ( i = 0U ; i < blockCount ; i++ )
    {
        this->errorOffset = ( uint32 )( firstBlock + i ) * FLASH_BLOCK_SIZE;
        FLASH_FSADDR = this->errorOffset;
        result = Flash_Command( this , 0x20U , 20UL );
        if ( result != FLASH_RESULT_OK )
        {
            break;
        }
    }
    return Flash_Unlock( Flash_Finish( this , result ) );
}
