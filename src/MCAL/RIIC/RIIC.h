#ifndef RIIC_H
#define RIIC_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    "type.h"
#include    "Kernel.h"
#include    "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define I2C_CLOCK_HZ            555556UL

enum
{
    RIIC_RESULT_OK = 0,
    RIIC_RESULT_NACK,
    RIIC_RESULT_ARBITRATION_LOST,
    RIIC_RESULT_TIMEOUT,
    RIIC_RESULT_INVALID
} ;

/*-------------------------------------------------------------------------------------------------
    RIIC_State
-------------------------------------------------------------------------------------------------*/
enum
{
    RIIC_IDLE,
    RIIC_WAIT_BUS,
    RIIC_SEND_ADDRESS,
    RIIC_SEND_DATA,
    RIIC_WAIT_END,
    RIIC_WAIT_STOP
} ;

/*-------------------------------------------------------------------------------------------------
    RIIC_Class
-------------------------------------------------------------------------------------------------*/
typedef struct RIIC
{
    volatile uint8 * registers;
    Kernel_Event event;
    PORT sda;
    PORT scl;
    const uint8 * data;
    uint32 clockHz;
    uint16 size;
    uint16 index;
    uint16 transmitChannel;
    uint16 eventChannel;
    uint16 endChannel;
    uint8 address;
    uint8 functionNo;
    volatile uint32 state;
    volatile uint32 result;
    volatile uint8 initialized;
    uint8 owned;
    uint8 stopping;
    uint8 stopped;
} RIIC;

/* Object pointers must be valid. Constructor stores a valid unit configuration
   or leaves the object unusable. Do not copy an initialized object; the first
   object initialized on a unit owns that unit. */
void        RIIC_Constructor ( RIIC * this, uint8 unit );
/* Initialize once before use. clockHz must be nonzero; the hardware specifies
   a maximum SCL of 400 kHz. SCL depends on the assumed 40 MHz clock. */
uint32 RIIC_Initialize  ( RIIC * this, uint32 clockHz );
/* One writer per RIIC unit; call from a running thread with interrupts enabled.
   The buffer must remain valid until return; it may be null only when size is zero.
   A transfer timeout resets RIIC and
   requires bus recovery and reinitialization before another transfer. */
uint32 RIIC_Write       ( RIIC * this, uint8 address7, const uint8 * data, uint16 size );
/* Stop waits for an active transfer. New writes during stopping or while stopped
   are errors. The bus must be free after the transfer. Resume restores the
   previous bitrate. Both functions require thread context with interrupts enabled. */
uint32 RIIC_Stop        ( RIIC * this );
uint32 RIIC_Resume      ( RIIC * this );

#endif
