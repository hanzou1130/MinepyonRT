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
void    STBC_ArmDeepstop    ( void );
uint8   STBC_DeepstopPending( void );
void    STBC_DisarmDeepstop ( void );
void    STBC_Deepstop       ( void );
void    STBC_Wakeup         ( void );
uint8   STBC_WasDeepstopWakeup( void );

#endif
