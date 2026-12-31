/*-------------------------------------------------------------------------------------------------
    LAYER   :   MCAL
    FILE    :   STBC.h
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Stand-by Controller
-------------------------------------------------------------------------------------------------*/

#ifndef STBC_H
#define STBC_H

#include    "type.h"

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
void    STBC_Constructor    ( void );
/* Arm with interrupts locked after RLIN30 has configured P0_3 as its receive
   input. INTP10/channel 46 is reserved until disarmed. Serial activity may
   wake DeepSTOP but the wake-up data is not retained. */
void    STBC_ArmDeepstop    ( void );
uint8   STBC_DeepstopPending( void );
void    STBC_DisarmDeepstop ( void );
void    STBC_Deepstop       ( void );
void    STBC_Wakeup         ( void );
uint8   STBC_WasDeepstopWakeup( void );

#endif
