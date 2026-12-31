;-------------------------------------------------------------------------------------------------
;    LAYER   :   KERNEL
;    FILE    :   Context.asm
;    CPU     :   RH850F1KMS-1
;    RTOS    :   MinepyonRT
;    Overview:   RealTime Kernel
;-------------------------------------------------------------------------------------------------
    .section ".text", text
    .align 2
    .public _Kernel_ArchInitFrame
    .public _Kernel_ArchStart
    .public _Kernel_ArchDisable
    .public _Kernel_ArchRestore
    .public _Kernel_ArchYield
    .public _Kernel_TickEntry

; Frame: r1, r2, r4-r31, EIPC, EIPSW, CTPC, CTPSW, CTBP.
;-------------------------------------------------------------------------------------------------
;    _Kernel_ArchInitFrame
;-------------------------------------------------------------------------------------------------
_Kernel_ArchInitFrame:
    st.w gp, 8[r6]
    st.w ep, 112[r6]
    stsr 5, r10, 0
    mov -33, r11
    and r11, r10
    st.w r10, 124[r6]
    stsr 20, r10, 0
    st.w r10, 136[r6]
    jmp [lp]

;-------------------------------------------------------------------------------------------------
;    _Kernel_ArchDisable
;-------------------------------------------------------------------------------------------------
_Kernel_ArchDisable:
    stsr 5, r10, 0                         ;    PSW
    di
    syncp
    jmp [lp]

;-------------------------------------------------------------------------------------------------
;    _Kernel_ArchRestore
;-------------------------------------------------------------------------------------------------
_Kernel_ArchRestore:
    ldsr r6, 5, 0
    syncp
    jmp [lp]

;-------------------------------------------------------------------------------------------------
;    _Kernel_ArchStart
;-------------------------------------------------------------------------------------------------
_Kernel_ArchStart:
    mov r6, sp
    br .L.restore

;-------------------------------------------------------------------------------------------------
;    _Kernel_ArchYield
;-------------------------------------------------------------------------------------------------
_Kernel_ArchYield:
    addi -144, sp, sp
    st.w r10, 32[sp]
    ; The DI scope is consumed; r6 contains its original PSW.
    st.w lp, 120[sp]
    st.w r6, 124[sp]
    mov 1, r10
    st.w r10, 140[sp]
    br .L.save

;-------------------------------------------------------------------------------------------------
;    _Kernel_TickEntry
;-------------------------------------------------------------------------------------------------
_Kernel_TickEntry:
    addi -144, sp, sp
    st.w r10, 32[sp]
    stsr 0, r10, 0
    st.w r10, 120[sp]
    stsr 1, r10, 0
    st.w r10, 124[sp]
    st.w r0, 140[sp]

.L.save:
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
    stsr 16, r10, 0
    st.w r10, 128[sp]
    stsr 17, r10, 0
    st.w r10, 132[sp]
    stsr 20, r10, 0
    st.w r10, 136[sp]
    ; The final frame word selects sleep dispatch or timer tick processing.
    mov sp, r6
    ld.w 140[sp], r10
    cmp 0, r10
    be .L.tick
    jarl32 _Kernel_Schedule, lp
    br .L.switch
.L.tick:
    jarl32 _KernelTick, lp
.L.switch:
    mov r10, sp

.L.restore:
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
