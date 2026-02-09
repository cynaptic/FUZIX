/*
 * FUZIX configuration for QEMU virt RISC-V 32-bit platform
 */

/* Enable to make ^Z dump the inode table for debug */
#undef CONFIG_IDUMP
/* Enable to make ^A drop back into the monitor */
#undef CONFIG_MONITOR
/* Profil syscall support (not yet complete) */
#undef CONFIG_PROFIL

/* 32-bit CPU with multiple processes */
#define CONFIG_32BIT
#define CONFIG_MULTI

/* Flat memory model with direct user memory access */
#define CONFIG_FLAT
#define CONFIG_USERMEM_DIRECT
#define CONFIG_PARENT_FIRST

/* Memory configuration: 128 banks of 512 bytes = 64KB minimum */
#define CONFIG_BANKS	(65536/512)

/* Allow large I/O directly to user space */
#define CONFIG_LARGE_IO_DIRECT(x)	1

/* Split udata from kernel stack */
#define CONFIG_SPLIT_UDATA
#define UDATA_SIZE	1024
#define UDATA_BLKS	2

/* Kernel stack size - must match UBLOCK_SIZE in kernel-riscv32.def */
#define CONFIG_STACKSIZE 1024

/* Timer configuration */
#define TICKSPERSEC 100		/* 100 Hz timer tick */

/* Default boot TTY device */
#define BOOT_TTY (512 + 1)	/* /dev/tty1 */

/* Default command line for root device - hda is the first block device */
#define CMDLINE	"hda"

/* Device parameters */
#define NUM_DEV_TTY 1		/* Number of TTY devices */
#define TTYDEV   BOOT_TTY	/* Device used by kernel for messages, panics */

/* Open tty for init (when using shell as /init) */
/* #define CONFIG_INIT_OPEN_TTY */
#define NBUFS    16		/* Number of block buffers */
#define NMOUNTS	 4		/* Number of mounts at a time */

/* Block device configuration */
#define MAX_BLKDEV 4

/* VirtIO block device support */
#define CONFIG_VIRTIO_BLK
#define VIRTIO_BLK_COUNT 1

/* No copyright message needed */
#define plt_copyright()

/* Boot device names for mount */
#define BOOTDEVICENAMES "hd#,vd#"

/*
 * QEMU virt RISC-V memory map
 */
#define QEMU_VIRT_CLINT		0x02000000UL	/* Core Local Interruptor */
#define QEMU_VIRT_CLINT_MTIME	(QEMU_VIRT_CLINT + 0xBFF8)
#define QEMU_VIRT_CLINT_MTIMECMP (QEMU_VIRT_CLINT + 0x4000)

#define QEMU_VIRT_PLIC		0x0C000000UL	/* Platform-Level Interrupt Controller */
#define QEMU_VIRT_PLIC_PRIORITY	(QEMU_VIRT_PLIC + 0x0)
#define QEMU_VIRT_PLIC_PENDING	(QEMU_VIRT_PLIC + 0x1000)
#define QEMU_VIRT_PLIC_ENABLE	(QEMU_VIRT_PLIC + 0x2000)
#define QEMU_VIRT_PLIC_THRESHOLD (QEMU_VIRT_PLIC + 0x200000)
#define QEMU_VIRT_PLIC_CLAIM	(QEMU_VIRT_PLIC + 0x200004)

#define QEMU_VIRT_UART0		0x10000000UL	/* NS16550 UART */
#define QEMU_VIRT_UART0_IRQ	10

#define QEMU_VIRT_VIRTIO0	0x10001000UL	/* VirtIO device 0 */
#define QEMU_VIRT_VIRTIO0_IRQ	1

#define QEMU_VIRT_RAM_BASE	0x80000000UL	/* RAM start */
#define QEMU_VIRT_RAM_SIZE	0x08000000UL	/* 128MB default */
