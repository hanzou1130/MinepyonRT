#ifndef RLIN3_H
#define RLIN3_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"
#include "Kernel_Event.h"
#include "VDI.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define UNIT0   0

/* RLIN30 uses P0_2/P0_3 and the starter kit's J14 UART connections.
   The 40 MHz LIN clock produces 40 MHz / 13 = 3.077 Mbps, 8N1.
   The on-board FT232R should be configured for 3 Mbps. Transmit and receive are
   independently serialized and interrupt-driven; transmit interrupts occur per
   byte to keep receive enabled. Sustained full-duplex throughput depends on
   interrupt latency. Initialized objects must not be copied.
   Transmit and receive wait in thread context. Receive waits for CRLF,
   strips CRLF, and truncates to size - 1.
   Overrun, framing errors, and buffer overflow return VDI_RECEIVE_ERROR; input
   is discarded through the next CRLF to restore line alignment. */
#define RLIN3_RX_BUFFER_SIZE 2048U

typedef struct RLIN3
{
    VDI vdi;
    Kernel_Event rxEvent;
    Kernel_Event txEvent;
    volatile uint8 * registers;
    uint8 unit;
    volatile uint8 stopped;
    volatile uint16 rxRead;
    volatile uint16 rxWrite;
    volatile uint16 rxDiscardTo;
    volatile uint16 rxStopDiscardTo;
    volatile uint32 rxErrorGeneration;
    uint32 rxHandledErrorGeneration;
    volatile uint32 rxStopGeneration;
    uint32 rxHandledStopGeneration;
    volatile uint8 rxDropping;
    volatile uint8 rxLastCR;
    volatile uint8 rxResyncAfterStop;
    volatile uint8 rxBuffer[ RLIN3_RX_BUFFER_SIZE ];
    const char * volatile txText;
    volatile uint8 txActive;
} RLIN3;

/*-------------------------------------------------------------------------------------------------
    RLIN3_API
-------------------------------------------------------------------------------------------------*/
/* Object pointers must be valid. Construct before using the device. */
void    RLIN3_Constructor   ( RLIN3 * this, uint8 unit );
/* Interrupt-enabled thread context only; lifecycle operations use the transmit
   Mutex. Mode polling and pin setup leave interrupts enabled. Stop waits for
   transmission to finish. A pending
   receive remains waiting; incomplete data, framing errors during resync, and
   the first line after resume are discarded. Transmits while stopped are errors. */
void    RLIN3_Stop          ( RLIN3 * this );
void    RLIN3_Wakeup        ( RLIN3 * this );
/* Keep P0_3 in the shared RLIN30RX/INTP10 function for DeepSTOP wake-up.
   Requires interrupt-enabled thread context and serializes with Stop/Resume.
   INTP requires 600 ns pulses for guaranteed detection; a 3 Mbps bit is
   about 333 ns. Wake-up data is lost: wait for restart before retransmitting. */
uint32  RLIN3_PrepareDeepstop( RLIN3 * this );

#endif
