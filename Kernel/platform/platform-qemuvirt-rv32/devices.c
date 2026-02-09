/*
 * Device driver switch table for QEMU virt RISC-V
 */

#include <kernel.h>
#include <version.h>
#include <kdata.h>
#include <devsys.h>
#include <tty.h>
#include "../../dev/blkdev.h"

#include "config.h"
#include "virtio.h"

/*
 * Device switch table
 */
struct devsw dev_tab[] = {
/*  minor    open         close        read         write        ioctl        */
/* -----------------------------------------------------------------          */
/* 0: /dev/hd - Block devices (VirtIO) */
  { blkdev_open, no_close,    blkdev_read, blkdev_write, blkdev_ioctl },
/* 1: /dev/fd - Floppy (not present) */
  { nxio_open,   no_close,    no_rdwr,     no_rdwr,      no_ioctl     },
/* 2: /dev/tty - TTY devices */
  { tty_open,    tty_close,   tty_read,    tty_write,    tty_ioctl    },
/* 3: /dev/lpr - Printer (not present) */
  { no_open,     no_close,    no_rdwr,     no_rdwr,      no_ioctl     },
/* 4: /dev/mem etc - System devices */
  { no_open,     no_close,    sys_read,    sys_write,    sys_ioctl    },
/* Pack to 7 with nxio if adding private devices and start at 8 */
};

/*
 * Validate device number
 */
bool validdev(uint16_t dev)
{
	if (dev > ((sizeof(dev_tab) / sizeof(struct devsw)) << 8) - 1)
		return false;
	return true;
}

/*
 * Initialize devices
 */
void device_init(void)
{
	/* Initialize VirtIO block device */
	virtio_blk_init();
}
