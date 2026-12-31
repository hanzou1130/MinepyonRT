/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel.h"
#include "Kernel_Internal.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define KERNEL_PSW_INTERRUPTS_DISABLED_MASK 0x20U

/*-------------------------------------------------------------------------------------------------
    object
-------------------------------------------------------------------------------------------------*/
static volatile uint32 interruptDepth;
static uint32 interruptPsw;

/*-------------------------------------------------------------------------------------------------
    Kernel_InterruptReset
-------------------------------------------------------------------------------------------------*/
void Kernel_InterruptReset( void )
{
    interruptDepth = 0U;
    interruptPsw = 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_WereInterruptsDisabled
-------------------------------------------------------------------------------------------------*/
uint8 Kernel_WereInterruptsDisabled( uint32 savedPsw )
{
    return ( savedPsw & KERNEL_PSW_INTERRUPTS_DISABLED_MASK ) != 0U;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_DI
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_DI( void )
{
    uint32 psw = Kernel_ArchDisable( );

    if ( interruptDepth == 0xFFFFFFFFUL )
    {
        Kernel_Fail( );
        return psw;
    }
    if ( interruptDepth == 0U )
    {
        interruptPsw = psw;
    }
    interruptDepth++;
    return psw;
}

/*-------------------------------------------------------------------------------------------------
    Kernel_EI
-------------------------------------------------------------------------------------------------*/
void Kernel_EI( void )
{
    if ( interruptDepth == 0U )
    {
        Kernel_Fail( );
        return;
    }
    interruptDepth--;
    if ( interruptDepth == 0U )
    {
        Kernel_ArchRestore( interruptPsw );
    }
}

/*-------------------------------------------------------------------------------------------------
    Kernel_InterruptPrepareSwitch
-------------------------------------------------------------------------------------------------*/
uint32 Kernel_InterruptPrepareSwitch( void )
{
    uint32 psw;

    if ( interruptDepth != 1U )
    {
        Kernel_Fail( );
        return 0U;
    }
    psw = interruptPsw;
    /* The architecture keeps DI set until it restores the selected frame. */
    interruptDepth = 0U;
    return psw;
}
