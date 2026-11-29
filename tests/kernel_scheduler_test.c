#include <assert.h>
#include <stdint.h>

static uint32_t testPsw;
static uint32_t unlockedPsw;
static uint32_t timerCompare;
static uint32_t interruptClears;
#include "../src/MCAL/OSTM.h"
static OSTM_Result timerResult;
#include "../src/Kernel/Kernel.c"

void Kernel_ArchInitFrame(uint32_t *frame) { (void)frame; }
void Kernel_ArchStart(uint32_t *frame) { (void)frame; }
uint32_t Kernel_ArchLock(void) { return testPsw; }
void Kernel_ArchUnlock(uint32_t psw) { unlockedPsw = psw; }
OSTM_Result OSTM0_Start(uint32_t compare) { timerCompare = compare; return timerResult; }
void OSTM0_ClearInterrupt(void) { interruptClears++; }

static void TestThread(void) {}

int main(void)
{
    uint32_t frame;

    Kernel_Init();
    assert(Kernel_Create(TestThread, 1U) == KERNEL_OK);
    testPsw = 0x1234U;
    timerResult = OSTM_RESULT_TIMEOUT;
    assert(Kernel_Start() == KERNEL_TIMER_ERROR);
    assert(timerCompare == 59999UL);
    assert(unlockedPsw == testPsw);
    assert(running == 0U);
    testPsw = 0U;

    Kernel_Init();
    assert(Kernel_Create(TestThread, 1U) == KERNEL_OK);
    assert(Kernel_Create(TestThread, 1U) == KERNEL_OK);
    assert(Kernel_Create(TestThread, 0U) == KERNEL_OK);
    Kernel_SetupThread(threadCount, Kernel_Idle, IDLE_PRIORITY);

    currentThread = 0U;
    threads[2].state = THREAD_SLEEPING;
    threads[2].wakeTick = 3U;
    assert(Kernel_Tick(&frame) == threads[1].frame);
    assert(currentThread == 1U);
    assert(Kernel_Tick(&frame) == threads[0].frame);
    assert(currentThread == 0U);
    assert(Kernel_Tick(&frame) == threads[2].frame);
    assert(currentThread == 2U);

    threads[0].state = THREAD_FINISHED;
    threads[1].state = THREAD_FINISHED;
    threads[2].state = THREAD_SLEEPING;
    tickCount = 0xFFFFFFFEUL;
    threads[2].wakeTick = 1U;
    Kernel_Tick(&frame);
    assert(currentThread == threadCount);
    Kernel_Tick(&frame);
    assert(currentThread == threadCount);
    Kernel_Tick(&frame);
    assert(currentThread == 2U);
    assert(interruptClears == 6U);

    assert(Kernel_Sleep(0U) == KERNEL_INVALID);
    assert(Kernel_Sleep(0x80000000UL) == KERNEL_INVALID);
    running = 1U;
    testPsw = 0x20U;
    assert(Kernel_Sleep(1U) == KERNEL_INVALID);
    assert(threads[2].state == THREAD_READY);
    return 0;
}
