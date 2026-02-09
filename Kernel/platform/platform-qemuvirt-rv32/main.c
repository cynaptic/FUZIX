/*
 * FUZIX platform code for QEMU virt RISC-V 32-bit
 */

#include <kernel.h>
#include <timer.h>
#include <kdata.h>
#include <printf.h>
#include <devtty.h>

#include "config.h"
#include "riscv_hw.h"

/* External symbols from linker script */
extern uint8_t __bss_start, __bss_end, _end;
extern uint8_t _heap_start;

/* External symbols from cpu code */
extern void trap_entry(void);
extern uint32_t udata_shadow;

/* DTB pointer from boot (saved in crt0.S) */
uint32_t dtb_ptr;

/* Live udata and kernel stack */
u_block udata_block[PTABSIZE];

/* IRQ stack for interrupt handling */
uint16_t irqstack[256];

/* Scheduling flag */
uint8_t need_resched;

/* RAM top address */
uaddr_t ramtop;

/*
 * Direct UART debug output - bypasses kputs for debugging
 */
void raw_putc(char c)
{
	volatile uint8_t *uart = (volatile uint8_t *)0x10000000;
	while (!(uart[5] & 0x20))
		;
	uart[0] = c;
}

void raw_puts(const char *s)
{
	while (*s) {
		if (*s == '\n')
			raw_putc('\r');
		raw_putc(*s++);
	}
}

/*
 * Platform idle - called when no process is runnable
 */
void plt_idle(void)
{
	irqflags_t irq = di();
	tty_poll();
	irqrestore(irq);

	/* Wait for interrupt */
	asm volatile ("wfi");
}

/*
 * Initialize memory management
 */
void map_init(void)
{
	/* Nothing to do for flat memory model */
}

/*
 * Parse platform-specific kernel parameters
 */
uint_fast8_t plt_param(char *p)
{
	used(p);
	return 0;
}

/*
 * Discard initialization code/data
 * Opens tty1 as stdin/stdout/stderr for init when using shell as /init
 */
void plt_discard(void)
{
#ifdef CONFIG_INIT_OPEN_TTY
	uint8_t oft;

	/* Open tty device (major 2, minor 1) */
	if (d_open(TTYDEV, 0) != 0) {
		kprintf("Warning: could not open tty for init\n");
		return;
	}

	/* Allocate file table entry */
	oft = oft_alloc();
	if (oft == 0xFF) {
		kprintf("Warning: no file table entry for init\n");
		return;
	}

	/* Set up fd 0 */
	of_tab[oft].o_inode = NULL;  /* No inode for raw device access */
	of_tab[oft].o_access = O_RDWR;
	of_tab[oft].o_refs = 3;  /* fd 0, 1, 2 */
	udata.u_files[0] = oft;
	udata.u_files[1] = oft;
	udata.u_files[2] = oft;
#endif
}

/*
 * Program exception vectors - not used on RISC-V
 * (we use mtvec CSR instead)
 */
void program_vectors(uint16_t *pptr)
{
	used(pptr);
}

/*
 * Initialize PLIC
 */
void plic_init(void)
{
	int i;

	/* Set all priorities to 0 (disabled) */
	for (i = 1; i <= PLIC_MAX_IRQ; i++) {
		plic_set_priority(i, 0);
	}

	/* Set priority threshold to 0 (accept all priorities > 0) */
	plic_set_threshold(0, 0);

	/* Enable UART interrupt */
	plic_set_priority(QEMU_VIRT_UART0_IRQ, 1);
	plic_enable_irq(0, QEMU_VIRT_UART0_IRQ);
}

/*
 * Initialize CLINT timer
 */
void clint_init(void)
{
	/* Set up first timer interrupt */
	clint_set_timer(0, TIMER_INTERVAL);

	/* Enable timer interrupt in mie */
	set_csr(mie, MIE_MTIE);
}

/*
 * Set up the trap vector
 */
static void setup_trap_vector(void)
{
	/* Set mtvec to our trap handler (direct mode) */
	write_csr(mtvec, (unsigned long)trap_entry);

	/* Enable external interrupts in mie */
	set_csr(mie, MIE_MEIE);
}

