#!/usr/bin/env bash
set -euo pipefail
IMG=testdisk.img
SIZE=128M
echo "[*] creating $IMG ($SIZE)"
fallocate -l $SIZE $IMG
LOOP=$(losetup -f --show $IMG)
echo "[*] loop device $LOOP"
# write sample data
dd if=/dev/urandom of=$LOOP bs=4M count=2 oflag=direct status=none || true
echo "[*] run the GUI in demo mode"
./sentinel-gui --demo
echo "[*] cleanup"
losetup -d $LOOP
rm -f $IMG
