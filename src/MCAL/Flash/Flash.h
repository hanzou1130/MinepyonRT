#ifndef FLASH_H
#define FLASH_H

/*-------------------------------------------------------------------------------------------------
    include
-------------------------------------------------------------------------------------------------*/
#include "type.h"

/*-------------------------------------------------------------------------------------------------
    define
-------------------------------------------------------------------------------------------------*/
#define FLASH_SIZE_BYTES        65536UL
#define FLASH_BLOCK_SIZE        64U
#define FLASH_BLOCK_COUNT       1024U
#define FLASH_WORD_SIZE         4U

enum
{
    FLASH_RESULT_OK,
    FLASH_RESULT_NOT_INITIALIZED,
    FLASH_RESULT_BUSY,
    FLASH_RESULT_RANGE_ERROR,
    FLASH_RESULT_BLANK,
    FLASH_RESULT_NOT_BLANK,
    FLASH_RESULT_CONFIGURATION_ERROR,
    FLASH_RESULT_WRITE_ERROR,
    FLASH_RESULT_ERASE_ERROR,
    FLASH_RESULT_ECC_CORRECTED,
    FLASH_RESULT_ECC_UNCORRECTABLE,
    FLASH_RESULT_HARDWARE_ERROR,
    FLASH_RESULT_TIMEOUT,
    FLASH_RESULT_RESET_REQUIRED,
    FLASH_RESULT_KERNEL_ERROR
};

/*-------------------------------------------------------------------------------------------------
    Flash_Class
-------------------------------------------------------------------------------------------------*/
typedef struct
{
    uint32 lastStatus;
    uint32 errorOffset;
    uint16 cpuFrequencyMHz;
    uint8 lastAccessStatus;
    uint8 lastEccStatus;
    uint8 initialized;
} Flash;

/* R7F701684 Data Flash only: 64 KiB at FF200000H, 1024 erase blocks.
   Direct FACI control; no FDL/FCL or vendor source is required.
   Specification: Renesas R01UH0622EJ0130, sections 3-6, 8.3, 10 and 11.2:
   https://www.renesas.com/en/document/mah/rh850f1k-users-manual-flash-hardware-interface
   S1 geometry/ECC/IRQs: R01UH0684JJ0130 sections 44.2.2, 40C.2.3 and 7BC.
   One object owns the flash sequencer, Data Flash and its ECC controller.
   No other FDL/FCL, direct accesses, DMA or ISR may use them concurrently.
   Do not copy/reconstruct an owner. ICU must be initialized beforehand.
   IRQs 110/111 must be unregistered; this polling driver masks/clears them.
   Constructors/destructors do not erase data. Destructor releases software
   ownership and restores FAEINT; the owned ICU channels remain masked.
   No code Flash, ID, protection, option-byte or clock settings are changed.
   All methods serialize through one static mutex. Call at boot or from an
   interrupt-enabled supervisor thread, never an ISR. Pointers must be valid.
   cpuFrequencyMHz=16..120 is the actual CPU clock rounded UP to MHz.
   FPCKAR is set to ceil(cpuFrequencyMHz/4), matching F1KM-S1's fPCLK.
   ECC detection/correction must already be enabled, with test mode disabled.
   Keep clock and power configuration unchanged throughout each method.
   Successful methods leave the sequencer in read mode. Quiesce all callers
   before system power transitions and reinitialize after STOP/DeepSTOP or a
   CPU clock change. Power-state integration is not provided here.
   Destruct even after failed initialization to release a claimed owner. */
void Flash_Constructor( Flash *this );
void Flash_Destructor( Flash *this );
uint32 Flash_Initialize( Flash *this , uint16 cpuFrequencyMHz );

/* offset is a Data Flash BYTE OFFSET (not a CPU address), aligned to 4 bytes.
   wordCount counts uint32 words; buffers must be 4-byte aligned internal RAM.
   Operations are synchronous; buffers must remain valid until return.
   Read checks every word for blank state, then reads with ECC reporting.
   If any word is blank, returns BLANK without modifying the buffer.
   Write blank-checks the ENTIRE range before programming; returns NOT_BLANK
   without writing if any word is already programmed. No automatic erase,
   read/modify/write, wear leveling or power-failure atomicity is provided.
   Erase uses block numbers/counts, NOT byte offsets; data outside the selected
   blocks is unchanged. Zero counts are successful no-ops on an initialized
   object, including at the end of the range.
   Commands are polled with interrupts enabled. Per-command limits are 5 ms
   for programming, 20 ms for erasure and 7 ms for a <=2 KiB blank check;
   each exceeds 1.1 times the slowest specified maximum at fPCLK>=4 MHz.
   Mode transitions/forced stops use 1 ms. Kernel ticks provide deadlines
   when running; a conservative CPU-cycle lower-bound poll budget also applies
   at boot or if ticks stop. These are not whole-operation deadlines.
   Tick quantization and preemption may extend these conservative budgets.
   Errors may leave partially written/erased data or a partial read buffer.
   After an interrupted program/erase, re-erase the affected block before use;
   blank checking cannot establish that an interrupted erase succeeded.
   ECC_CORRECTED reports a correction; it does not guarantee a full buffer.
   ECC_UNCORRECTABLE means the read stopped. Both require investigation.
   lastStatus/lastAccessStatus preserve FSTATR/FASTAT before recovery;
   lastEccStatus preserves DFERSTR (or bit 7 for a pre-existing ECC overflow).
   ECC notifications are temporarily masked during reads, then restored;
   consumed ECC/overflow flags are cleared, not detection/correction settings.
   Pre-existing ECC flags are reported without reading any data.
   errorOffset is meaningful on BLANK/NOT_BLANK/ECC results and is a byte
   offset. Inspect diagnostics before
   another caller changes the object. Hardware/ECC/timeout errors invalidate
   the object; Initialize is required before further I/O. Failed recovery
   returns RESET_REQUIRED and blocks all future initialization until hardware
   reset. Do not access Data Flash in that state; use watchdog/reset handling. */
uint32 Flash_Read( Flash *this , uint32 offset , uint32 *data , uint16 wordCount );
uint32 Flash_Write( Flash *this , uint32 offset , const uint32 *data , uint16 wordCount );
uint32 Flash_Erase( Flash *this , uint16 firstBlock , uint16 blockCount );

#endif
