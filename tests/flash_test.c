#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "type.h"
#include "Flash.h"
#include "Kernel.h"
#include "Mutex.h"
#include "ICU.h"

static uint32 memory[ FLASH_SIZE_BYTES / FLASH_WORD_SIZE ];
static uint8 programmed[ FLASH_SIZE_BYTES / FLASH_WORD_SIZE ];
static uint8 eccErrors[ FLASH_SIZE_BYTES / FLASH_WORD_SIZE ];
static uint32 source[ FLASH_SIZE_BYTES / FLASH_WORD_SIZE ];
static uint32 destination[ FLASH_SIZE_BYTES / FLASH_WORD_SIZE ];
static uint32 fstatr;
static uint32 fsaddr;
static uint32 feaddr;
static uint32 fpsaddr;
static uint32 dfeadr;
static uint16 fentryr;
static uint16 fpckar;
static uint16 dfeccctl;
static uint16 dftstctl;
static uint8 fastat;
static uint8 faeint;
static uint8 frtstat;
static uint8 fbccnt;
static uint8 fbcstat;
static uint8 dferstr;
static uint8 dferstc;
static uint8 dfovfstr;
static uint8 dfovfstc;
static uint8 dferrint;
static uint32 faci;
static uintptr previousAddress;
static uint32 previousValue;
static uint8 previousWidth;
static uint8 phase;
static uint8 command;
static uint32 writeValue;
static uint8 busyReads;
static uint8 commandBusy;
static uint8 timeoutCommand;
static uint32 faultStatus;
static uint8 faultAccess;
static uint8 faultCommand;
static uint32 faultOffset;
static uint8 faultEnabled;
static uint8 activeFault;
static uint8 stopFailures;
static uint8 ignoreEntry;
static uint8 ignoreExit;
static uint8 ignoreClock;
static uint8 dataPending;
static uint32 pendingDataOffset;
static uint8 registered[ ICU_CHANNEL_MAX ];
static uint8 enabled[ ICU_CHANNEL_MAX ];
static uint8 pendingIrq[ ICU_CHANNEL_MAX ];
static uint8 locked;
static uint8 lockFailure;
static uint8 unlockFailure;
static uint8 running;
static uint8 freezeTicks;
static uint32 ticks;
static uint32 failCount;
static uint32 clockWrites;
static uint32 registerAccesses;
static uint32 dataReads;
static uint32 forcedStops;
static uint32 accessClears;
static uint32 commandCalls[ 256 ];
static uint32 blankOffsets[ 64 ];
static uint16 blankCounts[ 64 ];
static uint32 blankLogCount;
static uint32 lastIndex;
static uint16 lastCount;

/*-------------------------------------------------------------------------------------------------
    Complete
-------------------------------------------------------------------------------------------------*/
static void Complete( void )
{
    uint32 i;
    uint32 first = fsaddr / 4UL;

    commandBusy = 0U;
    fstatr = 0x8000UL;
    pendingIrq[ 111 ] = 1U;
    if ( command == 0xB3U )
    {
        fastat = 0U;
    }
    else if ( activeFault != 0U )
    {
        fstatr |= faultStatus;
        fastat = faultAccess | 0x10U;
        pendingIrq[ 110 ] = 1U;
    }
    else if ( command == 0x71U )
    {
        fbcstat = 0U;
        for ( i = first ; i <= feaddr / 4UL ; i++ )
        {
            if ( programmed[ i ] != 0U )
            {
                fbcstat = 1U;
                fpsaddr = i * 4UL;
                break;
            }
        }
    }
    else if ( command == 0xE8U )
    {
        assert( programmed[ first ] == 0U );
        memory[ first ] = writeValue;
        programmed[ first ] = 1U;
    }
    else
    {
        assert( command == 0x20U );
        for ( i = first ; i < first + 16UL ; i++ )
        {
            programmed[ i ] = 0U;
            memory[ i ] = 0xA5A5A5A5UL;
        }
    }
}

