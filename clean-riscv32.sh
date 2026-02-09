#!/bin/bash
#
# FUZIX RISC-V 32-bit (RV32IMA) Clean Script
# Removes all build artifacts for the qemuvirt-rv32 target.
#
set -e

FUZIX_ROOT="$(cd "$(dirname "$0")" && pwd)"

echo "Cleaning FUZIX RV32 build artifacts..."

# 1. Kernel
echo "  Kernel..."
cd "$FUZIX_ROOT/Kernel"
make TARGET=qemuvirt-rv32 clean 2>/dev/null || true
# make clean misses some things
rm -f fuzix.src fuzix.elf
rm -f platform/platform-qemuvirt-rv32/fuzix.elf
rm -f platform/platform-qemuvirt-rv32/*.o
rm -f cpu-riscv32/*.o

# 2. C library
echo "  Library..."
cd "$FUZIX_ROOT/Library/libs"
make -f Makefile.riscv32 clean 2>/dev/null || true

# 3. Host tools (built binaries only, keep source)
echo "  Host tools..."
rm -f "$FUZIX_ROOT/Library/tools/riscv32toaout"
cd "$FUZIX_ROOT/Standalone"
make clean 2>/dev/null || true

# 4. Applications - util
echo "  Applications/util..."
cd "$FUZIX_ROOT/Applications/util"
make -f Makefile.riscv32 clean 2>/dev/null || true

# 5. Applications - V7 shell
echo "  Applications/V7/cmd/sh..."
cd "$FUZIX_ROOT/Applications/V7/cmd/sh"
make -f Makefile.riscv32 clean 2>/dev/null || true
# make clean may miss link intermediates
rm -f *.b0 *.b1 *.bin0 *.bin1 *.map

# 6. Root filesystem image (optional, controlled by flag)
if [ "$1" = "--all" ]; then
    echo "  Rootfs image..."
    rm -f "$FUZIX_ROOT/Kernel/platform/platform-qemuvirt-rv32/rootfs/rootfs.img"
fi

echo "Done."
if [ "$1" != "--all" ]; then
    echo "(rootfs.img preserved. Use --all to also remove it)"
fi
