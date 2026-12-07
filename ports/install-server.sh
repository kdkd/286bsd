if test -d /spool/bin
then
    true
else
    mkdir /spool/bin
fi
if make -f /usr/src/ports/extra/Makefile.cf server && make -f /usr/src/ports/Makefile.cf scripttools
then
    if cc -o /spool/bin/ftp /usr/src/ports/extra/ftpget.c && cc -o /spool/bin/tftpput /usr/src/ports/extra/tftpput.c
    then
        cc -o /spool/bin/finger /usr/src/ports/extra/finger.c && make -f /usr/src/ports/games/Makefile.cf
    else
        false
    fi
else
    false
fi
