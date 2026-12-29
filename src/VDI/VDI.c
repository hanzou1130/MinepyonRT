/*-------------------------------------------------------------------------------------------------
    LAYER   :   VDI
    FILE    :   VDI.h
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   Virtual Device Interface
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include <stddef.h>
#include "type.h"
#include "Kernel.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    VDI_CheckResult
-------------------------------------------------------------------------------------------------*/
static uint32 VDI_CheckResult( uint32 result )
{
    if ( result != VDI_OK )
    {
        KernelFail( );
    }
    return result;
}

/*-------------------------------------------------------------------------------------------------
    VDI_Transmit
-------------------------------------------------------------------------------------------------*/
inline  uint32 VDI_Transmit( VDI * this, const char * text )
{
    if ( this == NULL || this->Transmit == NULL || text == NULL )
    {
        return VDI_CheckResult( VDI_INVALID );
    }
    return VDI_CheckResult( this->Transmit( this, text ) );
}

/*-------------------------------------------------------------------------------------------------
    VDI_Receive
-------------------------------------------------------------------------------------------------*/
inline  uint32 VDI_Receive( VDI * this, char * text, uint32 size )
{
    if ( this == NULL || this->Receive == NULL || text == NULL || size == 0U )
    {
        return VDI_CheckResult( VDI_INVALID );
    }
    return VDI_CheckResult( this->Receive( this, text, size ) );
}
