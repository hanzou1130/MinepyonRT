/*-------------------------------------------------------------------------------------------------
    LAYER   :   VDI
    FILE    :   VDI.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Virtual Device Interface
-------------------------------------------------------------------------------------------------*/

#ifndef VDI_H
#define VDI_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
enum
{
    VDI_OK               ,
    VDI_INVALID          ,
    VDI_TIMEOUT          ,
    VDI_NOT_INITIALIZED  ,
    VDI_RECEIVE_ERROR    ,
    VDI_NACK             ,
    VDI_ARBITRATION_LOST ,
    VDI_IO_ERROR
} ;

/*-------------------------------------------------------------------------------------------------
    VDI_Class
-------------------------------------------------------------------------------------------------*/
typedef struct VDI VDI;

struct VDI
{
    uint32 ( *Transmit )( VDI *this , const char * text );
    uint32 ( *Receive  )( VDI *this ,       char * text , uint32 size );
    void * context;
    uint32 ( *TransmitAt )( VDI *this , uint8 x , uint8 y , const char * text );
};

/*-------------------------------------------------------------------------------------------------
    VDI_API
-------------------------------------------------------------------------------------------------*/
/* Object and text pointers must be valid. */
uint32 VDI_Transmit ( VDI *this , const char * text );
uint32 VDI_Receive  ( VDI *this ,       char * text , uint32 size );
/* x is the row and y is the column, both starting at 0. */
uint32 VDI_TransmitAt( VDI *this , uint8 x , uint8 y , const char * text );

#endif
