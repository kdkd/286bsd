if test "$1" != -n
then
    sh /usr/src/ports/install-workstation.sh || exit 1
fi
cc -o /spool/bin/httpd /usr/src/ports/extra/httpd.c || exit 1
cc -DGUEST_CGI -o /spool/bin/guesthttpd /usr/src/ports/extra/httpd.c || exit 1
cc -o /spool/bin/ntpdate /usr/src/ports/extra/ntpdate.c || exit 1
cc -DRDATE -o /spool/bin/rdate /usr/src/ports/extra/ntpdate.c || exit 1
cc -o /spool/bin/timeserver /usr/src/ports/extra/timeserver.c || exit 1
mkdir -p /usr/man/man8 && cp /usr/src/ports/extra/timeserver.8 /usr/man/man8/timeserver.8 || exit 1
make -f /usr/src/ports/extra/Makefile.cf server || exit 1
cp /usr/src/ports/crontab.sh /spool/bin/crontab || exit 1
chmod +x /spool/bin/crontab || exit 1
cc -o /spool/bin/ftp /usr/src/ports/extra/ftpget.c || exit 1
cc -o /spool/bin/tftpd /usr/src/ports/extra/tftpd.c || exit 1
cc -o /spool/bin/tftpput /usr/src/ports/extra/tftpput.c || exit 1
cc -o /spool/bin/finger /usr/src/ports/extra/finger.c || exit 1
cc -DFINGERD=1 -o /spool/bin/fingerd /usr/src/ports/extra/gopherd.c || exit 1
cp /usr/src/ports/extra/fingerd.8 /usr/man/man8/fingerd.8 || exit 1
cc -o /spool/bin/gopher /usr/src/ports/extra/gopher.c || exit 1
cp /usr/src/ports/extra/gopher.1 /usr/man/man1/gopher.1 || exit 1
cc -o /spool/bin/gopherd /usr/src/ports/extra/gopherd.c || exit 1
cp /usr/src/ports/extra/gopherd.1 /usr/man/man1/gopherd.1 || exit 1
cc -o /spool/bin/irc /usr/src/ports/extra/irc.c || exit 1
cp /usr/src/ports/extra/irc.1 /usr/man/man1/irc.1 || exit 1
cc -DWHOIS_CLIENT=1 -o /spool/bin/whois /usr/src/ports/extra/finger.c