/*
 * Initialize hardware - called early in boot
 */
void riscv_hw_init(void)
{
	plic_init();
	clint_init();
	setup_trap_vector();
}

/*
 * FDT (Flattened Device Tree) parsing for memory detection
 */

#define FDT_MAGIC	0xd00dfeed
#define FDT_BEGIN_NODE	0x00000001
#define FDT_END_NODE	0x00000002
#define FDT_PROP	0x00000003
#define FDT_NOP		0x00000004
#define FDT_END		0x00000009

/* Read big-endian 32-bit value */
static inline uint32_t fdt32_to_cpu(uint32_t x)
{
	return ((x & 0xFF) << 24) | ((x & 0xFF00) << 8) |
	       ((x & 0xFF0000) >> 8) | ((x & 0xFF000000) >> 24);
}

/* Simple string compare */
static int fdt_strcmp(const char *a, const char *b)
{
	while (*a && *b && *a == *b) {
		a++;
		b++;
	}
	return *a - *b;
}

/*
 * Parse FDT to find memory size
 * Returns memory size in bytes, or 0 if parsing fails
 *
 * Note: QEMU virt uses #address-cells = <2> and #size-cells = <2>
 * So memory reg = <addr_hi addr_lo size_hi size_lo>
 */
static uint32_t fdt_get_memory_size(uint32_t dtb_addr)
{
	uint32_t *fdt = (uint32_t *)dtb_addr;
	uint32_t magic, totalsize, off_struct, off_strings;
	uint32_t *p;
	const char *strings;
	int in_memory = 0;

	if (dtb_addr == 0)
		return 0;

	/* Check magic */
	magic = fdt32_to_cpu(fdt[0]);
	if (magic != FDT_MAGIC)
		return 0;

	totalsize = fdt32_to_cpu(fdt[1]);
	off_struct = fdt32_to_cpu(fdt[2]);
	off_strings = fdt32_to_cpu(fdt[3]);

	strings = (const char *)((uint8_t *)fdt + off_strings);
	p = (uint32_t *)((uint8_t *)fdt + off_struct);

	/* Walk the structure block looking for memory node */
	while ((uint8_t *)p < (uint8_t *)fdt + totalsize) {
		uint32_t tag = fdt32_to_cpu(*p++);

		switch (tag) {
		case FDT_BEGIN_NODE: {
			const char *name = (const char *)p;
			/* Skip name and align to 4 bytes */
			while (*((char *)p))
				p = (uint32_t *)((char *)p + 1);
			p = (uint32_t *)(((uintptr_t)p + 4) & ~3);
			/* Check if this is the memory node */
			if (fdt_strcmp(name, "memory") == 0 ||
			    (name[0] == 'm' && name[1] == 'e' && name[2] == 'm' &&
			     name[3] == 'o' && name[4] == 'r' && name[5] == 'y' &&
			     name[6] == '@'))
				in_memory = 1;
			break;
		}
		case FDT_END_NODE:
			in_memory = 0;
			break;
		case FDT_PROP: {
			uint32_t len = fdt32_to_cpu(*p++);
			uint32_t nameoff = fdt32_to_cpu(*p++);
			const char *propname = strings + nameoff;

			/* Check for "reg" property in memory node */
			if (in_memory && fdt_strcmp(propname, "reg") == 0) {
				/*
				 * QEMU virt layout: #address-cells=2, #size-cells=2
				 * reg = <addr_hi addr_lo size_hi size_lo>
				 *       p[0]     p[1]     p[2]    p[3]
				 */
				if (len >= 16) {
					uint32_t size = fdt32_to_cpu(p[3]);
					return size;
				}
			}
			/* Skip property value and align */
			p = (uint32_t *)((uint8_t *)p + ((len + 3) & ~3));
			break;
		}
		case FDT_NOP:
			break;
		case FDT_END:
			return 0;
		default:
			return 0;
		}
	}
	return 0;
}

/*
 * Initialize page/memory allocator
 */
