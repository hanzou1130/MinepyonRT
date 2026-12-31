/*-------------------------------------------------------------------------------------------------
    LAYER   :
    FILE    :   Type.h
    CPU     :
    RTOS    :   MinepyonRT
    Overview:   Type Declaration
-------------------------------------------------------------------------------------------------*/

#ifndef TYPE_H
#define TYPE_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include    <stdint.h>

/*-------------------------------------------------------------------------------------------------
    type
-------------------------------------------------------------------------------------------------*/
typedef int8_t    int8;
typedef int16_t   int16;
typedef int32_t   int32;
typedef int64_t   int64;
typedef uint8_t   uint8;
typedef uint16_t  uint16;
typedef uint32_t  uint32;
typedef uint64_t  uint64;
typedef intptr_t  intptr;
typedef uintptr_t uintptr;

typedef void ( *CALLBACK )( void );

/*-------------------------------------------------------------------------------------------------
    register
-------------------------------------------------------------------------------------------------*/
#define REG8( address )( *( volatile uint8  * )( uintptr )( address ) )
#define REG16( address )( *( volatile uint16 * )( uintptr )( address ) )
#define REG32( address )( *( volatile uint32 * )( uintptr )( address ) )

#endif
