#ifndef PORT_H
#define PORT_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define PORT_PIN_MAX    16U
#define PORT_OUTPUT     0U
#define PORT_INPUT      1U
#define ALT0            0U
#define ALT1            1U
#define ALT2            2U
#define ALT3            3U
#define ALT4            4U
#define ALT5            5U
#define ALT6            6U
#define ALT7            7U

/*-------------------------------------------------------------------------------------------------
    result
-------------------------------------------------------------------------------------------------*/
enum
{
    PORT_RESULT_OK,
    PORT_RESULT_INVALID,
    PORT_RESULT_UNSUPPORTED,
    PORT_RESULT_ERROR
};

/*-------------------------------------------------------------------------------------------------
    PORT_Mode
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    PORT_MODE_GPIO,
    PORT_MODE_PERIPHERAL
} PORT_Mode;

/*-------------------------------------------------------------------------------------------------
    PORT_Level
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    PORT_LEVEL_LOW,
    PORT_LEVEL_HIGH
} PORT_Level;

/*-------------------------------------------------------------------------------------------------
    PORT_DriveStrength
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    PORT_DRIVE_NORMAL,
    PORT_DRIVE_HIGH
} PORT_DriveStrength;

/*-------------------------------------------------------------------------------------------------
    PORT_VMT
-------------------------------------------------------------------------------------------------*/
typedef struct PORT PORT;

typedef struct
{
    uint32 ( *SetMode            )( PORT *this, PORT_Mode mode );
    uint32 ( *SetDirection       )( PORT *this, uint8 dir );
    uint32 ( *SetPullup          )( PORT *this, uint8 enable );
    uint32 ( *SetDrive           )( PORT *this, PORT_DriveStrength strength );
    uint32 ( *SetFunction        )( PORT *this, uint8 functionNo );
    uint32 ( *SetInputBuffer     )( PORT *this, uint8 enable );
    uint32 ( *SetBidirection     )( PORT *this, uint8 enable );
    uint32 ( *SetPeripheralInput )( PORT *this, uint8 enable );
    uint32 ( *SetOpenDrain       )( PORT *this, uint8 enable );
    uint32 ( *Write              )( PORT *this, PORT_Level level );
    uint32 ( *Read               )( PORT *this, PORT_Level *level );
    uint32 ( *Toggle             )( PORT *this );
} PORT_VMT;

/*-------------------------------------------------------------------------------------------------
    PORT
-------------------------------------------------------------------------------------------------*/
struct PORT
{
    const PORT_VMT *vmt;
    uint8   channel;
    uint8   pin;
    uint8   dir;
};

/* R7F701684, 100-pin package. Object and output pointers must be valid.
   Construct before use; configure direction separately. Call order is the
   caller's responsibility. The constructor installs the shared hardware VMT;
   object operations dispatch through vmt. A replacement
   VMT must provide all methods and outlive every object that references it.
   Configuration (PORT_Set*) uses a module Mutex: boot or interrupt-enabled
   thread context only. Mask the affected peripheral's interrupts before
   changing its pin configuration. ISRs must not write protected port registers.
   Read, Write and Toggle use single register accesses and do not take a Mutex. */

PORT *      GetPORT                ( uint8 channel, uint8 pin );
void        PORT_Constructor       ( PORT * this, uint8 channel, uint8 pin, uint8 dir );
uint32      PORT_SetMode           ( PORT * this, PORT_Mode mode );
uint32      PORT_SetDirection      ( PORT * this, uint8 dir );
uint32      PORT_SetPullup         ( PORT * this, uint8 enable );
/* Address-based convenience API; the VMT SetDrive method takes a PORT object. */
uint32      PORT_SetDrive          ( uint8 channel, uint8 pin, PORT_DriveStrength strength );
uint32      PORT_SetFunction       ( PORT * this, uint8 functionNo );
uint32      PORT_SetInputBuffer    ( PORT * this, uint8 enable );
uint32      PORT_SetBidirection    ( PORT * this, uint8 enable );
uint32      PORT_SetPeripheralInput( PORT * this, uint8 enable );
uint32      PORT_SetOpenDrain      ( PORT * this, uint8 enable );
uint32      PORT_Write             ( PORT * this, PORT_Level level );
uint32      PORT_Read              ( PORT * this, PORT_Level * level );
uint32      PORT_Toggle            ( PORT * this );

#endif
