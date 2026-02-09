/*
 * RISC-V 32-bit low-level functions for QEMU virt
 */

#include "../../cpu-riscv32/kernel-riscv32.def"

	.text

/*
 * Disable interrupts and return previous interrupt state
 */
	.globl	__hard_di
__hard_di:
	csrrci	a0, mstatus, 0x8	/* Clear MIE, return old mstatus */
	andi	a0, a0, 0x8		/* Isolate MIE bit */
	ret

/*
 * Enable interrupts
 */
	.globl	__hard_ei
__hard_ei:
	csrsi	mstatus, 0x8		/* Set MIE bit */
	ret

/*
 * Restore interrupt state
 * a0 = previous interrupt state from __hard_di
 */
	.globl	__hard_irqrestore
__hard_irqrestore:
	beqz	a0, 1f			/* If was disabled, skip */
	csrsi	mstatus, 0x8		/* Re-enable interrupts */
1:
	ret

/*
 * Output a character for debugging
 * a0 = character to output
 */
	.globl	outchar
outchar:
	/* Wait for transmitter ready */
	li	t0, 0x10000005		/* UART LSR */
1:
	lb	t1, 0(t0)
	andi	t1, t1, 0x20		/* THRE bit */
	beqz	t1, 1b

	/* Write character */
	li	t0, 0x10000000		/* UART THR */
	sb	a0, 0(t0)
	ret

/*
 * Output a hex digit
 * a0 = value (0-15)
 */
	.globl	outhex
outhex:
	andi	a0, a0, 0xF
	li	t0, 10
	blt	a0, t0, 1f
	addi	a0, a0, 'A' - 10
	j	outchar
1:
	addi	a0, a0, '0'
	j	outchar

/*
 * Output a 32-bit hex value
 * a0 = value
 */
	.globl	outhex32
outhex32:
	addi	sp, sp, -8
	sw	ra, 0(sp)
	sw	s0, 4(sp)
	mv	s0, a0

	/* Output each nibble, MSB first */
	srli	a0, s0, 28
	call	outhex
	srli	a0, s0, 24
	call	outhex
	srli	a0, s0, 20
	call	outhex
	srli	a0, s0, 16
	call	outhex
	srli	a0, s0, 12
	call	outhex
	srli	a0, s0, 8
	call	outhex
	srli	a0, s0, 4
	call	outhex
	mv	a0, s0
	call	outhex

	lw	ra, 0(sp)
	lw	s0, 4(sp)
	addi	sp, sp, 8
	ret

/*
 * Switchout is provided by tricks.S as plt_switchout
 */

/*
 * di() - disable interrupts, return previous state
 */
	.globl	di
di:
	j	__hard_di

/*
 * ei() - enable interrupts
 */
	.globl	ei
ei:
	j	__hard_ei

/*
 * irqrestore() - restore interrupt state
 */
	.globl	irqrestore
irqrestore:
	j	__hard_irqrestore

/*
 * udata_shadow, kernel_flag, runticks are defined in lowlevel-riscv32.S
 */
