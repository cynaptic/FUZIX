/*
 * FUZIX startup code for QEMU virt RISC-V 32-bit
 *
 * Entry point for the kernel. Sets up stack, clears BSS,
 * and jumps to C initialization code.
 */

#include "../../cpu-riscv32/kernel-riscv32.def"

	.section .text.init
	.globl	_start
	.globl	udata_block

_start:
	/*
	 * Disable interrupts
	 */
	csrci	mstatus, 0x8	/* Clear MIE bit */

	/*
	 * Set up global pointer for linker relaxation
	 */
	.option	push
	.option	norelax
	la	gp, __global_pointer$
	.option	pop

	/*
	 * Set up trap vector (direct mode)
	 * Will be properly set in init_hardware
	 */
	la	t0, trap_entry
	csrw	mtvec, t0

	/*
	 * Save DTB pointer from a1 before clearing BSS
	 * QEMU passes: a0 = hartid, a1 = DTB address
	 */
	mv	s0, a1		/* Save DTB pointer in s0 temporarily */

	/*
	 * Clear BSS section
	 */
	la	t0, __bss_start
	la	t1, __bss_end
1:
	bge	t0, t1, 2f
	sw	zero, 0(t0)
	addi	t0, t0, 4
	j	1b
2:

	/*
	 * Store DTB pointer to global variable (after BSS is cleared)
	 */
	la	t0, dtb_ptr
	sw	s0, 0(t0)

	/*
	 * Set up initial thread pointer (tp) to point to udata
	 * tp register is used as udata pointer in FUZIX RISC-V port
	 */
	la	tp, udata_block

	/*
	 * Set up initial stack pointer
	 * Stack grows downward from top of udata block
	 */
	addi	sp, tp, UBLOCK_SIZE
	addi	sp, sp, -16	/* Leave some space for alignment */

	/*
	 * Clear all other registers for clean state
	 */
	li	ra, 0
	li	t0, 0
	li	t1, 0
	li	t2, 0
	li	t3, 0
	li	t4, 0
	li	t5, 0
	li	t6, 0
	li	s0, 0
	li	s1, 0
	li	s2, 0
	li	s3, 0
	li	s4, 0
	li	s5, 0
	li	s6, 0
	li	s7, 0
	li	s8, 0
	li	s9, 0
	li	s10, 0
	li	s11, 0
	li	a0, 0
	li	a1, 0
	li	a2, 0
	li	a3, 0
	li	a4, 0
	li	a5, 0
	li	a6, 0
	li	a7, 0

	/*
	 * Call early initialization (sets up UART for console)
	 */
	call	init_early

	/*
	 * Call hardware initialization
	 */
	call	init_hardware

	/*
	 * Call FUZIX main
	 * This function never returns
	 */
	call	fuzix_main

	/*
	 * If fuzix_main returns (shouldn't happen), halt
	 */
halt:
	wfi
	j	halt

/*
 * Trap entry wrapper
 * This is referenced by crt0 before the real trap_entry is set up
 */
	.weak	trap_entry
trap_entry:
	j	trap_entry

/*
 * plt_monitor is defined in main.c
 */
