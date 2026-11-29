#ifndef OSTM_H
#define OSTM_H

#include <stdint.h>

typedef enum
{
    OSTM_RESULT_OK = 0,
    OSTM_RESULT_TIMEOUT
} OSTM_Result;

OSTM_Result OSTM0_Start(uint32_t compare);
void OSTM0_ClearInterrupt(void);

#endif
