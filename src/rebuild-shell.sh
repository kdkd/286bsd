#!/bin/sh
set -e

make -f /usr/src/sys/kern/Makefile.at native-resident
make -f /usr/src/sys/kern/Makefile.at native-make-overlay
make -f /usr/src/sys/kern/Makefile.at native-as-storage
make -f /usr/src/sys/kern/Makefile.at native-as
make -f /usr/src/sys/kern/Makefile.cc native-link-cc
make -f /usr/src/sys/kern/Makefile.at native-files
make -f /usr/src/sys/kern/Makefile.at native-editor
make -f /usr/src/sys/kern/Makefile.sh native-filters
make -f /usr/src/sys/kern/Makefile.sh native-admin
make -f /usr/src/sys/kern/Makefile.sh native-language
make -f /usr/src/sys/kern/Makefile.sh native-pager
