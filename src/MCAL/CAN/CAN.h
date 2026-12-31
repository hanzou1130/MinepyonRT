#ifndef CAN_H
#define CAN_H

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
#define CAN_CHANNEL_COUNT 6U
#define CAN_RECEIVE_DEPTH 8U

enum
{
    CAN_RESULT_OK,
    CAN_RESULT_NOT_READY,
    CAN_RESULT_BUSY,
    CAN_RESULT_TIMEOUT,
    CAN_RESULT_OVERRUN,
    CAN_RESULT_BUS_OFF,
    CAN_RESULT_DATA_ERROR,
    CAN_RESULT_CLOCK_ERROR,
    CAN_RESULT_KERNEL_ERROR,
    CAN_RESULT_UNSUPPORTED
};

typedef enum
{
    CAN_CLASSIC,
    CAN_FD
} CAN_Mode;

/*-------------------------------------------------------------------------------------------------
    CAN_Class
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint8 channel;
    uint8 pin;
    uint8 functionNo;
} CAN_Pin;

typedef struct
{
    CAN_Pin tx;
    CAN_Pin rx;
} CAN_Pins;

typedef struct
{
    uint8 tseg1;
    uint8 tseg2;
    uint8 sjw;
} CAN_BitTiming;

typedef struct
{
    CAN_Mode mode;
    uint16 prescaler;
    CAN_BitTiming nominal;
    CAN_BitTiming data;
    uint8 tdcEnable;
    uint8 tdcOffset;
} CAN_Config;

typedef struct
{
    uint32 id;
    uint8 data[ 64 ];
    uint16 timestamp;
    uint8 dlc;
    uint8 extended;
    uint8 fd;
    uint8 brs;
    uint8 rtr;
    uint8 esi;
} CAN_Frame;

typedef struct
{
    CAN_Pins pins;
    PORT tx;
    PORT rx;
    Mutex transmitMutex;
    Mutex receiveMutex;
    Kernel_Event transmitEvent;
    Kernel_Event receiveEvent;
    CAN_Frame receiveQueue[ CAN_RECEIVE_DEPTH ];
    volatile uint32 fault;
    volatile uint32 transmitResult;
    uint8 channel;
    uint8 fdEnabled;
    volatile uint8 initialized;
    volatile uint8 transmitting;
    volatile uint8 head;
    volatile uint8 tail;
    volatile uint8 count;
    volatile uint8 overrun;
} CAN;

/* RH850/F1KM-S1 R7F701684 (100-pin), RCFDC0 CAN0..CAN5.
   CGC/ICU must be initialized, with PPLLCLK=80 MHz, CKSCLK_ICAN=80 MHz
   and CKSCLK_IPERI2=40 MHz. Shared clock settings must remain unchanged.
   This driver exclusively manages RCFDC0, reserving one accept-all rule
   and one 8-message/64-byte RX FIFO per channel (3648 bytes of CAN RAM).
   Adding/removing a channel does not reset other channels.
   External transceiver enable/standby and bus termination are application
   responsibilities. Supply the selected channel's legal TX/RX pin muxes.
   Pins must not be shared. Pointers/configuration values must be valid.
   One object owns a channel. Do not copy or reconstruct an owned object.

   Timing fields are physical Tq counts, not register encodings:
     nominal: TSEG1=4..128, TSEG2=2..32, SJW=1..TSEG2, TSEG1>TSEG2.
     FD data: TSEG1=2..16, TSEG2=2..8, SJW=1..TSEG2, TSEG1>=TSEG2.
     rate = 40000000 / (prescaler * (1 + TSEG1 + TSEG2)).
   prescaler=1..1024 for Classic, 1..256 for FD, shared by both phases.
   With TDC enabled, prescaler must be 1 or 2; tdcOffset=0..127 CAN clocks,
   with measured loop delay added by hardware. Select it for the board.
   tdcEnable is 0/1; data timing/TDC are ignored in Classic-only mode.
   Example 500 kbps / 2 Mbps, before choosing board-specific TDC:
     { CAN_FD , 1U , { 63U , 16U , 16U } , { 15U , 4U , 4U } , 0U , 0U }
   CAN_FD accepts/transmits BOTH Classic and ISO CAN FD frames.
   Initialization and teardown may run at boot or in an interrupt-enabled
   thread, and serialize with I/O. Initialization discards queued RX data.
   Call Destructor even after failed Initialize to release claimed resources.
   See hardware manual rev.1.30, chapter 24, especially 24.10 and 24.11. */
void CAN_Constructor( CAN *this , uint8 channel , const CAN_Pins *pins );
void CAN_Destructor( CAN *this );
uint32 CAN_Initialize( CAN *this , const CAN_Config *config );

/* Interrupt-enabled thread context only; one sender and one receiver may
   operate concurrently. timeoutTicks=1..0x7fffffff bounds I/O, excluding
   mutex acquisition. Frames are copied; output is unchanged on RX failure.
   id: 11/29-bit right-aligned; flags: 0/1; dlc: raw wire DLC 0..15.
   Classic DLC 9..15 carries 8 bytes; FD DLC 9..15 carries
   12,16,20,24,32,48,64 bytes. RTR is Classic-only (no payload); BRS is
   FD-only. TX esi/timestamp are ignored (hardware determines ESI).
   RX preserves DLC, ESI and the wrapping 16-bit hardware timestamp.
   Hardware/software RX overflow drops NEW frames and is reported once by
   Receive before returning retained frames. A receive timeout is nonfatal.
   Bus-off, TDC violations, TX timeout and kernel wait failures stop only
   this channel and require Initialize. A timed-out TX may already have
   reached the bus; successful return means hardware TX completion.
   Destructor releases pins to GPIO inputs. Before DeepSTOP, destruct ALL
   objects. The application must also sequence the clock domains as required
   by manual 12C.4.3.9, then restore the above clocks and reconstruct/
   reinitialize after wakeup. STOP operation on PPLL is not supported. */
uint32 CAN_Send( CAN *this , const CAN_Frame *frame , uint32 timeoutTicks );
uint32 CAN_Receive( CAN *this , CAN_Frame *frame , uint32 timeoutTicks );

#endif
