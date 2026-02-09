/*
 * crt0 for FUZIX RISC-V 32-bit
 *
 * Entry point for user programs. Sets up argc, argv, environ
 * and calls main(). On return, calls exit().
 */

	.globl	_start
	.globl	__argv
	.globl	environ

	.data

environ:
	.word	0

	.text

	.align	2
_start:
	/* Stack layout from kernel:
	 *   sp+0:  argc
	 *   sp+4:  argv[0]
	 *   sp+8:  argv[1]
	 *   ...
	 *   NULL
	 *   envp[0]
	 *   ...
	 *   NULL
	 */

	/* Initialize stdio */
	call	__stdio_init_vars

	/* Get argc from stack */
	lw	a0, 0(sp)		/* argc */

	/* Get argv pointer from stack */
	lw	a1, 4(sp)		/* argv (kernel puts pointer here) */
	la	t0, __argv
	sw	a1, 0(t0)

	/* envp is at sp+8 */
	addi	t1, sp, 8		/* envp */
	la	t0, environ
	sw	t1, 0(t0)

	/* a0 = argc, a1 = argv already set */
	call	main

	/* Exit with return value from main */
	call	exit

	/* Should not return, but just in case */
1:	j	1b
