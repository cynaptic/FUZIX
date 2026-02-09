/*
 * TTY device driver header for QEMU virt RISC-V
 */

#ifndef _DEVTTY_H
#define _DEVTTY_H

extern void tty_poll(void);
extern void tty_interrupt(void);
extern void tty_init_port(void);

#endif /* _DEVTTY_H */
