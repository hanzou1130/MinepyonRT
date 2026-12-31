/*-------------------------------------------------------------------------------------------------
    LAYER   :   MCAL
    FILE    :   MCAL.h
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Microcontroller Abstraction Layer
-------------------------------------------------------------------------------------------------*/

#ifndef MCAL_H
#define MCAL_H

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define UNIT0       0
#define UNIT1       1
#define UNIT2       2
#define UNIT3       3

/*-------------------------------------------------------------------------------------------------
    API
-------------------------------------------------------------------------------------------------*/
void    MCAL_Constructor    ( void );
void    MCAL_Destructor     ( void );
/* Enter with interrupts disabled, wake sources armed, and CPU clock off PLL. */
void    MCAL_Deepstop       ( void );
/* Release retained I/O after peripheral and port configuration on startup. */
void    MCAL_Wakeup         ( void );

#endif
