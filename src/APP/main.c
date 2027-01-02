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
#include    "Debug.h"
#include    "ThreadBME.h"
#include    "ThreadADC.h"
#include    "ThreadINT.h"
#include    "ThreadENC.h"
#include    "ThreadUDS.h"
#include    "Kernel.h"

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
void    main( void )
{
//    ThreadBME_Configure ( Debug_GetDisplay( ) );
//    ThreadINT_Configure( Debug_GetDisplay( ), ThreadBME_Deepstop );
//    Kernel_CreateThread( ThreadBME , 1U , "ThreadBME" );
    ThreadUDS_Configure( Debug_GetDisplay( ) );
    ThreadINT_Configure( Debug_GetDisplay( ), ThreadINT_EnterDeepstop );

    Kernel_CreateThread ( ThreadADC , 1U , "ThreadADC" );
    Kernel_CreateThread ( ThreadINT , 1U , "ThreadINT" );
    Kernel_CreateThread ( ThreadENC , 1U , "ThreadENC" );
    Kernel_CreateThread ( ThreadUDS , 1U , "ThreadUDS" );

    Kernel_Start        ( );
 }
