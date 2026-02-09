#include "kernel-riscv32.def"
#
#	Low level support for RISCV32
#
	.globl	doexec

	.globl	outstring
	.globl	outstringhex

	.globl	udata_shadow

	.globl	syscall_handler
	.globl	interrupt_handler
	.globl	trap_entry
	.globl	trap_restore

	.text

#
#	Unified trap entry point. Called from mtvec handler.
#	We arrive here with interrupts disabled.
#
#	FUZIX RISC-V syscall ABI:
#	t1 = syscall number
#	a0-a3 = syscall arguments
#	Returns: a0 = errno (0 on success), a1 = return value
#
trap_entry:
	# Save caller-saved registers on current stack
	addi	sp,sp,-80
	sw	ra,0(sp)
	sw	a0,4(sp)
	sw	a1,8(sp)
	sw	a2,12(sp)
	sw	a3,16(sp)
	sw	a4,20(sp)
	sw	a5,24(sp)
	sw	a6,28(sp)
	sw	a7,32(sp)
	sw	t0,36(sp)
	sw	t1,40(sp)
	sw	t2,44(sp)
	sw	t3,48(sp)
	sw	t4,52(sp)
	sw	t5,56(sp)
	sw	t6,60(sp)
	sw	gp,64(sp)
	sw	tp,68(sp)

	# Save mepc and mstatus for return (needed for nested traps)
	csrr	t0,mepc
	sw	t0,72(sp)
	csrr	t0,mstatus
	sw	t0,76(sp)

	# Set up global pointer
	.option	push
	.option norelax
	la	gp,__global_pointer$
	.option	pop

	# Load udata pointer
	lw	tp,%lo(udata_shadow)(gp)

	# Check mcause to determine trap type
	csrr	t0,mcause
	bltz	t0,handle_interrupt	# MSB set = interrupt

	# Check for environment call from U-mode (cause 8)
	li	t1,8
	beq	t0,t1,syscall_handler

	# Check for environment call from M-mode (cause 11)
	li	t1,11
	beq	t0,t1,syscall_handler

	# Other exceptions - call C handler
	csrr	a0,mepc
	csrr	a1,mcause
	csrr	a2,mtval
	call	exception
	j	trap_return

#
#	System call handler
#	Entry: t1 = syscall number, a0-a3 = arguments
#
syscall_handler:
	# Save user stack pointer
	sw	sp,U_DATA__U_SYSCALL_SP(tp)

	# Switch to kernel stack (top of udata block)
	addi	sp,tp,UBLOCK_SIZE
	addi	sp,sp,-16
	# Save for fork return path
	sw	ra,12(sp)
	sw	gp,8(sp)
	sw	tp,4(sp)

	# Store syscall number and mark in syscall
	# FUZIX RISC-V ABI: syscall number in t1, args in a0-a3
	# t1 was saved at offset 40 on the trap frame stack
	lw	t0,U_DATA__U_SYSCALL_SP(tp)
	lw	t0,40(t0)		# Recover saved t1 (syscall number)
	sb	t0,U_DATA__U_CALLNO(tp)
	li	t0,1
	sb	t0,U_DATA__U_INSYS(tp)
	sb	t0,%lo(kernel_flag)(gp)

	# Store arguments (a0-a3 from original call)
	# They were saved on the trap frame
	lw	t1,U_DATA__U_SYSCALL_SP(tp)
	lw	t0,4(t1)		# a0
	sw	t0,U_DATA__U_ARGN(tp)
	lw	t0,8(t1)		# a1
	sw	t0,U_DATA__U_ARGN1(tp)
	lw	t0,12(t1)		# a2
	sw	t0,U_DATA__U_ARGN2(tp)
	lw	t0,16(t1)		# a3
	sw	t0,U_DATA__U_ARGN3(tp)

	# Enable interrupts and call syscall handler
	call	__hard_ei
	call	unix_syscall
	call	__hard_di

	# Clear syscall flags
	sb	zero,U_DATA__U_INSYS(tp)
	sb	zero,%lo(kernel_flag)(gp)

	# Load return value
	# FUZIX RISC-V ABI: a0 = errno (0 on success), a1 = return value
	lw	a0,U_DATA__U_ERROR(tp)
	beqz	a0,syscall_success
	# Error case: a0 = errno, a1 = -1
	li	a1,-1
	j	syscall_check_signal
