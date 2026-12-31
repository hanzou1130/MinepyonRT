#ifndef ADC_H
#define ADC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    ADC_RESULT_OK,
    ADC_RESULT_INVALID,
    ADC_RESULT_BUSY,
    ADC_RESULT_CLOCK_ERROR,
    ADC_RESULT_INTERRUPT_ERROR
};

typedef void ( *ADC_Callback )( uint16 value , void *context );

/*-------------------------------------------------------------------------------------------------
    ADC
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint8 channel;
    volatile uint8 busy;
    uint8 state;
    ADC_Callback callback;
    void *context;
} ADC;

/* ADCA0 is exclusively owned by one initialized object. Construct before use;
   do not copy or reconstruct it until destruction. The object and any non-NULL
   callback context must remain valid until destruction.
   The caller configures the selected analog pin and reference voltage.
   Channels 0-15 are 12-bit; 16-35 have 10-bit accuracy and return their
   result in bits 11-2. Callbacks run in interrupt context and must not block
   or call ADC operations. ADC_Deepstop retains ownership, prevents new
   conversions and waits without a timeout; waiting requires an interrupt-enabled
   thread.
   ADC_Wakeup restores an ADC stopped for a cancelled DeepSTOP. An actual
   DeepSTOP wake resets the CPU; ordinary RAM is undefined, but retention RAM
   preserves its contents. Reconstruct and initialize the object after boot.
   Initialize only after MCAL_Constructor
   has started MainOSC and ICU.
   ADC_Destructor disables the interrupt and stops any active conversion before
   releasing ownership. If conversion is active or starting, it waits without
   a timeout and requires an interrupt-enabled thread. Errors call Kernel_Fail. */
void    ADC_Constructor ( ADC *this , uint8 channel );
void    ADC_Destructor  ( ADC *this );
uint32  ADC_Initialize  ( ADC *this , ADC_Callback callback , void *context );
uint32  ADC_Start       ( ADC *this );
uint32  ADC_Deepstop    ( ADC *this );
uint32  ADC_Wakeup      ( ADC *this );

#endif
