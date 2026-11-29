#include <assert.h>
#include "type.h"

static uint32 testPsw;
static uint32 unlockedPsw;
static uint32 timerCompare;
static uint32 interruptClears;
#include "../src/MCAL/OSTM.h"
static OSTM_Result timerResult;
#include "../src/Kernel/Kernel.c"

void Kernel_ArchInitFrame( uint32 * frame ) { ( void )frame; }
void Kernel_ArchStart( uint32 * frame ) { ( void )frame; }
uint32 Kernel_ArchLock( void ) { return testPsw; }
void Kernel_ArchUnlock( uint32 psw ) { unlockedPsw = psw; }
OSTM_Result OSTM0_Start( uint32 compare ) { timerCompare = compare; return timerResult; }
void OSTM0_ClearInterrupt( void ) { interruptClears ++; }

static void TestThread( void ) {}

int main( void )
{
    uint32 frame;

    Kernel_Init( );
    assert( Kernel_Create( TestThread, 2U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    testPsw = 0x1234U;
    timerResult = OSTM_RESULT_TIMEOUT;
    assert( KernelStart( ) == KERNEL_TIMER_ERROR );
    assert( timerCompare == 59999UL );
    assert( unlockedPsw == testPsw );
    assert( running == 0U );
    assert( currentThread == NULL );
    assert( threadQueue.head == &thread0 && threadQueue.tail == &thread1 );
    assert( thread0.next == &thread1 && thread1.next == &thread0 );
    testPsw = 0U;
    assert( Kernel_Create( TestThread, 2U ) == KERNEL_OK );
    assert( thread1.next == &thread2 && thread2.next == &thread0 );
    timerResult = OSTM_RESULT_OK;
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( currentThread == &thread1 && running == 1U );

    Kernel_Init( );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 0U ) == KERNEL_OK );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( currentThread == &thread2 );

    currentThread = &thread0;
    threadQueue.head = &thread1;
    threadQueue.tail = &thread0;
    thread2.state = THREAD_SLEEPING;
    thread2.wakeTick = 3U;
    assert( KernelTick( & frame ) == thread1.frame );
    assert( currentThread == &thread1 );
    assert( KernelTick( & frame ) == thread0.frame );
    assert( currentThread == &thread0 );
    assert( KernelTick( & frame ) == thread2.frame );
    assert( currentThread == &thread2 );

    thread0.state = THREAD_FINISHED;
    thread1.state = THREAD_FINISHED;
    thread2.state = THREAD_SLEEPING;
    tickCount = 0xFFFFFFFEUL;
    thread2.wakeTick = 1U;
    KernelTick( & frame );
    assert( currentThread == &idleThread );
    KernelTick( & frame );
    assert( currentThread == &idleThread );
    KernelTick( & frame );
    assert( currentThread == &thread2 );
    assert( interruptClears == 6U );

    assert( KernelSleep( 0U ) == KERNEL_INVALID );
    assert( KernelSleep( 0x80000000UL ) == KERNEL_INVALID );
    running = 1U;
    testPsw = 0x20U;
    assert( KernelSleep( 1U ) == KERNEL_INVALID );
    assert( thread2.state == THREAD_READY );

    testPsw = 0U;
    Kernel_Init( );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_OK );
    assert( Kernel_Create( TestThread, 1U ) == KERNEL_FULL );
    assert( threadCount == KERNEL_MAX_THREADS );
    assert( KernelStart( ) == KERNEL_INVALID );
    assert( currentThread == &thread0 );
    KernelTick( &frame );
    assert( currentThread == &thread1 );
    KernelTick( &frame );
    assert( currentThread == &thread2 );
    KernelTick( &frame );
    assert( currentThread == &thread3 );
    KernelTick( &frame );
    assert( currentThread == &thread0 );
    return 0;
}
