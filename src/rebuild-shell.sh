#!/bin/sh
set -e

make -f /usr/src/sys/kern/Makefile.at native-as-storage
make -f /usr/src/sys/kern/Makefile.cc native-link-cc
/spool/symdefs /spool/cc.sym > /spool/resident-link.inc

for name in make as files editor filters admin language pager
do
    as -O -DRESIDENT_SYMBOLS=1 -I /usr/src/sys/kern -b -o /spool/$name.sym /usr/src/sys/kern/assemble-$name.s
    # Expand the output path before the shell parses the redirection.
    eval "/spool/symdefs -x /spool/$name.sym > /spool/$name.ovl"
    /spool/symdefs /spool/$name.sym >> /spool/resident-link.inc
done

as -O -DRESIDENT_FROM_GUEST=1 -I /usr/src/sys/kern -b -o /spool/shell.bin /usr/src/sys/kern/assemble-resident.s
