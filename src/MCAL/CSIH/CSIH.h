#ifndef CSIH_H
#define CSIH_H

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
#define CSIH_UNIT_COUNT 4U

enum
{
    CSIH_RESULT_OK,
    CSIH_RESULT_INVALID,
    CSIH_RESULT_BUSY,
    CSIH_RESULT_TIMEOUT,
    CSIH_RESULT_OVERRUN,
    CSIH_RESULT_PARITY_ERROR,
    CSIH_RESULT_DATA_ERROR,
    CSIH_RESULT_CLOCK_ERROR,
    CSIH_RESULT_KERNEL_ERROR
};

typedef enum
{
    CSIH_MODE0,
    CSIH_MODE1,
    CSIH_MODE2,
    CSIH_MODE3
} CSIH_Mode;

typedef enum
{
    CSIH_MSB_FIRST,
    CSIH_LSB_FIRST
} CSIH_BitOrder;

/*-------------------------------------------------------------------------------------------------
    CSIH_Class
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint8 channel;
    uint8 pin;
    uint8 functionNo;
} CSIH_Pin;

typedef struct
{
    CSIH_Pin sck;
    CSIH_Pin so;
    CSIH_Pin si;
    CSIH_Pin cs;
} CSIH_Pins;

typedef struct
{
    uint32 clockHz;
    CSIH_Mode mode;
    uint8 dataBits;
    CSIH_BitOrder bitOrder;
} CSIH_Config;

typedef struct
{
    uintptr baseAddress;
    CSIH_Pins pins;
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
    uint8 unit;
    uint8 chipSelect;
    volatile uint8 initialized;
    volatile uint8 active;
    uint8 received;
    uint8 transmitted;
    volatile uint32 result;
} CSIH;

/* RH850/F1KM-S1, R7F701684 (100-pin), master/direct-access mode.
   Constructor copies the pin configuration. Supply legal mux selections for
   the selected unit and hardware CS number (0..7, 0..5, 0..3, 0..3 for units
   0..3). Pins must not be shared with another peripheral. CGC and ICU must
   already be initialized; CKSCLK_ICSI must be the existing 80 MHz PPLLCLK,
   with the default interrupt-channel routing. Keep the shared CSI clock
   source unchanged while any CSIH/CSIG unit is active.
   One initialized object owns a unit. Do not copy or reconstruct an owned
   object. Object/config pointers must be valid. Lifecycle operations may run
   at boot or from an interrupt-enabled thread; they serialize with transfers.

   Config: SPI mode 0..3, 2..16 data bits, MSB/LSB first, no parity.
   The actual SCK (clockHz in the object) is rounded down to a realizable rate
   not exceeding the request. Requests outside 153 Hz..10 MHz are rejected.
   Hardware CS is active-low and returns inactive BETWEEN FRAMES, including
   frames in the same Transfer. Continuous buffer-spanning CS is not provided.
   Setup is 0.5 SCK cycles; hold is 1 SCK cycle (interrupt delay enabled).
   See hardware manual rev.1.30, sections 20.3, 20.4, 20.6.1.1 and table 7BC.5. */
void CSIH_Constructor( CSIH *this , uint8 unit , const CSIH_Pins *pins , uint8 chipSelect );
void CSIH_Destructor ( CSIH *this );
uint32 CSIH_Initialize( CSIH *this , const CSIH_Config *config );
/* Interrupt-enabled thread context only. Each uint16 is one right-aligned
   frame; high bits are ignored. NULL transmit clocks all-one dummy frames;
   NULL receive discards input. Buffers must remain valid until return and
   may be identical, but must not otherwise overlap. size is a frame count.
   timeoutTicks is 1..0x7fffffff and bounds the complete transfer, not mutex
   acquisition. Timeout/communication/kernel errors abort the transfer and
   require Initialize before reuse; partial receive data is not rolled back.
   Destructor releases the unit, masks/unregisters interrupts and releases
   the pins to GPIO inputs. Call Destructor before entering DeepSTOP and
   Initialize after wakeup; the application owns this power-state sequencing. */
uint32 CSIH_Transfer( CSIH *this , const uint16 *transmit , uint16 *receive ,
                      uint16 size , uint32 timeoutTicks );

#endif
