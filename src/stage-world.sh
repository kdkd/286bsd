#!/bin/sh
set -e

obj=$1
if [ "$(id -u)" != 0 ]; then
    echo 'installworld: use the root console'
    exit 1
fi
if ! cmp -s "$obj/ready" /etc/build-id; then
    echo 'installworld: run buildworld first'
    exit 1
fi
for file in linked-kernel.com shell.bin 286net.rt; do
    if [ ! -s "$obj/$file" ]; then
        echo "installworld: missing $file"
        exit 1
    fi
done
if dmesg | grep -q '^rootfs: CF slot A,'; then
    as -L -I /usr/src/sys/kern -I /usr/src/ports -o "$obj/cfinstall" /usr/src/ports/cfinstall.s
    "$obj/cfinstall"
    exit $?
fi
if dmesg | grep -q '^rootfs: CF slot B,'; then
    echo 'installworld: hold Shift during the next boot to select slot A'
    exit 1
fi
cp /etc/build-id "$obj/install"
sync
echo 'Staged server build. In FreeDOS run 286BOOT INSTALL.'
