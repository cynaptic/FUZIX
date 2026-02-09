#!/bin/bash
#
# Run FUZIX RISC-V 32-bit on QEMU
#
FUZIX_ROOT="$(cd "$(dirname "$0")" && pwd)"

cd "$FUZIX_ROOT/Kernel"

exec qemu-system-riscv32 \
    -machine virt \
    -cpu rv32 \
    -m 128M \
    -nographic \
    -bios none \
    -kernel fuzix.bin \
    -drive file=platform/platform-qemuvirt-rv32/rootfs/rootfs.img,format=raw,if=none,id=hd0 \
    -device virtio-blk-device,drive=hd0
