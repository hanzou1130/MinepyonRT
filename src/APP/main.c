/*-------------------------------------------------------------------------------------------------
    LAYER   :   APP
    FILE    :   Main.c
    CPU     :   RH850F1KMS-1
    RTOS    :   MinepyonRT
    Overview:   main
-------------------------------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "ThreadA.h"
#include    "ThreadADC.h"
#include    "ThreadINT.h"
#include    "ThreadENC.h"
#include    "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
void    main( void )
{
    Kernel_CreateThread ( ThreadA   , 1U , "ThreadA" );
    Kernel_CreateThread ( ThreadADC , 1U , "ThreadADC" );
    Kernel_CreateThread ( ThreadINT , 1U , "ThreadINT" );
    Kernel_CreateThread ( ThreadENC , 1U , "ThreadENC" );

    Kernel_Start        ( );
 }
