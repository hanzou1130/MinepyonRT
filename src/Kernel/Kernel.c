/*-------------------------------------------------------------------------------------------------
    LAYER   :   KERNEL
    FILE    :   Kernel.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "Kernel.h"
#include "OSTM.h"
#include <stddef.h>

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define STACK_WORDS 512U
#define FRAME_WORDS 36U
#define IDLE_PRIORITY 255U
#define MAX_SLEEP_TICKS 0x7FFFFFFFUL

#define TIMER_COMPARE 59999UL

/*-------------------------------------------------------------------------------------------------
    ThreadState
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    THREAD_READY,
    THREAD_SLEEPING,
    THREAD_FINISHED
} ThreadState;

typedef struct
{
    uint32_t *frame;
    uint32_t wakeTick;
    uint8_t priority;
    volatile ThreadState state;
} ThreadControl;

/*-------------------------------------------------------------------------------------------------
    Object
-------------------------------------------------------------------------------------------------*/
static ThreadControl threads[KERNEL_MAX_THREADS + 1U];
static uint64_t stacks[KERNEL_MAX_THREADS + 1U][STACK_WORDS / 2U];
static uint8_t threadCount;
static volatile uint8_t currentThread;
static volatile uint8_t running;
static uint32_t tickCount;

/*-------------------------------------------------------------------------------------------------
    extern
-------------------------------------------------------------------------------------------------*/
extern void     Kernel_ArchInitFrame( uint32_t *frame );
extern void     Kernel_ArchStart    ( uint32_t *frame );
extern uint32_t Kernel_ArchLock     ( void );
extern void     Kernel_ArchUnlock   ( uint32_t psw );

/*-------------------------------------------------------------------------------------------------
    Kernel_ThreadEntry
-------------------------------------------------------------------------------------------------*/
static void Kernel_ThreadEntry( Kernel_Thread entry )
{
    uint32_t psw;

    entry();
    psw = Kernel_ArchLock();
    threads[currentThread].state = THREAD_FINISHED;
    Kernel_ArchUnlock(psw);
    for (;;)
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Idle
-------------------------------------------------------------------------------------------------*/
static void Kernel_Idle(void)
{
    for (;;)
    {
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_SetupThread
-------------------------------------------------------------------------------------------------*/
static void Kernel_SetupThread(uint8_t index, Kernel_Thread entry, uint8_t priority)
{
    uint32_t *frame;
    uint32_t i;

    frame = (uint32_t *)((uintptr_t)&stacks[index][STACK_WORDS / 2U] &
                         ~(uintptr_t)7U) - FRAME_WORDS;
    for (i = 0U; i < FRAME_WORDS; i++)
    {
        frame[i] = 0U;
    }
    frame[4] = (uint32_t)(uintptr_t)entry;
    frame[30] = (uint32_t)(uintptr_t)Kernel_ThreadEntry;
    Kernel_ArchInitFrame(frame);
    threads[index].frame = frame;
    threads[index].priority = priority;
    threads[index].state = THREAD_READY;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Init
-------------------------------------------------------------------------------------------------*/
void Kernel_Init(void)
{
    threadCount = 0U;
    currentThread = 0U;
    tickCount = 0U;
    running = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Create
-------------------------------------------------------------------------------------------------*/
Kernel_Result Kernel_Create(Kernel_Thread entry, uint8_t priority)
{
    if ((entry == NULL) || (priority == IDLE_PRIORITY) || (running != 0U))
    {
        return KERNEL_INVALID;
    }
    if (threadCount >= KERNEL_MAX_THREADS)
    {
        return KERNEL_FULL;
    }
    Kernel_SetupThread(threadCount, entry, priority);
    threadCount++;
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    KernelDispatcher
-------------------------------------------------------------------------------------------------*/
static uint8_t KernelDispatcher(void)
{
    uint8_t best = threadCount;
    uint8_t offset;
    uint8_t index = currentThread;

    for (offset = 0U; offset <= threadCount; offset++)
    {
        index++;
        if (index > threadCount)
        {
            index = 0U;
        }
        if ((threads[index].state == THREAD_READY) &&
            (threads[index].priority < threads[best].priority))
        {
            best = index;
        }
    }
    return best;
}

/*-------------------------------------------------------------------------------------------------
    KernelStart
-------------------------------------------------------------------------------------------------*/
Kernel_Result KernelStart(void)
{
    uint32_t psw;

    if ((threadCount == 0U) || (running != 0U))
    {
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock();
    Kernel_SetupThread(threadCount, Kernel_Idle, IDLE_PRIORITY);
    currentThread = threadCount;
    currentThread = KernelDispatcher();
    if (OSTM0_Start(TIMER_COMPARE) != OSTM_RESULT_OK)
    {
        Kernel_ArchUnlock(psw);
        return KERNEL_TIMER_ERROR;
    }
    running = 1U;
    Kernel_ArchStart(threads[currentThread].frame);
    return KERNEL_INVALID;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_Sleep
-------------------------------------------------------------------------------------------------*/
Kernel_Result Kernel_Sleep(uint32_t ticks)
{
    uint32_t psw;
    uint8_t thread;

    if ((ticks == 0U) || (ticks > MAX_SLEEP_TICKS) || (running == 0U))
    {
        return KERNEL_INVALID;
    }
    psw = Kernel_ArchLock();
    if ((psw & 0x20U) != 0U)
    {
        Kernel_ArchUnlock(psw);
        return KERNEL_INVALID;
    }
    thread = currentThread;
    threads[thread].wakeTick = tickCount + ticks;
    threads[thread].state = THREAD_SLEEPING;
    Kernel_ArchUnlock(psw);
    while (threads[thread].state == THREAD_SLEEPING)
    {
    }
    return KERNEL_OK;
}

/*-------------------------------------------------------------------------------------------------
    KernelTick
-------------------------------------------------------------------------------------------------*/
uint32_t *KernelTick(uint32_t *frame)
{
    uint8_t i;

    OSTM0_ClearInterrupt();
    threads[currentThread].frame = frame;
    tickCount++;
    for (i = 0U; i < threadCount; i++)
    {
        if ((threads[i].state == THREAD_SLEEPING) &&
            ((int32_t)(tickCount - threads[i].wakeTick) >= 0))
        {
            threads[i].state = THREAD_READY;
        }
    }
    currentThread = KernelDispatcher();
    return threads[currentThread].frame;
}