syscall_success:
	# Success case: a0 = 0, a1 = retval
	lw	a1,U_DATA__U_RETVAL(tp)

syscall_check_signal:
	lb	t0,U_DATA__U_CURSIG(tp)
	bnez	t0,syscall_deliver_signal

syscall_return:
	# Restore user stack
	lw	sp,U_DATA__U_SYSCALL_SP(tp)

	# Advance mepc past ecall instruction (4 bytes)
	lw	t0,72(sp)
	addi	t0,t0,4
	sw	t0,72(sp)

	# Store return values: a0 = errno, a1 = retval
	sw	a0,4(sp)	# a0 slot
	sw	a1,8(sp)	# a1 slot
	j	trap_restore

syscall_deliver_signal:
	call	deliver_signals_syscall
	j	syscall_return

#
#	Interrupt handler
#
handle_interrupt:
	# Mark in interrupt
	li	t0,1
	sb	t0,U_DATA__U_ININTERRUPT(tp)

	# Call platform interrupt handler
	call	plt_interrupt

	# Clear interrupt flag
	sb	zero,U_DATA__U_ININTERRUPT(tp)

	# Check if we should preempt (only if not in syscall)
	lb	t0,U_DATA__U_INSYS(tp)
	bnez	t0,interrupt_check_signal

	lb	t0,%lo(need_resched)(gp)
	beqz	t0,interrupt_check_signal

	# Preemption needed - mark process as ready
	lw	t0,U_DATA__U_PTAB(tp)
	li	t1,P_RUNNING
	lb	t2,P_TAB__P_STATUS_OFFSET(t0)
	bne	t1,t2,do_switchout
	li	t1,P_READY
	sb	t1,P_TAB__P_STATUS_OFFSET(t0)

do_switchout:
	call	plt_switchout

interrupt_check_signal:
	lb	t0,U_DATA__U_CURSIG(tp)
	beqz	t0,trap_return

	# Deliver pending signal
	call	deliver_signals_interrupt

trap_return:
trap_restore:
	# Restore mstatus and mepc from stack (needed for nested traps)
	lw	t0,76(sp)
	csrw	mstatus,t0
	lw	t0,72(sp)
	csrw	mepc,t0

	# Restore all saved registers
	lw	tp,68(sp)
	lw	gp,64(sp)
	lw	t6,60(sp)
	lw	t5,56(sp)
	lw	t4,52(sp)
	lw	t3,48(sp)
	lw	t2,44(sp)
	lw	t1,40(sp)
	lw	t0,36(sp)
	lw	a7,32(sp)
	lw	a6,28(sp)
	lw	a5,24(sp)
	lw	a4,20(sp)
	lw	a3,16(sp)
	lw	a2,12(sp)
	lw	a1,8(sp)
	lw	a0,4(sp)
	lw	ra,0(sp)
	addi	sp,sp,80
	mret

#
#	Legacy interrupt handler entry (for compatibility)
#
interrupt_handler:
	j	trap_entry