void pagemap_init(void)
{
	extern uint8_t _end;
	uaddr_t heap_start = (uaddr_t)&_end;
	uaddr_t ram_end;
	usize_t mem_size;
	uint32_t total_ram;

	/* Align to page boundary */
	heap_start = (heap_start + 4095) & ~4095UL;

	/* Try to get memory size from DTB */
	total_ram = fdt_get_memory_size(dtb_ptr);
	if (total_ram == 0) {
		/* Fallback: assume 128MB (QEMU virt default) */
		total_ram = 128 * 1024 * 1024;
		kprintf("FUZIX: DTB parse failed, assuming 128MB RAM\n");
	}

	/* Calculate RAM end address */
	ram_end = QEMU_VIRT_RAM_BASE + total_ram;

	/* Reserve some space at top for safety */
	ram_end -= 4096;

	mem_size = ram_end - heap_start;

	/* Set system memory info (in KB) */
	/* Note: ramsize is uint16_t, max 65535 KB (~64 MB) */
	if (total_ram / 1024 > 65535)
		ramsize = 65535;
	else
		ramsize = total_ram / 1024;
	procmem = mem_size / 1024;
	if (procmem > 65535)
		procmem = 65535;

	kprintf("FUZIX: %uKiB RAM detected, heap %p - %p\n",
		(unsigned)(total_ram / 1024), (void *)heap_start, (void *)ram_end);

	/* Add free memory to allocator */
	kmemaddblk((void *)heap_start, mem_size);
}

/*
 * Memory zeroing helper
 */
void memzero(void *p, usize_t len)
{
	memset(p, 0, len);
}

/*
 * Install VDSO in user space
 * Note: Only 0x20 (32) bytes reserved at codebase for VDSO
 */
void install_vdso(void)
{
	extern uint8_t vdso[];
	/* Copy VDSO to user code base - only 32 bytes reserved! */
	memcpy((void *)udata.u_codebase, &vdso, 0x20);
}

/*
 * Set up per-process udata pointer
 */
uint_fast8_t plt_udata_set(ptptr p)
{
	p->p_udata = &udata_block[p - ptab].u_d;
	return 0;
}

/*
 * Deliver signals from syscall context
 */
void deliver_signals_syscall(void)
{
	/* Simple signal delivery - just call chksigs */
	chksigs();
}

/*
 * Deliver signals from interrupt context
 */
void deliver_signals_interrupt(void)
{
	/* Signal delivery from interrupt - deferred to syscall return */
	chksigs();
}

/*
 * Exception handler - called from trap_entry for non-interrupt traps
 */
void exception(uint32_t mepc, uint32_t mcause, uint32_t mvalue)
{
	ptptr proc = udata.u_ptab;
	static const uint8_t sigtable[] = {
		SIGBUS,		/* 0: Instruction address misaligned */
		SIGSEGV,	/* 1: Instruction access fault */
		SIGILL,		/* 2: Illegal instruction */
		SIGTRAP,	/* 3: Breakpoint */
		SIGBUS,		/* 4: Load address misaligned */
		SIGSEGV,	/* 5: Load access fault */
		SIGBUS,		/* 6: Store/AMO address misaligned */
		SIGSEGV,	/* 7: Store/AMO access fault */
		0,		/* 8: Environment call from U-mode */
		0,		/* 9: Environment call from S-mode */
		0,		/* 10: Reserved */
		0,		/* 11: Environment call from M-mode */
		SIGSEGV,	/* 12: Instruction page fault */
		SIGSEGV,	/* 13: Load page fault */
		0,		/* 14: Reserved */
		SIGSEGV,	/* 15: Store/AMO page fault */
	};
	uint8_t sig;

	/* Handle interrupts (should not reach here) */
	if (mcause & 0x80000000) {
		plt_interrupt();
		return;
	}

	/* Determine signal from cause */
	if (mcause < 16)
		sig = sigtable[mcause];
	else
		sig = SIGILL;

	/* Check if in kernel mode */
	extern uint8_t kernel_flag;
	if (kernel_flag) {
		kprintf("Kernel trap: mepc=0x%lx mcause=%d mtval=0x%lx\n",
			(unsigned long)mepc, mcause, (unsigned long)mvalue);
		panic("ktrap");
	}

	/* DEBUG: print user exception info */
	kprintf("User trap: mepc=0x%lx mcause=%d mtval=0x%lx\n",
		(unsigned long)mepc, mcause, (unsigned long)mvalue);
	kprintf("  codebase=0x%lx database=0x%lx\n",
		(unsigned long)udata.u_codebase, (unsigned long)udata.u_database);
	/* Show instruction at fault location */
	if (mepc >= udata.u_codebase && mepc < udata.u_codebase + 0x10000) {
		uint32_t insn = *(uint32_t *)mepc;
		kprintf("  insn at mepc: %lx (opcode=%lx)\n",
			(unsigned long)insn, (unsigned long)(insn & 0x7F));
	}

	/* Signal the process */
	if (sig) {
		ssig(proc, sig);
		/* For fatal signals like SIGSEGV, terminate the process immediately
		   to avoid infinite exception loop (mepc would stay at faulting addr) */
		if (sig == SIGSEGV || sig == SIGBUS || sig == SIGILL) {
			doexit(sig << 8);
			/* doexit doesn't return */
		}
		chksigs();
	}
}