/*-------------------------------------------------------------------------------------------------
    Commit
-------------------------------------------------------------------------------------------------*/
static void Commit( void )
{
    assert( fsaddr < 65536UL && ( fsaddr % 4UL ) == 0UL );
    commandCalls[ command ]++;
    lastIndex = fsaddr;
    lastCount = 1U;
    if ( command == 0x71U )
    {
        assert( fbccnt == 0U );
        assert( feaddr < 65536UL && feaddr >= fsaddr );
        lastCount = ( uint16 )( ( feaddr - fsaddr + 1UL ) / 4UL );
        assert( lastCount != 0U && lastCount <= 512U );
        if ( blankLogCount < 64UL )
        {
            blankOffsets[ blankLogCount ] = fsaddr;
            blankCounts[ blankLogCount ] = lastCount;
        }
        blankLogCount++;
    }
    if ( command == 0x20U )
    {
        assert( ( fsaddr % 64UL ) == 0UL );
    }
    activeFault = ( uint8 )( ( faultEnabled != 0U )
                             && ( command == faultCommand )
                             && ( fsaddr == faultOffset ) );
    if ( activeFault != 0U )
    {
        faultEnabled = 0U;
    }
    commandBusy = 1U;
    busyReads = 2U;
    fstatr = 0UL;
}

/*-------------------------------------------------------------------------------------------------
    CommandWrite
-------------------------------------------------------------------------------------------------*/
static void CommandWrite( uint8 width , uint32 value )
{
    assert( fentryr == 0x80U && faeint == 0U );
    if ( ( width == 1U )
         && ( value == 0xB3UL )
         && ( phase == 0U ) )
    {
        assert( ( fastat & 0x88U ) == 0U );
        command = 0xB3U;
        forcedStops++;
        activeFault = 0U;
        commandBusy = 1U;
        busyReads = 2U;
        fstatr = 0UL;
        if ( stopFailures != 0U )
        {
            stopFailures--;
            busyReads = 0U;
        }
        return;
    }
    assert( commandBusy == 0U );
    if ( phase == 0U )
    {
        assert( width == 1U );
        assert( value == 0xE8UL || value == 0x20UL || value == 0x71UL );
        assert( fstatr == 0x8000UL && fastat == 0U );
        command = ( uint8 )value;
        phase = 1U;
    }
    else if ( ( command == 0xE8U ) && ( phase < 4U ) )
    {
        if ( phase == 1U )
        {
            assert( width == 1U && value == 2UL );
        }
        else
        {
            assert( width == 2U );
            if ( phase == 2U )
            {
                writeValue = value;
            }
            else
            {
                writeValue |= value << 16U;
            }
        }
        phase++;
    }
    else
    {
        assert( width == 1U && value == 0xD0UL );
        phase = 0U;
        Commit( );
    }
}

