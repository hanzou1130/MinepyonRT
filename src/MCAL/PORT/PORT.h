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

/*-------------------------------------------------------------------------------------------------
    PORT_Result
-------------------------------------------------------------------------------------------------*/
typedef enum
{
    PORT_RESULT_OK,
    PORT_RESULT_INVALID,
    PORT_RESULT_UNSUPPORTED,
    PORT_RESULT_ERROR
} PORT_Result;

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
    PORT
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint8   channel;
    uint8   pin;
    uint8   dir;
    uint8   initialized;
} PORT;

/* R7F701684, 100-pin package. Object and output pointers must be valid.
   Construct before use; configure direction separately. */

PORT *      GetPORT                ( uint8 channel, uint8 pin );
void        PORT_Constructor       ( PORT * this, uint8 channel, uint8 pin, uint8 dir );
PORT_Result PORT_SetMode           ( PORT * this, PORT_Mode mode );
PORT_Result PORT_SetDirection      ( PORT * this, uint8 dir );
PORT_Result PORT_SetPullup         ( PORT * this, uint8 enable );
PORT_Result PORT_SetDrive          ( uint8 channel, uint8 pin, PORT_DriveStrength strength );
PORT_Result PORT_SetFunction       ( PORT * this, uint8 functionNo );
PORT_Result PORT_SetInputBuffer    ( PORT * this, uint8 enable );
PORT_Result PORT_SetBidirection    ( PORT * this, uint8 enable );
PORT_Result PORT_SetPeripheralInput( PORT * this, uint8 enable );
PORT_Result PORT_SetOpenDrain      ( PORT * this, uint8 enable );
PORT_Result PORT_Write             ( PORT * this, PORT_Level level );
PORT_Result PORT_Read              ( PORT * this, PORT_Level * level );
PORT_Result PORT_Toggle            ( PORT * this );

#endif
