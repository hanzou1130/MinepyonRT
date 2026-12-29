#ifndef TAUJ_H
#define TAUJ_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    TAUJ_Result
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    TAUJ_RESULT_OK,
    TAUJ_RESULT_INVALID,
    TAUJ_RESULT_BUSY,
    TAUJ_RESULT_TIMEOUT,
    TAUJ_RESULT_ERROR,
    TAUJ_RESULT_NOT_INITIALIZED
} TAUJ_Result;

/*-------------------------------------------------------------------------------------------------
    TAUJ
-------------------------------------------------------------------------------------------------*/
/* Object pointers must be valid. One object owns TAUJ0 channel 3;
   initialized objects must not be copied. */
typedef struct
{
    uint32 baseAddress;
    uint8 initialized;
} TAUJ;

void        TAUJ_Constructor( TAUJ * this );
TAUJ_Result TAUJ_Initialize ( TAUJ * this, uint64 periodMs );
TAUJ_Result TAUJ_Start      ( TAUJ * this );
TAUJ_Result TAUJ_Stop       ( TAUJ * this );

#endif
