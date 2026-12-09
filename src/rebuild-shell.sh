#!/bin/sh
set -e

obj=/spool
flags='-I /usr/src/sys/kern -b'
if [ "${1:-}" = -n ]; then
    shift
    if cat /usr/src/sys/kern/net/shell-resident-imports.inc > /dev/null; then
        obj=/spool/net-obj
    else
        echo "rebuild-shell: server source maps are missing"
        exit 1
    fi
    flags='-DNATIVE_SHELL_NET=1 -I /usr/src/sys/kern -b'
fi

if [ "$#" -gt 1 ]; then
    echo "usage: rebuild-shell.sh [-n] [overlay|all]"
    exit 2
fi
part=${1:-all}
case "$part" in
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
        ;;
    *)
        echo "rebuild-shell: unknown overlay $part"
        exit 2
        ;;
esac

if [ "$part" = all ] || [ "$part" = cc ]; then
    make -f /usr/src/sys/kern/Makefile.cc OBJ="$obj" FLAGS="$flags" native-link-cc
fi
eval "/spool/symdefs $obj/cc.sym > $obj/resident-link.new"

for name in make as files editor filters admin language pager
do
    if [ "$part" = all ] || [ "$part" = "$name" ]; then
        eval "as -O -DRESIDENT_SYMBOLS=1 $flags -o $obj/$name.sym /usr/src/sys/kern/assemble-$name.s"
        # Expand the output paths before the shell parses the redirections.
        eval "/spool/symdefs -x $obj/$name.sym > $obj/$name.ovl"
    fi
    eval "/spool/symdefs $obj/$name.sym >> $obj/resident-link.new"
done

mv "$obj/resident-link.new" "$obj/resident-link.inc"
eval "as -O -DRESIDENT_FROM_GUEST=1 $flags -o $obj/shell.bin /usr/src/sys/kern/assemble-resident.s"