/*-------------------------------------------------------------------------------------------------
    Flush
-------------------------------------------------------------------------------------------------*/
static void Flush( void )
{
    uintptr address = previousAddress;

    previousAddress = 0U;
    if ( address == 0xFFA20000UL )
    {
        CommandWrite( previousWidth , faci );
    }
    else if ( ( address == 0xFFA10084UL ) && ( fentryr != previousValue ) )
    {
        assert( ( fentryr & 0xFF00U ) == 0xAA00U && ( fstatr & 0x8000UL ) != 0UL );
        assert( ( fentryr & 0xFFU ) == 0U || ( fentryr & 0xFFU ) == 0x80U );
        fentryr = ( ( ( fentryr & 0xFFU ) == 0x80U ) && ( ignoreEntry != 0U ) )
                  || ( ( ( fentryr & 0xFFU ) == 0U ) && ( ignoreExit != 0U ) )
                  ? ( uint16 )previousValue : fentryr & 0xFFU;
    }
    else if ( ( address == 0xFFA100E4UL ) && ( fpckar != previousValue ) )
    {
        assert( ( fpckar & 0xFF00U ) == 0x1E00U && fentryr == 0U );
        clockWrites++;
        fpckar = ignoreClock != 0U ? ( uint16 )previousValue : fpckar & 0xFFU;
    }
    else if ( ( address == 0xFFA10010UL ) && ( fastat != previousValue ) )
    {
        assert( fastat == 0U && ( previousValue & 0x88UL ) != 0UL );
        fastat = ( uint8 )( previousValue & 0x11UL );
        accessClears++;
    }
    if ( dferstc != 0U )
    {
        dferstr = 0U;
        dferstc = 0U;
    }
    if ( dfovfstc != 0U )
    {
        dfovfstr = 0U;
        dfovfstc = 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    Register
-------------------------------------------------------------------------------------------------*/
static volatile uint8 *Register( uintptr address , uint8 width )
{
    volatile uint8 *reg = NULL;

    Flush( );
    assert( locked != 0U && dataPending == 0U );
    registerAccesses++;
    if ( address == 0xFFA10080UL )
    {
        if ( ( commandBusy != 0U )
             && ( busyReads != 0U )
             && ( ( activeFault == 0U ) || ( timeoutCommand == 0U ) ) )
        {
            busyReads--;
            if ( busyReads == 0U )
            {
                Complete( );
            }
        }
    }
#define MAP( location , object , size ) \
    case location: assert( width == size ); reg = ( volatile uint8 * )&object; break
    switch ( address )
    {
        MAP( 0xFFA10010UL , fastat , 1U );
        MAP( 0xFFA10014UL , faeint , 1U );
        MAP( 0xFFA10030UL , fsaddr , 4U );
        MAP( 0xFFA10034UL , feaddr , 4U );
        MAP( 0xFFA10080UL , fstatr , 4U );
        MAP( 0xFFA10084UL , fentryr , 2U );
        MAP( 0xFFA10098UL , frtstat , 1U );
        MAP( 0xFFA100D0UL , fbccnt , 1U );
        MAP( 0xFFA100D4UL , fbcstat , 1U );
        MAP( 0xFFA100D8UL , fpsaddr , 4U );
        MAP( 0xFFA100E4UL , fpckar , 2U );
        MAP( 0xFFC62A00UL , dfeccctl , 2U );
        MAP( 0xFFC62A04UL , dferstr , 1U );
        MAP( 0xFFC62A08UL , dferstc , 1U );
        MAP( 0xFFC62A0CUL , dfovfstr , 1U );
        MAP( 0xFFC62A10UL , dfovfstc , 1U );
        MAP( 0xFFC62A14UL , dferrint , 1U );
        MAP( 0xFFC62A18UL , dfeadr , 4U );
        MAP( 0xFFC62A1CUL , dftstctl , 2U );
        case 0xFFA20000UL:
            assert( width == 1U || width == 2U );
            faci = 0UL;
            reg = ( volatile uint8 * )&faci;
            break;
        default:
            assert( address >= 0xFF200000UL && address <= 0xFF20FFFCUL && width == 4U );
            assert( fentryr == 0U && dferrint == 0U );
            pendingDataOffset = ( uint32 )( address - 0xFF200000UL );
            assert( programmed[ pendingDataOffset / 4UL ] != 0U );
            dataPending = 1U;
            dataReads++;
            reg = ( volatile uint8 * )&memory[ pendingDataOffset / 4UL ];
            break;
    }
#undef MAP
    previousAddress = address;
    previousWidth = width;
    previousValue = width == 1U ? *reg
                    : width == 2U ? *( volatile uint16 * )reg : *( volatile uint32 * )reg;
    return reg;
}

#undef REG8
#undef REG16
#undef REG32
#define REG8( address ) ( *Register( address , 1U ) )
#define REG16( address ) ( *( volatile uint16 * )Register( address , 2U ) )
#define REG32( address ) ( *( volatile uint32 * )Register( address , 4U ) )
#include "../src/MCAL/Flash/Flash.c"

/*-------------------------------------------------------------------------------------------------
    __syncp
-------------------------------------------------------------------------------------------------*/
void __syncp( void )
{
    Flush( );
    if ( dataPending != 0U )
    {
        if ( dferstr == 0U )
        {
            dferstr = eccErrors[ pendingDataOffset / 4UL ];
            dfeadr = pendingDataOffset;
        }
        dataPending = 0U;
    }
}

/*-------------------------------------------------------------------------------------------------
    MutexLock
-------------------------------------------------------------------------------------------------*/
uint32 MutexLock( Mutex *mutex )
{
    assert( mutex == &flashMutex );
    if ( ( lockFailure != 0U ) || ( locked != 0U ) )
    {
        return KERNEL_INVALID;
    }
    locked = 1U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    MutexUnlock
-------------------------------------------------------------------------------------------------*/
uint32 MutexUnlock( Mutex *mutex )
{
    Flush( );
    assert( mutex == &flashMutex && locked != 0U );
    if ( unlockFailure != 0U )
    {
        return KERNEL_INVALID;
    }
    locked = 0U;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Fail
-------------------------------------------------------------------------------------------------*/
void Kernel_Fail( void )
{
    failCount++;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_GetTicks
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_GetTicks( void )
{
    Flush( );
    if ( ( running != 0U ) && ( freezeTicks == 0U ) )
    {
        ticks++;
    }
    return ticks;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_IsRunning
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_IsRunning( void )
{
    return running;
}

/*-------------------------------------------------------------------------------------------------
    ICU_IsRegistered
-------------------------------------------------------------------------------------------------*/
uint8 ICU_IsRegistered( uint16 channel )
{
    assert( channel == 110U || channel == 111U );
    return registered[ channel ];
}

/*-------------------------------------------------------------------------------------------------
    ICU_Disable
-------------------------------------------------------------------------------------------------*/
uint32 ICU_Disable( uint16 channel )
{
    assert( channel == 110U || channel == 111U );
    enabled[ channel ] = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    ICU_ClrRF
-------------------------------------------------------------------------------------------------*/
uint32 ICU_ClrRF( uint16 channel )
{
    Flush( );
    assert( channel == 110U || channel == 111U );
    pendingIrq[ channel ] = 0U;
    return ICU_RESULT_OK;
}

/*-------------------------------------------------------------------------------------------------
    Reset
-------------------------------------------------------------------------------------------------*/
static void Reset( void )
{
    assert( previousAddress == 0U && dataPending == 0U );
    memset( programmed , 0 , sizeof( programmed ) );
    memset( eccErrors , 0 , sizeof( eccErrors ) );
    memset( memory , 0xA5 , sizeof( memory ) );
    memset( source , 0 , sizeof( source ) );
    memset( destination , 0x5A , sizeof( destination ) );
    memset( commandCalls , 0 , sizeof( commandCalls ) );
    memset( registered , 0 , sizeof( registered ) );
    memset( enabled , 1 , sizeof( enabled ) );
    memset( pendingIrq , 0 , sizeof( pendingIrq ) );
    fstatr = 0x8000UL;
    fsaddr = 0UL;
    feaddr = 0UL;
    fentryr = 0U;
    fpckar = 30U;
    dfeccctl = 0U;
    dftstctl = 0U;
    fastat = 0U;
    faeint = 0x99U;
    frtstat = 0U;
    fbccnt = 0U;
    fbcstat = 0U;
    dferstr = 0U;
    dferstc = 0U;
    dfovfstr = 0U;
    dfovfstc = 0U;
    dferrint = 3U;
    phase = 0U;
    commandBusy = 0U;
    timeoutCommand = 0U;
    faultEnabled = 0U;
    activeFault = 0U;
    faultAccess = 0U;
    stopFailures = 0U;
    ignoreEntry = 0U;
    ignoreExit = 0U;
    ignoreClock = 0U;
    locked = 0U;
    lockFailure = 0U;
    unlockFailure = 0U;
    running = 1U;
    freezeTicks = 0U;
    ticks = 0UL;
    failCount = 0UL;
    clockWrites = 0UL;
    registerAccesses = 0UL;
    dataReads = 0UL;
    forcedStops = 0UL;
    accessClears = 0UL;
    blankLogCount = 0UL;
    flashOwner = NULL;
    flashConfigured = 0U;
    flashResetRequired = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Ready
-------------------------------------------------------------------------------------------------*/
static void Ready( Flash *device )
{
    Flash_Constructor( device );
    assert( Flash_Initialize( device , 120U ) == FLASH_RESULT_OK );
    assert( device->initialized != 0U );
    assert( fentryr == 0U && fpckar == 30U && faeint == 0U );
    assert( locked == 0U );
}

/*-------------------------------------------------------------------------------------------------
    Fault
-------------------------------------------------------------------------------------------------*/
static void Fault( uint8 opcode , uint32 status , uint32 offset )
{
    faultEnabled = 1U;
    faultCommand = opcode;
    faultStatus = status;
    faultOffset = offset;
}

/*-------------------------------------------------------------------------------------------------
    TestLifecycle
-------------------------------------------------------------------------------------------------*/
static void TestLifecycle( void )
{
    Flash device;
    Flash other;

    Reset( );
    memset( &device , 0xFF , sizeof( device ) );
    Flash_Constructor( &device );
    Flash_Constructor( &other );
    assert( device.initialized == 0U );
    assert( registerAccesses == 0UL );
    assert( Flash_Read( &device , 0UL , destination , 1U ) == FLASH_RESULT_NOT_INITIALIZED );
    assert( Flash_Write( &device , 0UL , source , 1U ) == FLASH_RESULT_NOT_INITIALIZED );
    assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_NOT_INITIALIZED );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    assert( fpckar == 30U && clockWrites == 1UL );
    assert( enabled[ 110 ] == 0U && enabled[ 111 ] == 0U );
    assert( enabled[ 109 ] != 0U && enabled[ 112 ] != 0U );
    assert( Flash_Initialize( &other , 80U ) == FLASH_RESULT_BUSY );
    Flash_Destructor( &other );
    assert( flashOwner == &device && device.initialized != 0U );
    assert( clockWrites == 1UL && fpckar == 30U );
    assert( Flash_Initialize( &device , 80U ) == FLASH_RESULT_OK );
    assert( fpckar == 20U );
    Flash_Destructor( &device );
    assert( flashOwner == NULL && device.initialized == 0U && faeint == 0x99U );
    assert( Flash_Initialize( &other , 120U ) == FLASH_RESULT_OK );
    Flash_Destructor( &other );
    assert( failCount == 0UL && locked == 0U );
}

/*-------------------------------------------------------------------------------------------------
    TestReadWriteErase
-------------------------------------------------------------------------------------------------*/
static void TestReadWriteErase( void )
{
    Flash device;
    uint32 reads;

    Reset( );
    Ready( &device );
    source[ 0 ] = 0x12345678UL;
    source[ 1 ] = 0xFFFFFFFFUL;
    source[ 2 ] = 0UL;
    assert( Flash_Write( &device , 60UL , source , 3U ) == FLASH_RESULT_OK );
    assert( lastIndex == 68UL && commandCalls[ 0xE8 ] == 3UL );
    assert( programmed[ 14 ] == 0U && programmed[ 18 ] == 0U );
    assert( Flash_Read( &device , 60UL , destination , 3U ) == FLASH_RESULT_OK );
    assert( memcmp( destination , source , 3U * sizeof( uint32 ) ) == 0 );
    assert( dataReads == 3UL && dferrint == 3U && fentryr == 0U );
    reads = dataReads;
    assert( Flash_Erase( &device , 1U , 1U ) == FLASH_RESULT_OK );
    assert( lastIndex == 64UL && lastCount == 1U );
    assert( programmed[ 15 ] != 0U && programmed[ 16 ] == 0U );
    destination[ 0 ] = 0xCAFEBABEUL;
    assert( Flash_Read( &device , 60UL , destination , 2U ) == FLASH_RESULT_BLANK );
    assert( device.errorOffset == 64UL && destination[ 0 ] == 0xCAFEBABEUL );
    assert( dataReads == reads );
    assert( device.initialized != 0U );
    assert( Flash_Write( &device , 64UL , source , 1U ) == FLASH_RESULT_OK );
    assert( Flash_Read( &device , 64UL , destination , 1U ) == FLASH_RESULT_OK );
    assert( destination[ 0 ] == source[ 0 ] );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestBlankChecks
-------------------------------------------------------------------------------------------------*/
static void TestBlankChecks( void )
{
    Flash device;
    uint32 writes;

    Reset( );
    Ready( &device );
    assert( Flash_Write( &device , 4092UL , source , 3U ) == FLASH_RESULT_OK );
    assert( blankLogCount == 1UL );
    assert( blankOffsets[ 0 ] == 4092UL && blankCounts[ 0 ] == 3U );
    writes = commandCalls[ 0xE8 ];
    assert( Flash_Write( &device , 4088UL , source , 5U ) == FLASH_RESULT_NOT_BLANK );
    assert( device.errorOffset == 4092UL && programmed[ 1022 ] == 0U );
    assert( commandCalls[ 0xE8 ] == writes );
    assert( device.initialized != 0U );
    assert( Flash_Erase( &device , 0U , 1024U ) == FLASH_RESULT_OK );
    assert( Flash_Write( &device , 8192UL , source , 1U ) == FLASH_RESULT_OK );
    writes = commandCalls[ 0xE8 ];
    assert( Flash_Write( &device , 0UL , source , 3072U ) == FLASH_RESULT_NOT_BLANK );
    assert( device.errorOffset == 8192UL && programmed[ 0 ] == 0U );
    assert( commandCalls[ 0xE8 ] == writes );
    assert( Flash_Erase( &device , 0U , 1024U ) == FLASH_RESULT_OK );
    blankLogCount = 0UL;
    assert( Flash_Write( &device , 0UL , source , 16384U ) == FLASH_RESULT_OK );
    assert( blankLogCount == 32UL );
    assert( blankOffsets[ 31 ] == 63488UL && blankCounts[ 31 ] == 512U );
    assert( programmed[ 0 ] != 0U && programmed[ 16383 ] != 0U );
    assert( Flash_Read( &device , 65532UL , destination , 1U ) == FLASH_RESULT_OK );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestRanges
-------------------------------------------------------------------------------------------------*/
static void TestRanges( void )
{
    Flash device;
    uint32 calls;

    Reset( );
    Ready( &device );
    calls = registerAccesses;
    assert( Flash_Write( &device , 2UL , source , 1U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Read( &device , 0xFFFFFFFCUL , destination , 2U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Write( &device , 65532UL , source , 2U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Read( &device , 65536UL , destination , 1U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Write( &device , 0UL , source , 65535U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Erase( &device , 1023U , 2U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Erase( &device , 65535U , 1U ) == FLASH_RESULT_RANGE_ERROR );
    assert( Flash_Read( &device , 65536UL , NULL , 0U ) == FLASH_RESULT_OK );
    assert( Flash_Write( &device , 65536UL , NULL , 0U ) == FLASH_RESULT_OK );
    assert( Flash_Erase( &device , 1024U , 0U ) == FLASH_RESULT_OK );
    assert( registerAccesses == calls );
    assert( Flash_Write( &device , 65532UL , source , 1U ) == FLASH_RESULT_OK );
    assert( Flash_Erase( &device , 1023U , 1U ) == FLASH_RESULT_OK );
    assert( programmed[ 16383 ] == 0U );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestErrors
-------------------------------------------------------------------------------------------------*/
static void TestErrors( void )
{
    static const uint32 statuses[] =
    {
        0x1000UL , 0x2000UL , 0x4000UL , 0x0008UL , 0x0004UL
    };
    static const uint32 results[] =
    {
        FLASH_RESULT_WRITE_ERROR , FLASH_RESULT_ERASE_ERROR ,
        FLASH_RESULT_HARDWARE_ERROR , FLASH_RESULT_HARDWARE_ERROR , FLASH_RESULT_HARDWARE_ERROR
    };
    Flash device;
    Flash other;
    uint32 i;
    uint32 calls;

    Reset( );
    Flash_Constructor( &device );
    Flash_Constructor( &other );
    assert( Flash_Initialize( &device , 0U ) == FLASH_RESULT_CONFIGURATION_ERROR );
    assert( clockWrites == 0UL && device.initialized == 0U );
    assert( Flash_Initialize( &other , 120U ) == FLASH_RESULT_BUSY );
    Flash_Destructor( &device );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    for ( i = 0UL ; i < sizeof( statuses ) / sizeof( statuses[ 0 ] ) ; i++ )
    {
        Fault( 0xE8U , statuses[ i ] , 0UL );
        faultAccess = 0x88U;
        assert( Flash_Write( &device , 0UL , source , 1U ) == results[ i ] );
        assert( device.lastStatus == ( 0x8000UL | statuses[ i ] ) );
        assert( device.lastAccessStatus == 0x98U );
        assert( device.initialized == 0U && commandBusy == 0U && locked == 0U );
        assert( fentryr == 0U && fastat == 0U );
        calls = registerAccesses;
        assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_NOT_INITIALIZED );
        assert( registerAccesses == calls );
        assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    }
    assert( forcedStops == 5UL && accessClears == 5UL );
    Fault( 0x71U , 0x4000UL , 0UL );
    calls = commandCalls[ 0xE8 ];
    assert( Flash_Write( &device , 0UL , source , 1U ) == FLASH_RESULT_HARDWARE_ERROR );
    assert( commandCalls[ 0xE8 ] == calls );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    Fault( 0x20U , 0x2000UL , 0UL );
    assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_ERASE_ERROR );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestECC
-------------------------------------------------------------------------------------------------*/
static void TestECC( void )
{
    Flash device;
    uint32 reads;

    Reset( );
    Ready( &device );
    source[ 0 ] = 0x11223344UL;
    source[ 1 ] = 0x55667788UL;
    source[ 2 ] = 0x99AABBCCUL;
    assert( Flash_Write( &device , 64UL , source , 3U ) == FLASH_RESULT_OK );
    eccErrors[ 17 ] = 1U;
    assert( Flash_Read( &device , 64UL , destination , 3U ) == FLASH_RESULT_ECC_CORRECTED );
    assert( memcmp( source , destination , 3U * sizeof( uint32 ) ) == 0 );
    assert( device.errorOffset == 68UL && device.initialized == 0U );
    assert( dferrint == 3U && dferstr == 0U && device.lastEccStatus == 1U );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    memset( destination , 0x5A , sizeof( destination ) );
    eccErrors[ 16 ] = 1U;
    eccErrors[ 17 ] = 2U;
    assert( Flash_Read( &device , 64UL , destination , 3U ) == FLASH_RESULT_ECC_UNCORRECTABLE );
    assert( destination[ 0 ] == source[ 0 ] && destination[ 1 ] == 0x5A5A5A5AUL );
    assert( device.errorOffset == 68UL && device.lastEccStatus == 2U );
    assert( dferrint == 3U && dferstr == 0U && device.initialized == 0U );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    reads = dataReads;
    dferstr = 2U;
    dfeadr = 128UL;
    assert( Flash_Read( &device , 64UL , destination , 1U ) == FLASH_RESULT_ECC_UNCORRECTABLE );
    assert( device.errorOffset == 128UL && dferrint == 3U && dferstr == 0U );
    assert( dataReads == reads );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    dferstr = 1U;
    dfeadr = 132UL;
    destination[ 0 ] = 0xDEADBEEFUL;
    assert( Flash_Read( &device , 64UL , destination , 1U ) == FLASH_RESULT_ECC_CORRECTED );
    assert( device.errorOffset == 132UL && device.lastEccStatus == 1U );
    assert( destination[ 0 ] == 0xDEADBEEFUL && dataReads == reads );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
    dfovfstr = 1U;
    assert( Flash_Read( &device , 64UL , destination , 1U ) == FLASH_RESULT_HARDWARE_ERROR );
    assert( device.lastEccStatus == 0x80U && dfovfstr == 0U );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestMutexFailures
-------------------------------------------------------------------------------------------------*/
static void TestMutexFailures( void )
{
    Flash device;
    uint32 calls;

    Reset( );
    Ready( &device );
    lockFailure = 1U;
    calls = registerAccesses;
    assert( Flash_Write( &device , 0UL , source , 1U ) == FLASH_RESULT_KERNEL_ERROR );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_KERNEL_ERROR );
    Flash_Destructor( &device );
    assert( failCount == 1UL && flashOwner == &device && device.initialized != 0U );
    assert( registerAccesses == calls );
    lockFailure = 0U;
    unlockFailure = 1U;
    assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_KERNEL_ERROR );
    assert( failCount == 2UL );
    unlockFailure = 0U;
    assert( MutexUnlock( &flashMutex ) == KERNEL_OK );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestConfiguration
-------------------------------------------------------------------------------------------------*/
static void TestConfiguration( void )
{
    Flash device;
    uint32 calls;

    Reset( );
    Flash_Constructor( &device );
    dfeccctl = 1U;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_CONFIGURATION_ERROR );
    assert( dfeccctl == 1U && clockWrites == 0UL );
    dfeccctl = 0U;
    dftstctl = 1U;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_CONFIGURATION_ERROR );
    dftstctl = 0U;
    registered[ 110 ] = 1U;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_BUSY );
    registered[ 110 ] = 0U;
    registered[ 111 ] = 1U;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_BUSY );
    assert( enabled[ 111 ] != 0U && clockWrites == 0UL );
    registered[ 111 ] = 0U;
    fentryr = 1U;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_BUSY );
    assert( fentryr == 1U && clockWrites == 0UL );
    fentryr = 0U;
    frtstat = 2U;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_HARDWARE_ERROR );
    frtstat = 0U;
    assert( Flash_Initialize( &device , 121U ) == FLASH_RESULT_CONFIGURATION_ERROR );
    ignoreClock = 1U;
    assert( Flash_Initialize( &device , 80U ) == FLASH_RESULT_CONFIGURATION_ERROR );
    ignoreClock = 0U;
    assert( Flash_Initialize( &device , 81U ) == FLASH_RESULT_OK );
    assert( fpckar == 21U );
    assert( Flash_Initialize( &device , 16U ) == FLASH_RESULT_OK && fpckar == 4U );
    ignoreEntry = 1U;
    calls = commandCalls[ 0x20 ];
    assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_TIMEOUT );
    assert( commandCalls[ 0x20 ] == calls && fentryr == 0U );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    TestTimeouts
-------------------------------------------------------------------------------------------------*/
static void TestTimeouts( void )
{
    Flash device;
    uint32 i;
    uint32 accesses;

    for ( i = 0UL ; i < 3UL ; i++ )
    {
        Reset( );
        Ready( &device );
        running = i == 1UL ? 0U : 1U;
        freezeTicks = i == 2UL ? 1U : 0U;
        ticks = 0xFFFFFFFEUL;
        Fault( 0x20U , 0UL , 0UL );
        timeoutCommand = 1U;
        assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_TIMEOUT );
        assert( forcedStops == 1UL && fentryr == 0U && device.initialized == 0U );
        assert( pendingIrq[ 110 ] == 0U && pendingIrq[ 111 ] == 0U );
        assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_OK );
        Flash_Destructor( &device );
    }
    Reset( );
    Ready( &device );
    Fault( 0xE8U , 0UL , 4UL );
    timeoutCommand = 1U;
    stopFailures = 1U;
    assert( Flash_Write( &device , 0UL , source , 2U ) == FLASH_RESULT_TIMEOUT );
    assert( forcedStops == 2UL && programmed[ 0 ] != 0U && programmed[ 1 ] == 0U );
    assert( fentryr == 0U && device.errorOffset == 4UL );
    Flash_Destructor( &device );
    Reset( );
    Ready( &device );
    Fault( 0x71U , 0UL , 0UL );
    timeoutCommand = 1U;
    stopFailures = 2U;
    assert( Flash_Write( &device , 0UL , source , 1U ) == FLASH_RESULT_RESET_REQUIRED );
    assert( flashResetRequired != 0U && forcedStops == 2UL );
    accesses = registerAccesses;
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_RESET_REQUIRED );
    assert( registerAccesses == accesses );
    Flash_Destructor( &device );
    Flash_Constructor( &device );
    assert( Flash_Initialize( &device , 120U ) == FLASH_RESULT_RESET_REQUIRED );
    Flash_Destructor( &device );
    Reset( );
    Ready( &device );
    ignoreExit = 1U;
    assert( Flash_Erase( &device , 0U , 1U ) == FLASH_RESULT_RESET_REQUIRED );
    assert( fentryr == 0x80U && device.initialized == 0U );
    Flash_Destructor( &device );
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    TestLifecycle( );
    TestReadWriteErase( );
    TestBlankChecks( );
    TestRanges( );
    TestErrors( );
    TestECC( );
    TestMutexFailures( );
    TestConfiguration( );
    TestTimeouts( );
    puts( "flash_test passed" );
    return 0;
}
