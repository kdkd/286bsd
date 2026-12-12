if test -d /spool/bin
then
    true
else
    mkdir /spool/bin
fi
cc -o /spool/bin/atinfo /usr/src/ports/extra/atinfo.c || exit 1
cc -o /spool/bin/atinfo-json /usr/src/ports/extra/atinfo-json.c || exit 1
cc -o /spool/bin/npxbench /usr/src/ports/extra/npxbench.c || exit 1
cc -o /spool/bin/sievebench /usr/src/ports/extra/sievebench.c || exit 1
as -o /spool/bin/pmcheck /usr/src/ports/pmcheck.s || exit 1
cc -o /spool/bin/rev /usr/src/ports/extra/rev.c || exit 1
cc -o /spool/bin/column /usr/src/ports/extra/column.c || exit 1
cc -o /spool/bin/uuencode /usr/src/ports/extra/uuencode.c || exit 1
cc -o /spool/bin/sha256 /usr/src/ports/extra/sha256.c || exit 1
cc -o /spool/bin/compress /usr/src/ports/extra/compress.c || exit 1
cc -o /spool/bin/zcat /usr/src/ports/extra/zcat.c || exit 1
cc -o /spool/bin/getopt /usr/src/ports/extra/getopt.c || exit 1
cc -o /spool/bin/what /usr/src/ports/extra/what.c || exit 1
cc -o /spool/bin/vis /usr/src/ports/extra/vis.c || exit 1
cc -o /spool/bin/unvis /usr/src/ports/extra/unvis.c || exit 1
cc -o /spool/bin/httpd /usr/src/ports/extra/httpd.c || exit 1
cc -DGUEST_CGI -o /spool/bin/guesthttpd /usr/src/ports/extra/httpd.c || exit 1
cc -o /spool/bin/ntpdate /usr/src/ports/extra/ntpdate.c || exit 1
cc -DRDATE -o /spool/bin/rdate /usr/src/ports/extra/ntpdate.c || exit 1
if make -f /usr/src/ports/extra/Makefile.cf server && make -f /usr/src/ports/Makefile.cf scripttools
then
    if cc -o /spool/bin/ftp /usr/src/ports/extra/ftpget.c && cc -o /spool/bin/tftpput /usr/src/ports/extra/tftpput.c
    then
        if cc -o /spool/bin/finger /usr/src/ports/extra/finger.c && cc -DWHOIS_CLIENT=1 -o /spool/bin/whois /usr/src/ports/extra/finger.c
        then
            cc -o /spool/bin/cal /usr/src/ports/cal.c && cc -o /spool/bin/calendar /usr/src/ports/extra/calendar.c && make -f /usr/src/ports/games/Makefile.cf
        else
            false
        fi
    else
        false
    fi
else
    false
fi
