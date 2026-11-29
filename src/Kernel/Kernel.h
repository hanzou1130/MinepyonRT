#ifndef KERNEL_H
#define KERNEL_H

#include <stdint.h>

#define KERNEL_MAX_THREADS 4U

typedef void (*Kernel_Thread)(void);

typedef enum
{
    KERNEL_OK = 0,
    KERNEL_INVALID,
    KERNEL_FULL,
    KERNEL_TIMER_ERROR
} Kernel_Result;

void Kernel_Init(void);
Kernel_Result Kernel_Create(Kernel_Thread entry, uint8_t priority);
Kernel_Result Kernel_Start(void);
Kernel_Result Kernel_Sleep(uint32_t ticks);

#endif
