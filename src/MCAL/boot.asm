; RH850/F1KMS-1 reset and exception vectors
USE_TABLE_REFERENCE_METHOD .set 1
EI_CHANNEL_COUNT           .set 358

;-------------------------------------------------------------------------------------------------
;   ResetVector
;-------------------------------------------------------------------------------------------------
    .section "RESET", text
    .align 512
    .public _ResetVector
_ResetVector:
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
;-------------------------------------------------------------------------------------------------
;   ICU_Dispatcher
;-------------------------------------------------------------------------------------------------
_ICU_Dispatcher:
    addi -144, sp, sp
    $nowarning
    st.w r1, 0[sp]
    $warning
    st.w r2, 4[sp]
    st.w r4, 8[sp]
    st.w r5, 12[sp]
    st.w r6, 16[sp]
    st.w r7, 20[sp]
    st.w r8, 24[sp]
    st.w r9, 28[sp]
    st.w r10, 32[sp]
    st.w r11, 36[sp]
    st.w r12, 40[sp]
    st.w r13, 44[sp]
    st.w r14, 48[sp]
    st.w r15, 52[sp]
    st.w r16, 56[sp]
    st.w r17, 60[sp]
    st.w r18, 64[sp]
    st.w r19, 68[sp]
    st.w r20, 72[sp]
    st.w r21, 76[sp]
    st.w r22, 80[sp]
    st.w r23, 84[sp]
    st.w r24, 88[sp]
    st.w r25, 92[sp]
    st.w r26, 96[sp]
    st.w r27, 100[sp]
    st.w r28, 104[sp]
    st.w r29, 108[sp]
    st.w r30, 112[sp]
    st.w r31, 116[sp]
    stsr 0, r10, 0
    st.w r10, 120[sp]
    stsr 1, r10, 0
    st.w r10, 124[sp]
    stsr 16, r10, 0
    st.w r10, 128[sp]
    stsr 17, r10, 0
    st.w r10, 132[sp]
    stsr 20, r10, 0
    st.w r10, 136[sp]
    stsr 13, r6, 0
    andi 0x01FF, r6, r6
    jarl32 _ICU_Handler, lp
    mov sp, r6
    jarl32 _Kernel_InterruptExit, lp
    mov r10, sp
    ld.w 120[sp], r10
    ldsr r10, 0, 0
    ld.w 124[sp], r10
    ldsr r10, 1, 0
    ld.w 128[sp], r10
    ldsr r10, 16, 0
    ld.w 132[sp], r10
    ldsr r10, 17, 0
    ld.w 136[sp], r10
    ldsr r10, 20, 0
    $nowarning
    ld.w 0[sp], r1
    $warning
    ld.w 4[sp], r2
    ld.w 8[sp], r4
    ld.w 12[sp], r5
    ld.w 16[sp], r6
    ld.w 20[sp], r7
    ld.w 24[sp], r8
    ld.w 28[sp], r9
    ld.w 32[sp], r10
    ld.w 36[sp], r11
    ld.w 40[sp], r12
    ld.w 44[sp], r13
    ld.w 48[sp], r14
    ld.w 52[sp], r15
    ld.w 56[sp], r16
    ld.w 60[sp], r17
    ld.w 64[sp], r18
    ld.w 68[sp], r19
    ld.w 72[sp], r20
    ld.w 76[sp], r21
    ld.w 80[sp], r22
    ld.w 84[sp], r23
    ld.w 88[sp], r24
    ld.w 92[sp], r25
    ld.w 96[sp], r26
    ld.w 100[sp], r27
    ld.w 104[sp], r28
    ld.w 108[sp], r29
    ld.w 112[sp], r30
    ld.w 116[sp], r31
    addi 144, sp, sp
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
