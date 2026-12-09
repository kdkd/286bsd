#!/bin/sh
set -e

if [ "$#" -gt 1 ]; then
    echo "rebuild-shell: specify one overlay or all"
    exit 2
fi
part=${1:-all}
case "$part" in
    all)
        make -f /usr/src/sys/kern/Makefile.at native-as-storage
        ;;
    cc|make|as|files|editor|filters|admin|language|pager)
        if [ ! -f /spool/resident-link.inc ]; then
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
    make -f /usr/src/sys/kern/Makefile.cc native-link-cc
fi
/spool/symdefs /spool/cc.sym > /spool/resident-link.new

for name in make as files editor filters admin language pager
do
    if [ "$part" = all ] || [ "$part" = "$name" ]; then
        as -O -DRESIDENT_SYMBOLS=1 -I /usr/src/sys/kern -b -o /spool/$name.sym /usr/src/sys/kern/assemble-$name.s
        # Expand the output path before the shell parses the redirection.
        eval "/spool/symdefs -x /spool/$name.sym > /spool/$name.ovl"
    fi
    /spool/symdefs /spool/$name.sym >> /spool/resident-link.new
done

mv /spool/resident-link.new /spool/resident-link.inc
as -O -DRESIDENT_FROM_GUEST=1 -I /usr/src/sys/kern -b -o /spool/shell.bin /usr/src/sys/kern/assemble-resident.s
