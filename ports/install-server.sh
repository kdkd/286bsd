sh /usr/src/ports/install-workstation.sh || exit 1
cc -o /spool/bin/httpd /usr/src/ports/extra/httpd.c || exit 1
cc -DGUEST_CGI -o /spool/bin/guesthttpd /usr/src/ports/extra/httpd.c || exit 1
cc -o /spool/bin/ntpdate /usr/src/ports/extra/ntpdate.c || exit 1
cc -DRDATE -o /spool/bin/rdate /usr/src/ports/extra/ntpdate.c || exit 1
make -f /usr/src/ports/extra/Makefile.cf server || exit 1
cc -o /spool/bin/ftp /usr/src/ports/extra/ftpget.c || exit 1
cc -o /spool/bin/tftpput /usr/src/ports/extra/tftpput.c || exit 1
cc -o /spool/bin/finger /usr/src/ports/extra/finger.c || exit 1
cc -DWHOIS_CLIENT=1 -o /spool/bin/whois /usr/src/ports/extra/finger.c
