# Makefile for QEMU virt RISC-V 32-bit platform

CSRCS = devices.c devtty.c libc.c main.c devblk.c
ASRCS = crt0.S tricks.S riscv32.S

COBJS = $(CSRCS:.c=.o)
AOBJS = $(ASRCS:.S=.o)
OBJS = $(AOBJS) $(COBJS)

KOBJS = $(OBJS) \
	../../start.o \
	../../devio.o \
	../../kdata.o \
	../../inode.o \
	../../tty.o \
	../../syscall_proc.o \
	../../process.o \
	../../malloc.o \
	../../simple.o \
	../../flat.o \
	../../flat_mem.o \
	../../filesys.o \
	../../version.o \
	../../blk512.o \
	../../devsys.o \
	../../mm.o \
	../../swap.o \
	../../page.o \
	../../usermem.o \
	../../timer.o \
	../../level2.o \
	../../syscall_fs.o \
	../../syscall_level2.o \
	../../select.o \
	../../syscall_fs2.o \
	../../syscall_fs3.o \
	../../syscall_net.o \
	../../syscall_other.o \
	../../syscall_exec.o \
	../../syscall_exec32.o \
	../../network.o \
	../../cpu-riscv32/lowlevel-riscv32.o \
	../../cpu-riscv32/usermem_std-riscv32.o \
	../../dev/blkdev.o \
	../../dev/mbr.o

# libgcc for rv32
LIBGCC := /usr/lib/gcc/riscv64-elf/15.2.0/rv32imac/ilp32/libgcc.a

all: $(OBJS)

$(AOBJS): %.o: %.S
	$(CROSS_AS) $(ASOPTS) -o $@ $<

$(COBJS): %.o: %.c
	$(CROSS_CC) $(CROSS_CCOPTS) -o $@ $<

# Dev drivers that need to be compiled for this platform
DEV_CCOPTS = $(CROSS_CCOPTS) -I../../dev

../../dev/blkdev.o: ../../dev/blkdev.c
	$(CROSS_CC) $(DEV_CCOPTS) -o $@ $<

../../dev/mbr.o: ../../dev/mbr.c
	$(CROSS_CC) $(DEV_CCOPTS) -o $@ $<

image: $(OBJS) ../../dev/blkdev.o ../../dev/mbr.o fuzix.elf
	$(CROSS_OBJCOPY) -O binary fuzix.elf ../../fuzix.bin
	@echo "Built fuzix.bin"

fuzix.elf: $(OBJS) ../../dev/blkdev.o ../../dev/mbr.o
	$(CROSS_LD) -m elf32lriscv -T fuzix.ld -Map ../../fuzix.map -o $@ $(KOBJS) $(LIBGCC)
	$(CROSS_OBJDUMP) -d $@ > ../../fuzix.src

clean:
	rm -f $(OBJS) fuzix.elf ../../fuzix.bin ../../fuzix.map ../../fuzix.src
