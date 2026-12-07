# Install on a writable hierarchical CF spool with the source disk mounted.
if test -d /spool/bin
then
    true
else
    mkdir /spool/bin
fi
if make -f /usr/src/ports/Makefile.cf
then
    make -f /usr/src/ports/extra/Makefile.cf
else
    false
fi
