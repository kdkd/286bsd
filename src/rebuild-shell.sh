#!/bin/sh
set -e

obj=/spool
flags='-I /usr/src/sys/kern -b'
overlay_flags='-I /usr/src/sys/kern -b'
if [ "${1:-}" = -n ]; then
    shift
    if cat /usr/src/sys/kern/net/shell-resident-imports.inc > /dev/null; then
        obj=/spool/net-obj
    else
        echo "rebuild-shell: server source maps are missing"
        exit 1
    fi
    flags='-DNATIVE_SHELL_NET=1 -I /usr/src/sys/kern -b'
    overlay_flags='-DNATIVE_SHELL_NET=2 -I /usr/src/sys/kern -b'
fi

if [ "$#" -gt 1 ]; then
    echo "usage: rebuild-shell.sh [-n] [overlay|all] or rebuild-shell.sh -n world|kernel"
    exit 2
fi
part=${1:-all}
world=no
if [ "$part" = world ]; then
    if [ "$obj" = /spool ]; then
        echo "rebuild-shell: use -n world to build the server"
        exit 2
    fi
    part=all
    world=yes
fi
case "$part" in
    kernel)
        if [ "$obj" = /spool ]; then
            echo "rebuild-shell: use -n kernel to relink the server"
            exit 2
        fi
        if ! cmp -s "$obj/ready" /etc/build-id; then
            echo "rebuild-shell: run a full server shell rebuild first"
            exit 1
        fi
        make -f /usr/src/sys/kern/Makefile.net-shell NET_FLAGS="${NET_FLAGS:-}" native-world
        exit 0
        ;;
    all)
        if [ "$obj" = /spool ]; then
            make -f /usr/src/sys/kern/Makefile.at native-as-storage
        else
            mkdir -p "$obj"
        fi
        ;;
    cc|make|as|files|editor|filters|admin|language|pager)
        if [ ! -f "$obj/resident-link.inc" ]; then
            echo "rebuild-shell: run a full shell rebuild first"
            exit 1
        fi
        if [ "$obj" != /spool ] && ! cmp -s "$obj/ready" /etc/build-id; then
            echo "rebuild-shell: run a full server shell rebuild first"
            exit 1
        fi
        ;;
    *)
        echo "rebuild-shell: unknown overlay $part"
        exit 2
        ;;
esac

if [ "$obj" != /spool ]; then
    rm -f "$obj/ready"
fi
if [ "$part" = all ] || [ "$part" = cc ]; then
    make -f /usr/src/sys/kern/Makefile.cc OBJ="$obj" FLAGS="$flags" native-link-cc
fi
if [ "$obj" != /spool ] && [ "$part" = all ]; then
    make -f /usr/src/sys/kern/Makefile.net-shell native-resident-map
    eval "/spool/symdefs $obj/resident-map.sym > $obj/resident-relocs.inc"
fi
eval "/spool/symdefs $obj/cc.sym > $obj/resident-link.new"

for name in make as files editor filters admin language pager
do
    if [ "$part" = all ] || [ "$part" = "$name" ]; then
        eval "as -O -DRESIDENT_SYMBOLS=1 $overlay_flags -o $obj/$name.sym /usr/src/sys/kern/assemble-$name.s"
        # Expand the output paths before the shell parses the redirections.
        eval "/spool/symdefs -x $obj/$name.sym > $obj/$name.ovl"
    fi
    eval "/spool/symdefs $obj/$name.sym >> $obj/resident-link.new"
done

mv "$obj/resident-link.new" "$obj/resident-link.inc"
if [ "$obj" = /spool ]; then
    eval "as -O -DRESIDENT_FROM_GUEST=1 $flags -o $obj/shell.bin /usr/src/sys/kern/assemble-resident.s"
else
    make -f /usr/src/sys/kern/Makefile.net-shell RESIDENT_FLAGS=-DRESIDENT_FROM_GUEST=1 native-resident-map
    eval "/spool/symdefs $obj/resident-map.sym > $obj/resident-check.inc"
    if cmp "$obj/resident-relocs.inc" "$obj/resident-check.inc"; then
        eval "/spool/symdefs -x $obj/resident-map.sym > $obj/shell.bin"
        if [ "$part" = all ] || [ "$part" = as ]; then
            make -f /usr/src/sys/kern/Makefile.net-shell native-as-storage
        fi
        rm "$obj/resident-map.sym" "$obj/resident-check.inc"
        cp /etc/build-id "$obj/ready"
    else
        echo "rebuild-shell: resident addresses changed, rebuild all server overlays"
        exit 1
    fi
fi

if [ "$world" = yes ]; then
    make -f /usr/src/sys/kern/Makefile.net-shell NET_FLAGS="${NET_FLAGS:-}" native-world
fi
