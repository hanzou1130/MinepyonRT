# RTOS850 kernel

This is a small, shared-address-space scheduler, not a QNX implementation.
It does not provide QNX APIs, processes, memory protection or message passing.

- Threads are registered before `KernelStart`; up to four threads have 2 KiB
  stacks each, plus a separate idle thread.
- Separate static thread control blocks are managed in a circular queue; no
  dynamic memory allocation is required.
- Lower numerical priorities run first. Ready threads at the same priority are
  rotated by the OSTM0 tick. A higher-priority thread waking on a tick preempts
  lower-priority threads.
- `KernelSleep` is callable only from a running thread with interrupts enabled.
  Its argument is 1 through `0x7fffffff` ticks; wakeup is tick-aligned.
- Returning from a thread terminates it. The idle thread runs when no user thread is
  ready. Threads must not call `Kernel_Init` or `Kernel_Create` after startup.
- The timer uses OSTM0 and interrupt channel 84. Its 1 ms setting assumes
  CPUCLK_L is 60 MHz, as in the reference OSTM driver. Verify this clock and
  interrupt timing on the target. Register access and interrupt acknowledgement
  are implemented by `src/MCAL/OSTM.c`; the kernel supplies the compare value.
- The context switch is for integer code. Floating-point thread code, nested
  interrupts and thread stack overflow detection are not supported. Other
  interrupt handlers are not integrated with this scheduler.

The LCD demo gives the display thread higher priority than two same-priority
counter threads. The displayed hexadecimal counters should both increase as the
counter threads take turns. The display thread sleeps between updates.

The scheduler selection has host-side tests in `tests/kernel_scheduler_test.c`.
The OSTM register sequence and timeout paths have simulated-register tests in
`tests/ostm_test.c`. These tests do not exercise RH850 context switching,
actual timer hardware or the LCD.
