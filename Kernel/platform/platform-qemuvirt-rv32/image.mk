# Image building rules for QEMU virt RISC-V 32-bit

CSRCS_PLT = devices.c devtty.c libc.c main.c
ASRCS_PLT = crt0.S tricks.S riscv32.S

AOBJS_PLT = $(addprefix platform/platform-$(TARGET)/,$(ASRCS_PLT:.S=.o))
COBJS_PLT = $(addprefix platform/platform-$(TARGET)/,$(CSRCS_PLT:.c=.o))
PLT_OBJS = $(AOBJS_PLT) $(COBJS_PLT)

$(AOBJS_PLT): platform/platform-$(TARGET)/%.o: platform/platform-$(TARGET)/%.S
	$(QUIET_AS)$(CROSS_AS) $(ASOPTS) -o $@ $<

$(COBJS_PLT): platform/platform-$(TARGET)/%.o: platform/platform-$(TARGET)/%.c
	$(QUIET_CC)$(CROSS_CC) $(CROSS_CCOPTS) -o $@ $<

image: fuzix.elf
	riscv64-elf-objcopy -O binary fuzix.elf fuzix.bin

fuzix.elf: $(OBJS) $(PLT_OBJS)
	$(CROSS_LD) -T platform/platform-$(TARGET)/fuzix.ld -Map fuzix.map -o $@ \
		platform/platform-$(TARGET)/crt0.o \
		$(OBJS) $(PLT_OBJS) \
		-L/usr/lib/gcc/riscv64-elf/*/rv32ima/ilp32 -lgcc
	riscv64-elf-objdump -d fuzix.elf > fuzix.src
