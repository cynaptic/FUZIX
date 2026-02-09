#!/bin/bash
# Run FUZIX on QEMU virt RISC-V 32

SCRIPT_DIR=$(dirname "$(readlink -f "$0")")
KERNEL="$SCRIPT_DIR/fuzix.elf"
ROOTFS="$SCRIPT_DIR/rootfs/rootfs.img"

# Check files exist
if [ ! -f "$KERNEL" ]; then
    echo "Error: Kernel not found: $KERNEL"
    echo "Run 'make' in the platform directory first."
    exit 1
fi

if [ ! -f "$ROOTFS" ]; then
    echo "Error: Root filesystem not found: $ROOTFS"
    echo "Run 'mkrootfs.sh' in the rootfs directory first."
    exit 1
fi

echo "Starting FUZIX on QEMU virt RISC-V 32..."
echo "Kernel: $KERNEL"
echo "Root FS: $ROOTFS"
echo ""
echo "Press Ctrl-A X to exit QEMU"
echo ""

qemu-system-riscv32 \
    -machine virt \
    -cpu rv32 \
    -m 128M \
    -nographic \
    -bios none \
    -kernel "$KERNEL" \
    -drive file="$ROOTFS",format=raw,if=none,id=hd0 \
    -device virtio-blk-device,drive=hd0