/*
 * Handle timer interrupt
 */
static void handle_timer(void)
{
	/* Set up next timer interrupt */
	clint_set_timer(0, TIMER_INTERVAL);

	/* Clear pending timer interrupt */
	clear_csr(mip, MIP_MTIP);

	/* Call FUZIX timer handler */
	timer_interrupt();
}

/*
 * Handle external interrupt (via PLIC)
 */
static void external_interrupt(void)
{
	uint32_t irq;

	/* Claim the interrupt */
	irq = plic_claim(0);
	if (irq == 0)
		return;

	/* Handle the interrupt based on source */
	switch (irq) {
	case QEMU_VIRT_UART0_IRQ:
		tty_interrupt();
		break;
	default:
		kprintf("Unknown IRQ %d\n", irq);
		break;
	}

	/* Complete the interrupt */
	plic_complete(0, irq);
}

/*
 * Platform interrupt handler - called from trap_entry
 */
void plt_interrupt(void)
{
	uint32_t mcause = read_csr(mcause);
	uint32_t cause = mcause & 0x7FFFFFFF;

	switch (cause) {
	case 7:		/* Machine timer interrupt */
		handle_timer();
		break;
	case 11:	/* Machine external interrupt */
		external_interrupt();
		break;
	case 3:		/* Machine software interrupt */
		/* Clear software interrupt */
		*(volatile uint32_t *)CLINT_MSIP(0) = 0;
		break;
	default:
		kprintf("Unknown interrupt cause %d\n", cause);
		break;
	}
}

/*
 * Enter monitor (for debugging)
 */
void plt_monitor(void)
{
	kputs("System halted.\n");
	for (;;) {
		asm volatile ("wfi");
	}
}

/*
 * Platform relocation for RISC-V 32-bit a.out binaries
 *
 * The relocation format from riscv32toaout:
 * - Relocation table follows data section at offset a_data
 * - Each entry is a 4-byte little-endian offset into b0 buffer
 * - b0 buffer is loaded directly at codebase (file offset 0x20 -> codebase)
 * - At that offset, add the load base address to the upper 20 bits
 *   (these are lui instructions or similar)
 *
 * Memory layout after kernel load:
 * - codebase: b0[0] = synthetic header (0x20 bytes)
 * - codebase + 0x20: b0[0x20] = actual code starts
 * - Relocation offset X means b0[X] which is at codebase + X
 */
