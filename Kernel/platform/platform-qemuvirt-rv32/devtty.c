/*
 * TTY device driver for QEMU virt RISC-V
 * Uses NS16550 compatible UART at 0x10000000
 */

#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <stdbool.h>
#include <devtty.h>
#include <tty.h>

#include "config.h"

/*
 * NS16550 UART register offsets
 */
#define UART_RBR	0x00	/* Receive Buffer Register (read) */
#define UART_THR	0x00	/* Transmit Holding Register (write) */
#define UART_IER	0x01	/* Interrupt Enable Register */
#define UART_IIR	0x02	/* Interrupt Identification Register (read) */
#define UART_FCR	0x02	/* FIFO Control Register (write) */
#define UART_LCR	0x03	/* Line Control Register */
#define UART_MCR	0x04	/* Modem Control Register */
#define UART_LSR	0x05	/* Line Status Register */
#define UART_MSR	0x06	/* Modem Status Register */
#define UART_SCR	0x07	/* Scratch Register */
#define UART_DLL	0x00	/* Divisor Latch Low (when DLAB=1) */
#define UART_DLH	0x01	/* Divisor Latch High (when DLAB=1) */

/* Line Status Register bits */
#define UART_LSR_DR	0x01	/* Data Ready */
#define UART_LSR_OE	0x02	/* Overrun Error */
#define UART_LSR_PE	0x04	/* Parity Error */
#define UART_LSR_FE	0x08	/* Framing Error */
#define UART_LSR_BI	0x10	/* Break Interrupt */
#define UART_LSR_THRE	0x20	/* Transmit Holding Register Empty */
#define UART_LSR_TEMT	0x40	/* Transmitter Empty */
#define UART_LSR_ERRF	0x80	/* Error in RCVR FIFO */

/* Interrupt Enable Register bits */
#define UART_IER_RDI	0x01	/* Received Data Available Interrupt */
#define UART_IER_THRI	0x02	/* Transmitter Holding Register Empty Interrupt */
#define UART_IER_RLSI	0x04	/* Receiver Line Status Interrupt */
#define UART_IER_MSI	0x08	/* Modem Status Interrupt */

/* FIFO Control Register bits */
#define UART_FCR_ENABLE	0x01	/* Enable FIFOs */
#define UART_FCR_RXRST	0x02	/* Reset Receive FIFO */
#define UART_FCR_TXRST	0x04	/* Reset Transmit FIFO */
#define UART_FCR_TRIG1	0x00	/* Trigger level 1 byte */
#define UART_FCR_TRIG4	0x40	/* Trigger level 4 bytes */
#define UART_FCR_TRIG8	0x80	/* Trigger level 8 bytes */
#define UART_FCR_TRIG14	0xC0	/* Trigger level 14 bytes */

/* Line Control Register bits */
#define UART_LCR_DLAB	0x80	/* Divisor Latch Access Bit */
#define UART_LCR_8N1	0x03	/* 8 data bits, no parity, 1 stop bit */

/* UART base address */
#define UART0_BASE	((volatile uint8_t *)QEMU_VIRT_UART0)

static inline uint8_t uart_read(int reg)
{
	return UART0_BASE[reg];
}

static inline void uart_write(int reg, uint8_t val)
{
	UART0_BASE[reg] = val;
}

/* TTY input buffer */
static unsigned char tbuf1[TTYSIZ];

struct s_queue ttyinq[NUM_DEV_TTY + 1] = {
	{NULL, NULL, NULL, 0, 0, 0},
	{tbuf1, tbuf1, tbuf1, TTYSIZ, 0, TTYSIZ / 2},
};

tcflag_t termios_mask[NUM_DEV_TTY + 1] = {
	0,
	/* UART supports most settings */
	CSIZE | CBAUD | CSTOPB | PARENB | PARODD | _CSYS,
};

/*
 * Initialize the UART
 */
void tty_init_port(void)
{
	/* Disable interrupts */
	uart_write(UART_IER, 0x00);

	/* Enable FIFO, clear them, with 1-byte trigger */
	uart_write(UART_FCR, UART_FCR_ENABLE | UART_FCR_RXRST | UART_FCR_TXRST | UART_FCR_TRIG1);

	/* Set 8N1 mode */
	uart_write(UART_LCR, UART_LCR_8N1);

	/* Enable receive interrupt */
	uart_write(UART_IER, UART_IER_RDI);
}

/*
 * Output for the system console (kprintf etc)
 */
void kputchar(uint_fast8_t c)
{
	if (c == '\n')
		kputchar('\r');

	/* Wait for transmitter to be ready */
	while ((uart_read(UART_LSR) & UART_LSR_THRE) == 0)
		;

	uart_write(UART_THR, c);
}

/*
 * Check if TTY is ready for writing
 */
ttyready_t tty_writeready(uint_fast8_t minor)
{
	used(minor);

	if (uart_read(UART_LSR) & UART_LSR_THRE)
		return TTY_READY_NOW;

	return TTY_READY_SOON;
}

/*
 * Write a character to the TTY
 */
void tty_putc(uint_fast8_t minor, uint_fast8_t c)
{
	used(minor);
	uart_write(UART_THR, c);
}

/*
 * Called when a process is sleeping on TTY output
 */
void tty_sleeping(uint_fast8_t minor)
{
	used(minor);
}

/*
 * Configure the TTY port
 */
void tty_setup(uint_fast8_t minor, uint_fast8_t flags)
{
	used(minor);
	used(flags);
	/* TODO: implement baud rate and mode changes */
}

/*
 * Check carrier detect status
 */
int tty_carrier(uint_fast8_t minor)
{
	used(minor);
	return 1;	/* Always report carrier present */
}

/*
 * Called when data has been consumed from the input queue
 */
void tty_data_consumed(uint_fast8_t minor)
{
	used(minor);
}

/*
 * Poll the UART for incoming data (non-interrupt mode)
 */
void tty_poll(void)
{
	while (uart_read(UART_LSR) & UART_LSR_DR) {
		uint8_t c = uart_read(UART_RBR);
		tty_inproc(1, c);
	}
}

/*
 * UART interrupt handler
 */
void tty_interrupt(void)
{
	uint8_t iir = uart_read(UART_IIR);

	/* Check if interrupt is pending (bit 0 = 0 means pending) */
	if (iir & 0x01)
		return;

	/* Handle receive data available */
	if ((iir & 0x0E) == 0x04) {
		tty_poll();
	}
}
