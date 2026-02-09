#!/bin/bash
#
# FUZIX RISC-V 32-bit (RV32IMA) Build Script
# Target: QEMU virt platform
#
set -e

FUZIX_ROOT="$(cd "$(dirname "$0")" && pwd)"
JOBS=$(nproc)

echo "=========================================="
echo "FUZIX RISC-V 32-bit Build Script"
echo "FUZIX_ROOT: $FUZIX_ROOT"
echo "Jobs: $JOBS"
echo "=========================================="

# Check for required tools
check_tools() {
    echo "[1/6] Checking required tools..."

    local missing=""
    for tool in riscv64-elf-gcc riscv64-elf-ld riscv64-elf-objcopy; do
        if ! command -v $tool &> /dev/null; then
            missing="$missing $tool"
        fi
    done

    if [ -n "$missing" ]; then
        echo "ERROR: Missing tools:$missing"
        echo "Please install RISC-V toolchain (riscv64-elf-gcc)"
        exit 1
    fi

    echo "    Tools OK"
}

# Build host tools
build_tools() {
    echo "[2/6] Building host tools..."

    cd "$FUZIX_ROOT/Library/tools"
    make riscv32toaout

    cd "$FUZIX_ROOT/Standalone"
    make mkfs ucp

    echo "    Tools built"
}

# Build C library
build_library() {
    echo "[3/6] Building C library..."

    cd "$FUZIX_ROOT/Library/libs"

    # Clean and build
    make -f Makefile.riscv32 clean 2>/dev/null || true
    make -f Makefile.riscv32 -j$JOBS

    echo "    Library built"
}

# Build applications
build_applications() {
    echo "[4/6] Building applications..."

    # Build util applications
    cd "$FUZIX_ROOT/Applications/util"
    make -f Makefile.riscv32 clean 2>/dev/null || true
    make -f Makefile.riscv32 -j$JOBS

    # Build V7 shell
    cd "$FUZIX_ROOT/Applications/V7/cmd/sh"
    make -f Makefile.riscv32 clean 2>/dev/null || true
    make -f Makefile.riscv32 -j$JOBS

    echo "    Applications built"
}

# Build kernel
build_kernel() {
    echo "[5/6] Building kernel..."

    cd "$FUZIX_ROOT/Kernel"

    # Clean and build
    make TARGET=qemuvirt-rv32 VERSION=version SUBVERSION=0.5 clean 2>/dev/null || true
    make TARGET=qemuvirt-rv32 VERSION=version SUBVERSION=0.5 -j$JOBS

    echo "    Kernel built: $FUZIX_ROOT/Kernel/fuzix.bin"
}

# Build root filesystem
build_rootfs() {
    echo "[6/6] Building root filesystem..."

    cd "$FUZIX_ROOT/Kernel/platform/platform-qemuvirt-rv32/rootfs"
    bash mkrootfs.sh

    echo "    Rootfs built: $FUZIX_ROOT/Kernel/platform/platform-qemuvirt-rv32/rootfs/rootfs.img"
}

# Print run instructions
print_run_instructions() {
    echo ""
    echo "=========================================="
    echo "Build complete!"
    echo "=========================================="
    echo ""
    echo "To run FUZIX:"
    echo ""
    echo "  cd $FUZIX_ROOT/Kernel"
    echo "  qemu-system-riscv32 \\"
    echo "    -machine virt \\"
    echo "    -cpu rv32 \\"
    echo "    -m 128M \\"
    echo "    -nographic \\"
    echo "    -bios none \\"
    echo "    -kernel fuzix.bin \\"
    echo "    -drive file=platform/platform-qemuvirt-rv32/rootfs/rootfs.img,format=raw,if=none,id=hd0 \\"
    echo "    -device virtio-blk-device,drive=hd0"
    echo ""
    echo "To exit QEMU: Press Ctrl+A then X"
    echo ""
}

# Main
main() {
    check_tools
    build_tools
    build_library
    build_applications
    build_kernel
    build_rootfs
    print_run_instructions
}

# Run with FUZIX_ROOT and USERCPU exported
export FUZIX_ROOT
export USERCPU=riscv32

main "$@"
