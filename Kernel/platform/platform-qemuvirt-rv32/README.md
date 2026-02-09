# FUZIX for QEMU virt RISC-V 32-bit

This is a port of FUZIX to the QEMU virt machine for RISC-V 32-bit (RV32IMA).

## Hardware Requirements

QEMU virt machine provides:
- RISC-V 32-bit CPU (RV32IMA)
- NS16550 UART at 0x10000000
- PLIC interrupt controller at 0x0C000000
- CLINT timer at 0x02000000
- VirtIO devices starting at 0x10001000
- RAM starting at 0x80000000

## Building

```bash
cd Kernel
make TARGET=qemuvirt-rv32
```

## Running

```bash
qemu-system-riscv32 -M virt -m 128M \
    -nographic \
    -bios none \
    -kernel fuzix.bin \
    -drive file=rootfs.img,format=raw,id=hd0 \
    -device virtio-blk-device,drive=hd0
```

## Memory Map

| Address Range | Description |
|--------------|-------------|
| 0x02000000-0x0200FFFF | CLINT (timer) |
| 0x0C000000-0x0FFFFFFF | PLIC (interrupts) |
| 0x10000000-0x10000FFF | UART0 (NS16550) |
| 0x10001000-0x10001FFF | VirtIO device 0 |
| 0x80000000-... | RAM (kernel loads here) |

## Status

- [x] Boot and console output
- [x] Interrupt handling (PLIC)
- [x] Timer (CLINT)
- [x] UART driver (NS16550)
- [x] Context switching
- [ ] VirtIO block device (TODO)
- [ ] Full testing

## Notes

- This port uses machine mode (M-mode) only
- Flat memory model without MMU
- Single core operation only

## Author

FUZIX RISC-V port for QEMU virt
