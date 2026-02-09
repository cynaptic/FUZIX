#!/bin/bash
# Build FUZIX root filesystem for QEMU virt RISC-V 32

FUZIX_ROOT=/home/rei/Documents/FUZIX
UCP=$FUZIX_ROOT/Standalone/ucp
MKFS=$FUZIX_ROOT/Standalone/mkfs
IMG=rootfs.img

# Create 16MB filesystem
dd if=/dev/zero of=$IMG bs=512 count=32768 2>/dev/null
$MKFS $IMG 64 32768

# Create etc files
mkdir -p /tmp/fuzix-etc
cat > /tmp/fuzix-etc/passwd << 'PASSWD'
root::0:0:root:/root:/bin/sh
PASSWD

cat > /tmp/fuzix-etc/group << 'GROUP'
root:*:0:
GROUP

cat > /tmp/fuzix-etc/rc << 'RC'
#!/bin/sh
echo "FUZIX on RISC-V"
RC

# Build the UCP command script - all in one session
cat > /tmp/ucp-cmds << CMDS
mkdir /bin
mkdir /dev
mkdir /etc
mkdir /tmp
mkdir /root
# Create device nodes
# mknod path mode devnum
# F_CDEV = 020000, F_BDEV = 060000
# TTY devices: major 2 (2*256 = 512), minor 1,2,etc
cd /dev
mknod tty1 020666 513
mknod tty2 020666 514
mknod console 020666 513
# System devices: major 4 (4*256 = 1024)
mknod null 020666 1024
mknod zero 020666 1025
mknod mem 020600 1026
# Block devices: major 0
mknod hda 060660 0
cd /
# Use proper init (will fall back to shell if no inittab)
bget $FUZIX_ROOT/Applications/util/init /init
chmod 0755 /init
cd /bin
bget $FUZIX_ROOT/Applications/util/cat cat
bget $FUZIX_ROOT/Applications/util/ls ls
bget $FUZIX_ROOT/Applications/util/pwd pwd
bget $FUZIX_ROOT/Applications/util/mkdir mkdir
bget $FUZIX_ROOT/Applications/util/rm rm
bget $FUZIX_ROOT/Applications/util/cp cp
bget $FUZIX_ROOT/Applications/util/chmod chmod
bget $FUZIX_ROOT/Applications/util/chown chown
bget $FUZIX_ROOT/Applications/util/echo echo
bget $FUZIX_ROOT/Applications/util/true true
bget $FUZIX_ROOT/Applications/util/false false
bget $FUZIX_ROOT/Applications/util/mount mount
bget $FUZIX_ROOT/Applications/util/umount umount
bget $FUZIX_ROOT/Applications/util/sync sync
bget $FUZIX_ROOT/Applications/util/ps ps
bget $FUZIX_ROOT/Applications/util/kill kill
bget $FUZIX_ROOT/Applications/util/date date
bget $FUZIX_ROOT/Applications/util/stty stty
bget $FUZIX_ROOT/Applications/util/more more
bget $FUZIX_ROOT/Applications/util/ed ed
bget $FUZIX_ROOT/Applications/util/df df
bget $FUZIX_ROOT/Applications/util/du du
bget $FUZIX_ROOT/Applications/util/head head
bget $FUZIX_ROOT/Applications/util/tail tail
bget $FUZIX_ROOT/Applications/util/mkfs mkfs
bget $FUZIX_ROOT/Applications/util/fsck fsck
bget $FUZIX_ROOT/Applications/util/reboot reboot
bget $FUZIX_ROOT/Applications/V7/cmd/sh/sh sh
chmod 0755 cat
chmod 0755 ls
chmod 0755 pwd
chmod 0755 mkdir
chmod 0755 rm
chmod 0755 cp
chmod 0755 chmod
chmod 0755 chown
chmod 0755 echo
chmod 0755 true
chmod 0755 false
chmod 0755 mount
chmod 0755 umount
chmod 0755 sync
chmod 0755 ps
chmod 0755 kill
chmod 0755 date
chmod 0755 stty
chmod 0755 more
chmod 0755 ed
chmod 0755 df
chmod 0755 du
chmod 0755 head
chmod 0755 tail
chmod 0755 mkfs
chmod 0755 fsck
chmod 0755 reboot
chmod 0755 sh
cd /etc
bget /tmp/fuzix-etc/passwd passwd
bget /tmp/fuzix-etc/group group
bget /tmp/fuzix-etc/rc rc
chmod 0644 passwd
chmod 0644 group
chmod 0755 rc
find /
df
CMDS

$UCP $IMG < /tmp/ucp-cmds

rm -rf /tmp/fuzix-etc /tmp/ucp-cmds

echo ""
echo "Root filesystem created: $IMG"
ls -l $IMG
