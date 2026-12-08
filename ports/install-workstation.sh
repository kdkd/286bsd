if test -d /spool/bin
then
    true
else
    mkdir /spool/bin
fi
if make -f /usr/src/ports/Makefile.cf
then
    make -f /usr/src/ports/extra/Makefile.cf all && cc -o /spool/bin/calendar /usr/src/ports/extra/calendar.c && make -f /usr/src/ports/games/Makefile.cf
else
    false
fi
