#ifndef ICU_H
#define ICU_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define ICU_CHANNEL_MAX         358U
#define ICU_KERNEL_TICK_CHANNEL 84U

/*-------------------------------------------------------------------------------------------------
    ICU_Callback
-------------------------------------------------------------------------------------------------*/
typedef void ( * ICU_Callback )( void * context );

/*-------------------------------------------------------------------------------------------------
    ICU_Result
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    ICU_RESULT_OK,
    ICU_RESULT_INVALID,
    ICU_RESULT_RESERVED,
    ICU_RESULT_UNSUPPORTED
} ICU_Result;

/*-------------------------------------------------------------------------------------------------
    ICU_ExternalSense
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    ICU_EXT_SENSE_DISABLE      = 0U,
    ICU_EXT_SENSE_RISING_EDGE  = 1U,
    ICU_EXT_SENSE_FALLING_EDGE = 2U,
    ICU_EXT_SENSE_BOTH_EDGE    = 3U,
    ICU_EXT_SENSE_LOW_LEVEL    = 4U,
    ICU_EXT_SENSE_HIGH_LEVEL   = 5U
} ICU_ExternalSense;

/* Initialize once at boot. Channel 84 is reserved for the kernel tick.
   Callbacks must acknowledge level-triggered peripheral sources and must not
   block, use floating point, or enable nested interrupts. */

void        ICU_Constructor        ( void );
/* context is passed unchanged to the callback and must outlive the registration. */
ICU_Result  ICU_SetCallback        ( uint16 channel, ICU_Callback callback, void * context );
/* Returns the registered context, or null for an unregistered or unavailable channel. */
void *      ICU_GetContext         ( uint16 channel );
ICU_Result  ICU_Enable             ( uint16 channel );
ICU_Result  ICU_Disable            ( uint16 channel );
ICU_Result  ICU_ClrRF              ( uint16 channel );
ICU_Result  ICU_SetRF              ( uint16 channel );
ICU_Result  ICU_GetRF              ( uint16 channel, uint8 *pending );
ICU_Result  ICU_SetExternalSense   ( uint8 channel, ICU_ExternalSense sense );
/* The output pointer must be valid. */
ICU_Result  ICU_GetExternalSenseRaw( uint8 channel, uint8 * value );
void        ICU_Handler            ( uint16 channel );

/*-------------------------------------------------------------------------------------------------
    extern
-------------------------------------------------------------------------------------------------*/
extern volatile uint16 ICU_DiagLastChannel;
extern volatile uint32 ICU_DiagHitCount;

#endif
