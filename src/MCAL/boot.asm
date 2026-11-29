; RH850/F1KMS-1 reset and exception vectors
USE_TABLE_REFERENCE_METHOD .set 1
EI_CHANNEL_COUNT           .set 358

    .section "RESET", text
    .align 512
    jr32 __start

    .align 16
    syncp
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler_EI
    .align 16
    jr32 _TrapHandler_EI
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    syncp
    jr32 _TrapHandler_EI
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    jr32 _TrapHandler
    .align 16
    syncp
    jr32 _TrapHandler
    .align 16
    syncp
    jr32 _TrapHandler

    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher
    .align 16
    syncp
    jr32 _ICU_Dispatcher

    .section "EIINTTBL", const
    .align 512
_INT_Vectors:
    .rept 84
    .dw #_ICU_Dispatcher
    .endm
    .dw #_Kernel_TickEntry
    .rept EI_CHANNEL_COUNT-85
    .dw #_ICU_Dispatcher
    .endm

    .section ".text", text
    .align 2
_ICU_Dispatcher:
    stsr 13, r6, 0
    andi 0x01FF, r6, r6
    jarl _ICU_Handler, lp
    eiret

    .align 2
__start:
    $nowarning
    mov r0, r1
    $warning
    mov r0, r2
    mov r0, r3
    mov r0, r4
    mov r0, r5
    mov r0, r6
    mov r0, r7
    mov r0, r8
    mov r0, r9
    mov r0, r10
    mov r0, r11
    mov r0, r12
    mov r0, r13
    mov r0, r14
    mov r0, r15
    mov r0, r16
    mov r0, r17
    mov r0, r18
    mov r0, r19
    mov r0, r20
    mov r0, r21
    mov r0, r22
    mov r0, r23
    mov r0, r24
    mov r0, r25
    mov r0, r26
    mov r0, r27
    mov r0, r28
    mov r0, r29
    mov r0, r30
    mov r0, r31
    ldsr r0, 0, 0
    ldsr r0, 16, 0

    jarl _hdwinit, lp
    mov #_INT_Vectors, r6
    jarl _set_table_reference_method, lp
    jr32 __cstart

GLOBAL_RAM_ADDR .set 0
GLOBAL_RAM_END  .set 0
LOCAL_RAM_ADDR  .set 0
LOCAL_RAM_END   .set 0

    .align 2
_hdwinit:
    mov lp, r14
    mov GLOBAL_RAM_ADDR, r6
    mov GLOBAL_RAM_END, r7
    jarl _zeroclr4, lp
    mov LOCAL_RAM_ADDR, r6
    mov LOCAL_RAM_END, r7
    jarl _zeroclr4, lp
    mov r14, lp
    jmp [lp]

    .align 2
_zeroclr4:
    br .L.zeroclr4.check
.L.zeroclr4.clear:
    st.w r0, [r6]
    add 4, r6
.L.zeroclr4.check:
    cmp r6, r7
    bh .L.zeroclr4.clear
    jmp [lp]

    .align 2
_set_table_reference_method:
    ldsr r6, 4, 1
    ICBASE .set 0xFFFEEA00
    mov ICBASE, r10
    set1 6, 0[r10]
    set1 6, 2[r10]
    set1 6, 4[r10]
    jmp [lp]
