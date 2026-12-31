#ifndef CSIG_H
#define CSIG_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel_Event.h"
#include "Mutex.h"
#include "PORT.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
enum
{
    CSIG_RESULT_OK,
    CSIG_RESULT_INVALID,
    CSIG_RESULT_BUSY,
    CSIG_RESULT_TIMEOUT,
    CSIG_RESULT_OVERRUN,
    CSIG_RESULT_PARITY_ERROR,
    CSIG_RESULT_DATA_ERROR,
    CSIG_RESULT_CLOCK_ERROR,
    CSIG_RESULT_ROUTING_ERROR,
    CSIG_RESULT_KERNEL_ERROR
};

typedef enum
{
    CSIG_MODE0,
    CSIG_MODE1,
    CSIG_MODE2,
    CSIG_MODE3
} CSIG_Mode;

typedef enum
{
    CSIG_MSB_FIRST,
    CSIG_LSB_FIRST
} CSIG_BitOrder;

/*-------------------------------------------------------------------------------------------------
    CSIG_Class
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint8 channel;
    uint8 pin;
    uint8 functionNo;
} CSIG_Pin;

typedef struct
{
    CSIG_Pin sck;
    CSIG_Pin so;
    CSIG_Pin si;
    uint8 csChannel;
    uint8 csPin;
} CSIG_Pins;

typedef struct
{
    uint32 clockHz;
    CSIG_Mode mode;
    uint8 dataBits;
    CSIG_BitOrder bitOrder;
} CSIG_Config;

typedef struct
{
    CSIG_Pins pins;
    PORT sck;
    PORT so;
    PORT si;
    PORT cs;
    Mutex mutex;
    Kernel_Event event;
    const uint16 * volatile transmit;
    uint16 * volatile receive;
    uint32 clockHz;
    uint16 dataMask;
    uint16 size;
    uint16 index;
    volatile uint32 result;
    volatile uint8 initialized;
    volatile uint8 active;
    uint8 received;
    uint8 transmitted;
} CSIG;

/* RH850/F1KM-S1 R7F701684 (100-pin), CSIG0 master, full duplex.
   Constructor copies the selected CSIG0 SC/SO/SI muxes and a GPIO CS pin.
   All four pins must be distinct and exclusively owned by this object.
   CS is active-low; provide an external pull-up if it must remain inactive
   before initialization or after teardown. No slave/SSI, handshake, parity
   or extended-data-length mode is provided.
   CGC/ICU must already be initialized: CKSCLK_ICSI=PPLLCLK=80 MHz.
   SELB_INTC1 bits 3:2 must remain zero (IRQs 27,28,57). The driver checks,
   but never changes, these shared clock/routing settings. Keep them unchanged
   while this object is initialized, including when CSIH is also in use.
   One initialized object owns CSIG0. Do not copy/reconstruct an owned object.
   Pointers and pin/config values must be valid. mode=0..3, dataBits=7..16,
   bitOrder=MSB/LSB first. Clock requests outside 153 Hz..10 MHz are rejected;
   the realized SCK, rounded down, is stored in clockHz.
   Lifecycle methods may run at boot or in an interrupt-enabled thread and
   serialize with transfers. SCK/SO are configured for high drive strength.
   See manual rev.1.30, chapters 19 and 47C.5.10, and table 7BC.24. */
void CSIG_Constructor( CSIG *this , const CSIG_Pins *pins );
void CSIG_Destructor( CSIG *this );
uint32 CSIG_Initialize( CSIG *this , const CSIG_Config *config );

/* Interrupt-enabled thread context only. Each uint16 is one right-aligned
   frame; high bits are ignored. NULL transmit clocks all-one dummy frames;
   NULL receive discards input. Buffers must remain valid until return and
   may be identical, but must not otherwise overlap. size is a frame count.
   CS remains Low across ALL frames and interrupt gaps in one Transfer.
   It returns High before return, including timeout/error paths. A zero-size
   transfer does not assert CS. Completion waits for both TX and RX IRQs;
   half-SCK interrupt delay is enabled. No device-specific CS setup/hold or
   minimum CS-high interval is programmed; allow for interrupt-driven gaps.
   timeoutTicks=1..0x7fffffff bounds the complete transfer, excluding mutex
   acquisition. Timeout/communication/kernel errors stop CSIG0 and require
   Initialize before reuse; partial receive data is not rolled back.
   Destructor masks/unregisters interrupts and releases pins to GPIO inputs.
   The application must quiesce/destruct before power-state changes and
   restore clocks/routing and initialize again after wakeup. */
uint32 CSIG_Transfer( CSIG *this , const uint16 *transmit , uint16 *receive ,
                      uint16 size , uint32 timeoutTicks );

#endif
