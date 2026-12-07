if test -d /spool/bin
then
    true
else
    mkdir /spool/bin
fi
if make -f /usr/src/ports/extra/Makefile.cf server && make -f /usr/src/ports/Makefile.cf /spool/bin/mktemp
then
    cc -o /spool/bin/ftp /usr/src/ports/extra/ftpget.c && make -f /usr/src/ports/games/Makefile.cf
else
    false
fi
