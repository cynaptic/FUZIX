/*
 * RISC-V hardware abstraction for QEMU virt platform
 * PLIC (Platform-Level Interrupt Controller)
 * CLINT (Core Local Interruptor)
 */

#ifndef _RISCV_HW_H
#define _RISCV_HW_H

#include <stdint.h>
#include "config.h"

/*
 * CSR (Control and Status Register) access macros
 */
#define read_csr(reg) ({ \
	unsigned long __val; \
	asm volatile ("csrr %0, " #reg : "=r"(__val)); \
	__val; \
})

#define write_csr(reg, val) ({ \
	asm volatile ("csrw " #reg ", %0" :: "rK"(val)); \
})

#define set_csr(reg, bit) ({ \
	asm volatile ("csrs " #reg ", %0" :: "rK"(bit)); \
})

#define clear_csr(reg, bit) ({ \
	asm volatile ("csrc " #reg ", %0" :: "rK"(bit)); \
})

/*
 * Machine mode CSR bits
 */
#define MSTATUS_MIE	(1 << 3)	/* Machine Interrupt Enable */
#define MSTATUS_MPIE	(1 << 7)	/* Machine Previous Interrupt Enable */
#define MSTATUS_MPP	(3 << 11)	/* Machine Previous Privilege */

#define MIE_MSIE	(1 << 3)	/* Machine Software Interrupt Enable */
#define MIE_MTIE	(1 << 7)	/* Machine Timer Interrupt Enable */
#define MIE_MEIE	(1 << 11)	/* Machine External Interrupt Enable */

#define MIP_MSIP	(1 << 3)	/* Machine Software Interrupt Pending */
#define MIP_MTIP	(1 << 7)	/* Machine Timer Interrupt Pending */
#define MIP_MEIP	(1 << 11)	/* Machine External Interrupt Pending */

/*
 * PLIC (Platform-Level Interrupt Controller)
 *
 * Memory map:
 *   0x0C000000: Priority registers (1 word per interrupt)
 *   0x0C001000: Pending bits
 *   0x0C002000: Enable bits for context 0 (M-mode hart 0)
 *   0x0C200000: Priority threshold for context 0
 *   0x0C200004: Claim/complete for context 0
 */
#define PLIC_BASE		QEMU_VIRT_PLIC
#define PLIC_PRIORITY(n)	(PLIC_BASE + 4 * (n))
#define PLIC_PENDING		(PLIC_BASE + 0x1000)
#define PLIC_MENABLE(hart)	(PLIC_BASE + 0x2000 + 0x80 * (hart))
#define PLIC_MTHRESHOLD(hart)	(PLIC_BASE + 0x200000 + 0x1000 * (hart))
#define PLIC_MCLAIM(hart)	(PLIC_BASE + 0x200004 + 0x1000 * (hart))

#define PLIC_MAX_IRQ		53	/* QEMU virt has IRQs 1-53 */

static inline void plic_set_priority(uint32_t irq, uint32_t priority)
{
	*(volatile uint32_t *)PLIC_PRIORITY(irq) = priority;
}

static inline void plic_enable_irq(uint32_t hart, uint32_t irq)
{
	volatile uint32_t *en = (volatile uint32_t *)PLIC_MENABLE(hart);
	en[irq / 32] |= (1 << (irq % 32));
}

static inline void plic_disable_irq(uint32_t hart, uint32_t irq)
{
	volatile uint32_t *en = (volatile uint32_t *)PLIC_MENABLE(hart);
	en[irq / 32] &= ~(1 << (irq % 32));
}

static inline void plic_set_threshold(uint32_t hart, uint32_t threshold)
{
	*(volatile uint32_t *)PLIC_MTHRESHOLD(hart) = threshold;
}

static inline uint32_t plic_claim(uint32_t hart)
{
	return *(volatile uint32_t *)PLIC_MCLAIM(hart);
}

static inline void plic_complete(uint32_t hart, uint32_t irq)
{
	*(volatile uint32_t *)PLIC_MCLAIM(hart) = irq;
}

/*
 * CLINT (Core Local Interruptor)
 *
 * Memory map:
 *   0x02000000: MSIP registers (1 word per hart)
 *   0x02004000: MTIMECMP registers (1 double-word per hart)
 *   0x0200BFF8: MTIME register (single shared 64-bit value)
 */
#define CLINT_BASE		QEMU_VIRT_CLINT
#define CLINT_MSIP(hart)	(CLINT_BASE + 4 * (hart))
#define CLINT_MTIMECMP(hart)	(CLINT_BASE + 0x4000 + 8 * (hart))
#define CLINT_MTIME		(CLINT_BASE + 0xBFF8)

/* QEMU virt timer runs at 10MHz */
#define CLINT_TIMEBASE_FREQ	10000000

static inline uint64_t clint_get_mtime(void)
{
	volatile uint32_t *mtime = (volatile uint32_t *)CLINT_MTIME;
	uint32_t lo, hi;

	/* Read high, low, high again to handle wrap */
	do {
		hi = mtime[1];
		lo = mtime[0];
	} while (hi != mtime[1]);

	return ((uint64_t)hi << 32) | lo;
}

static inline void clint_set_mtimecmp(uint32_t hart, uint64_t val)
{
	volatile uint32_t *mtimecmp = (volatile uint32_t *)CLINT_MTIMECMP(hart);

	/* Write high word first (with max value to avoid spurious interrupt) */
	mtimecmp[1] = 0xFFFFFFFF;
	mtimecmp[0] = (uint32_t)val;
	mtimecmp[1] = (uint32_t)(val >> 32);
}

/*
 * Set timer to fire after 'ticks' timer counts
 */
static inline void clint_set_timer(uint32_t hart, uint64_t ticks)
{
	uint64_t now = clint_get_mtime();
	clint_set_mtimecmp(hart, now + ticks);
}

/*
 * Interval for timer tick (TICKSPERSEC Hz)
 */
#define TIMER_INTERVAL	(CLINT_TIMEBASE_FREQ / TICKSPERSEC)

/*
 * Initialize hardware
 */
void riscv_hw_init(void);
void plic_init(void);
void clint_init(void);

#endif /* _RISCV_HW_H */
