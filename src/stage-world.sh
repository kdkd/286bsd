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
cp /etc/build-id "$obj/install"
sync
echo 'Staged server build. In FreeDOS run 286BOOT INSTALL.'