/* Scan for auipc instructions in text segment (for debugging) */
static void scan_auipc(uint32_t codebase, uint32_t text_size, uint32_t database)
{
	uint32_t *p = (uint32_t *)(codebase + 0x20); /* Skip VDSO area */
	uint32_t *end = (uint32_t *)(codebase + text_size);
	int count = 0;

	while (p < end && count < 5) {
		uint32_t insn = *p;
		if ((insn & 0x7F) == 0x17) { /* auipc opcode */
			/* Extract rd (bits 11:7) and imm20 (bits 31:12) */
			uint32_t rd = (insn >> 7) & 0x1F;
			int32_t imm20 = (int32_t)(insn & 0xFFFFF000);
			uint32_t pc = (uint32_t)p;
			uint32_t computed = pc + imm20;
			/* Look at the next instruction for addi lower bits */
			uint32_t next_insn = *(p + 1);
			int32_t imm12 = 0;
			if ((next_insn & 0x7F) == 0x13 && /* addi opcode */
			    ((next_insn >> 15) & 0x1F) == rd) { /* same rd */
				imm12 = (int32_t)next_insn >> 20; /* sign-extended */
			}
			uint32_t final = computed + imm12;
			kprintf("  auipc+addi at %lx: rd=x%d -> %lx (db+%lx)\n",
				(unsigned long)pc, rd, (unsigned long)final,
				(unsigned long)(final >= database ? final - database : 0));
			count++;
		}
		p++;
	}
}

unsigned plt_relocate(struct exec *bf)
{
	uint32_t n = bf->a_trsize;
	uint8_t *rp;
	uint32_t offset;
	uint32_t *target;
	uint32_t base;
	uint32_t val, oldval;
	int count = 0;

	if (n == 0)
		return 0;

	kputs("plt_reloc: enter\n");

	/* Relocation table is appended after the data segment */
	rp = (uint8_t *)udata.u_database + bf->a_data;

	/* Base address for relocation.
	 *
	 * riscv32toaout rebases all addresses by -0x1000 (from ELF base
	 * 0x1020 down to effective base 0x0020, which accounts for the
	 * 0x20-byte synthetic stub). So at load time we just add codebase
	 * to get the correct runtime address.
	 *
	 * This works because database == codebase + a_text (contiguous
	 * layout), so a single base works for both code and data pointers.
	 */
	base = (uint32_t)udata.u_codebase;

	while (n >= 4) {
		offset = rp[0] | (rp[1] << 8) | (rp[2] << 16) | (rp[3] << 24);
		rp += 4;
		n -= 4;

		/* Skip relocations in the synthetic stub area */
		if (offset < 0x20)
			continue;

		/* Compute target address in memory */
		if (offset < bf->a_text)
			target = (uint32_t *)((uint8_t *)udata.u_codebase + offset);
		else
			target = (uint32_t *)((uint8_t *)udata.u_database + (offset - bf->a_text));

		oldval = *target;

		if (offset < bf->a_text && (oldval & 0x7F) == 0x37) {
			/* lui instruction: base is 4K-aligned so adding to the
			 * whole word only affects bits 31:12 (the immediate) */
			val = oldval + (base & 0xFFFFF000);
		} else if (offset < bf->a_text && (oldval & 0x7F) == 0x17) {
			/* auipc: PC-relative, skip */
			continue;
		} else {
			/* Embedded data in .rodata (switch jump tables, function
			 * pointers) or data section pointers: add full base */
			val = oldval + base;
		}

		*target = val;
		count++;
	}

	kputs("plt_reloc: done\n");

	/* fence.i - flush instruction cache */
	asm volatile (".word 0x0000100F" ::: "memory");

	return 0;
}

/*
 * Platform reboot
 */
void plt_reboot(void)
{
	di();
	kputs("Rebooting...\n");

	/* QEMU virt doesn't have a standard reset mechanism */
	/* Just hang for now */
	for (;;) {
		asm volatile ("wfi");
	}
}

/*
 * Early hardware initialization
 */
void init_early(void)
{
	/* Initialize UART for early console output */
	tty_init_port();
}

/*
 * Hardware initialization
 */
void init_hardware(void)
{
	/* Initialize RISC-V hardware (PLIC, CLINT, trap vector) */
	riscv_hw_init();

	/* Store initial udata pointer */
	udata_shadow = (uint32_t)&udata_block[0].u_d;
}
