/*
 * Context switching code for QEMU virt RISC-V
 * Based on vrisc32 platform
 *
 * RISC-V calling convention: a0 = first arg, a1 = second arg, etc.
 */

#include "../../cpu-riscv32/kernel-riscv32.def"

	.text

	.globl	plt_switchout
	.globl	switchin
	.globl	dofork
	.globl	forkout

/*
 * plt_switchout - Switch out the current process
 *
 * Saves the current process state and finds another process to run.
 * When this process is switched back in, it will return from this function.
 */
plt_switchout:
	/* Save callee-saved registers on stack */
	addi	sp, sp, -52
	sw	ra, 0(sp)
	sw	s0, 4(sp)
	sw	s1, 8(sp)
	sw	s2, 12(sp)
	sw	s3, 16(sp)
	sw	s4, 20(sp)
	sw	s5, 24(sp)
	sw	s6, 28(sp)
	sw	s7, 32(sp)
	sw	s8, 36(sp)
	sw	s9, 40(sp)
	sw	s10, 44(sp)
	sw	s11, 48(sp)

	/* Disable interrupts */
	call	__hard_di

	/* Save stack pointer in udata */
	sw	sp, U_DATA__U_SP(tp)

	/* Find another process to run */
	call	getproc

	/* Switch to the new process - getproc returns ptptr in a0 */
	call	switchin

	/* Should never reach here */
	j	plt_monitor

/*
 * switchin - Switch in a new process
 *
 * a0 = pointer to process table entry (ptptr) of process to switch to
 *
 * Restores the process state and returns to where that process was
 * when it called plt_switchout.
 */
switchin:
	/* Save ptptr in s0 before __hard_di clobbers a0 */
	mv	s0, a0

	/* Disable interrupts */
	call	__hard_di

	/* Get udata pointer from process table */
	lw	s1, P_TAB__P_UDATA_OFFSET(s0)

	/* Verify udata consistency */
	lw	t0, U_DATA__U_PTAB(s1)
	bne	t0, s0, switchinfail

	/* Mark process as running */
	li	t2, P_RUNNING
	sb	t2, P_TAB__P_STATUS_OFFSET(s0)

	/* Update udata_shadow for interrupt handlers */
	.option	push
	.option	norelax
	la	t0, udata_shadow
	.option	pop
	sw	s1, 0(t0)

	/* Restore stack pointer from udata */
	lw	sp, U_DATA__U_SP(s1)

	/* Update tp to point to new udata */
	mv	tp, s1

	/* Switch page tables if needed (flat memory - just update pointer) */
	/* pagemap_switch(ptptr p, int death) - a0=p, a1=death */
	mv	a0, s0
	li	a1, 0
	call	pagemap_switch

	/* Reset runtime tick counter */
	.option	push
	.option	norelax
	la	t0, runticks
	.option	pop
	sw	zero, 0(t0)

	/* Check if we were in an interrupt */
	lb	t0, U_DATA__U_ININTERRUPT(tp)
	bnez	t0, keepoff

	/* Enable interrupts */
	call	__hard_ei

keepoff:
	/* Return 0 to indicate successful switch */
	li	a0, 0

	/* Restore callee-saved registers */
	lw	ra, 0(sp)
	lw	s0, 4(sp)
	lw	s1, 8(sp)
	lw	s2, 12(sp)
	lw	s3, 16(sp)
	lw	s4, 20(sp)
	lw	s5, 24(sp)
	lw	s6, 28(sp)
	lw	s7, 32(sp)
	lw	s8, 36(sp)
	lw	s9, 40(sp)
	lw	s10, 44(sp)
	lw	s11, 48(sp)
	addi	sp, sp, 52

	/* Return to caller */
	jr	ra

switchinfail:
	la	a0, badswitchmsg
	call	kputs
	j	plt_monitor

/*
 * dofork - Create a new process (child) from the current process (parent)
 *
 * Entry:
 *   tp = udata pointer for parent
 *   a0 = child process table entry (ptptr)
 *
 * Exit:
 *   Returns child PID to parent in a0
 *   Child will return 0 when it is eventually switched in via forkout
 */
dofork:
	/* Get child udata pointer */
	lw	t0, P_TAB__P_UDATA_OFFSET(a0)

	/* Copy parent udata to child udata */
	mv	t1, tp
	li	t2, UBLOCK_SIZE / 4

