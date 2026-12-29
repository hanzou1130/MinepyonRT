#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "type.h"
#include "Debug.h"
#include "VDI.h"

#include "../src/Kernel/Debug/Debug.c"
#include "../src/VDI/VDI.c"

static uint32 result;
static unsigned int calls;
static uint32 failCount;
static VDI * expectedDevice;
static const char * expectedText;

/*-------------------------------------------------------------------------------------------------
    KernelFail
-------------------------------------------------------------------------------------------------*/
void KernelFail( void )
{
    failCount ++;
}

/*-------------------------------------------------------------------------------------------------
    Transmit
-------------------------------------------------------------------------------------------------*/
static uint32 Transmit( VDI * device, const char * text )
{
    assert( device == expectedDevice );
    assert( strcmp( text, expectedText ) == 0 );
    calls ++;
    return result;
}

/*-------------------------------------------------------------------------------------------------
    main
-------------------------------------------------------------------------------------------------*/
int main( void )
{
    Debug debug = { NULL };
    VDI device = { Transmit, NULL };
    VDI invalid = { NULL, NULL };

    assert( Debug_Transmit( &debug, "test" ) == VDI_NOT_INITIALIZED );
    assert( Debug_Transmit( NULL, "test" ) == VDI_INVALID );
    assert( Debug_Transmit( &debug, NULL ) == VDI_INVALID );
    Debug_Constructor( NULL, &device );
    Debug_Constructor( &debug, NULL );
    assert( debug.device == NULL );
    Debug_Constructor( &debug, &invalid );
    assert( debug.device == NULL );

    expectedDevice = &device;
    expectedText = "test";
    Debug_Constructor( &debug, &device );
    assert( debug.device == &device );
    result = VDI_OK;
    assert( Debug_Transmit( &debug, expectedText ) == VDI_OK );
    result = VDI_TIMEOUT;
    assert( Debug_Transmit( &debug, expectedText ) == VDI_TIMEOUT );
    assert( calls == 2U );

    Debug_Constructor( &debug, &invalid );
    assert( debug.device == NULL );
    assert( Debug_Transmit( &debug, "test" ) == VDI_NOT_INITIALIZED );
    assert( calls == 2U );
    assert( failCount != 0U );
    return 0;
}