#
#	Execute a user program
#	a0 = entry point address
#
doexec:
	# Save entry point to mepc BEFORE calling __hard_di
	# (which clobbers a0 with its return value)
	csrw	mepc,a0

	call	__hard_di

	# Clear syscall flag
	sb	zero,U_DATA__U_INSYS(tp)

	# Load user stack pointer
	lw	sp,U_DATA__U_ISP(tp)

	# Clear all general purpose registers for security
	li	ra,0
	li	gp,0		# User will set up their own gp
	li	t0,0
	li	t1,0
	li	t2,0
	li	t3,0
	li	t4,0
	li	t5,0
	li	t6,0
	li	s0,0
	li	s1,0
	li	s2,0
	li	s3,0
	li	s4,0
	li	s5,0
	li	s6,0
	li	s7,0
	li	s8,0
	li	s9,0
	li	s10,0
	li	s11,0
	li	a1,0
	li	a2,0
	li	a3,0
	li	a4,0
	li	a5,0
	li	a6,0
	li	a7,0

	# mepc was already set at the start of doexec

	# Set MPP = M-mode and MPIE so interrupts are enabled after mret
	# mret will: MIE = MPIE, PC = mepc, privilege = MPP
	# MPP bits 12:11 = 3 (M-mode), MPIE bit 7 = 1
	# 0x1880 = MPP(3) | MPIE(1)
	li	t0,0x1880
	csrs	mstatus,t0

	# Clear a0 before returning to user
	li	a0,0

	# Return to user mode
	mret

outstring:
	mv	t1,ra		# save return address
	lb	t0,(a1)
	addi	a1,a1,1
	beq	zero,t0,outdone
	jal	outchar
	j	outstring
outdone:
	mv	ra,t1
	jr	ra

	.globl	copy_blocks
	.globl	swap_blocks
	.globl	set_cpu_type
	.globl	sys_cpu
	.globl	sys_cpu_feat
	.globl	vdso
	.globl	kernel_flag

#
#	Copy blocks of memory for flat modes. Needs optimizing
#	C prototype: void copy_blocks(void *dest, void *src, unsigned count)
#	a0 = dest, a1 = src, a2 = count (number of 512-byte blocks)
#
copy_blocks:
	li	t0,512/4
copyloop:
	lw	t1,(a1)
	sw	t1,(a0)
	addi	a0,a0,4
	addi	a1,a1,4
	addi	t0,t0,-1
	bne	t0,zero,copyloop
	addi	a2,a2,-1
	bne	a2,zero,copy_blocks
	jalr	ra

#	C prototype: void swap_blocks(void *a, void *b, unsigned count)
#	a0 = addr_a, a1 = addr_b, a2 = count (number of 512-byte blocks)
swap_blocks:
	li	t0,512/4
swappit:
	lw	t1,(a0)
	lw	t2,(a1)
	sw	t1,(a1)
	sw	t2,(a0)
	addi	a0,a0,4
	addi	a1,a1,4
	addi	t0,t0,-1
	bne	t0,zero,swappit
	addi	a2,a2,-1
	bne	a2,zero,swap_blocks
	jalr	ra

# Stuff to tackle CPU setup.
#
#	There are small differences at system level but for user level
#	it's not clear we need to care about anything for the chips we
#	are interested in (332 and 532 do have more user stuff)
#
set_cpu_type:
	jr	ra

#
#	VDSO - Virtual Dynamic Shared Object
#	Signal return trampoline - copied to user space
#
#	When a signal handler returns, it jumps here.
#	We make a sigreturn syscall to restore the original context.
#
#	Stack frame on entry (set up by kernel):
#	sp+0:  saved a0 (return value)
#	sp+4:  saved a1
#	sp+8:  saved mepc (return address)
#	... other saved state
#
	.globl	vdso
	.globl	vdso_end

vdso:
	# Syscall number for sigreturn (FUZIX ABI: t1 = syscall number)
	li	t1,119		# __NR_sigreturn
	ecall
	# Should not return, but if it does, loop forever
1:	j	1b

	.align	4
vdso_end:
	# Padding to ensure minimum size
	.word	0,0,0,0,0,0,0,0
	.word	0,0,0,0,0,0,0,0

	.data
	.align	2
udata_shadow:
	.long	0
kernel_flag:
	.byte	0
sys_cpu:
	.byte	0
sys_cpu_feat:
	.byte	0