copy_udata:
	lw	t3, 0(t1)
	sw	t3, 0(t0)
	addi	t1, t1, 4
	addi	t0, t0, 4
	addi	t2, t2, -1
	bnez	t2, copy_udata

	/* Save a0 (child ptptr) and ra on stack */
	addi	sp, sp, -8
	sw	a0, 4(sp)
	sw	ra, 0(sp)

	/* Call makeproc to set up child's udata */
	/* makeproc(ptptr p, u_data *u) - a0=ptptr, a1=udata */
	/* a0 already has child ptptr */
	lw	a1, P_TAB__P_UDATA_OFFSET(a0)	/* a1 = child udata */
	call	makeproc

	/* Restore a0 (child ptptr) and ra */
	lw	a0, 4(sp)
	lw	ra, 0(sp)
	addi	sp, sp, 8

	/* Build child's kernel stack frame */
	lw	a2, P_TAB__P_UDATA_OFFSET(a0)
	addi	t0, a2, UBLOCK_SIZE
	addi	t1, tp, UBLOCK_SIZE

	/*
	 * Build fork return frame for child
	 * Frame layout (at child_udata+UBLOCK_SIZE-16):
	 *   -12 from top: saved tp (CHILD's udata pointer)
	 *   -8  from top: saved gp
	 *   -4  from top: saved ra (unused by forkout)
	 */
	lw	t2, -4(t1)		/* ra from parent (unused) */
	sw	t2, -4(t0)
	lw	t2, -8(t1)		/* gp (kernel gp, same for all) */
	sw	t2, -8(t0)
	sw	a2, -12(t0)		/* tp = CHILD's udata pointer */

	/* Calculate child's stack pointer */
	addi	t0, t0, -68		/* Room for switchin frame + fork frame */

	/* Set child's return address to forkout in switchin's ra slot */
	la	t2, forkout
	sw	t2, 0(t0)		/* ra = forkout */
	sw	zero, 4(t0)		/* s0 */
	sw	zero, 8(t0)		/* s1 */
	sw	zero, 12(t0)		/* s2 */
	sw	zero, 16(t0)		/* s3 */
	sw	zero, 20(t0)		/* s4 */
	sw	zero, 24(t0)		/* s5 */
	sw	zero, 28(t0)		/* s6 */
	sw	zero, 32(t0)		/* s7 */
	sw	zero, 36(t0)		/* s8 */
	sw	zero, 40(t0)		/* s9 */
	sw	zero, 44(t0)		/* s10 */
	sw	zero, 48(t0)		/* s11 */

	/* Save child's stack pointer in its udata */
	sw	t0, U_DATA__U_SP(a2)

	/* Clear runtime ticks */
	.option	push
	.option	norelax
	la	t0, runticks
	.option	pop
	sw	zero, 0(t0)

	/* Return child's PID to parent */
	lhu	a0, P_TAB__P_PID_OFFSET(a0)
	jr	ra

/*
 * forkout - Child process entry point after fork
 *
 * The child process starts executing here when it is first switched in.
 * We need to return to user mode as if fork() returned 0.
 *
 * Stack layout (after switchin's addi sp,sp,52):
 *   sp+4:  saved tp
 *   sp+8:  saved gp
 *   sp+12: saved ra (unused, we go through trap_restore)
 */
forkout:
	/* Restore fork frame from stack */
	lw	tp, 4(sp)
	lw	gp, 8(sp)
	addi	sp, sp, 16

	/* Clear kernel flag */
	.option	push
	.option	norelax
	la	t0, kernel_flag
	.option	pop
	sb	zero, 0(t0)

	/* Clear insys flag */
	sb	zero, U_DATA__U_INSYS(tp)

	/* Restore user stack pointer from saved syscall SP */
	/* This points to the trap frame with saved registers */
	lw	sp, U_DATA__U_SYSCALL_SP(tp)

	/* Advance mepc past ecall instruction (like syscall_return does) */
	lw	t0, 72(sp)
	addi	t0, t0, 4
	sw	t0, 72(sp)

	/* Set return values for child: a0=0 (no error), a1=0 (fork retval) */
	sw	zero, 4(sp)		/* a0 = 0 */
	sw	zero, 8(sp)		/* a1 = 0 (child's fork return value) */

	/* Jump to trap_restore to properly return to user mode */
	/* This restores all registers and does mret */
	j	trap_restore

	.data

badswitchmsg:
	.asciz	"_switchin: FAIL\r\n"

	.align	2
