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
cc -o /spool/bin/sleep /usr/src/ports/extra/sleep.c || exit 1
as -o /spool/bin/pmcheck /usr/src/ports/pmcheck.s || exit 1
cc -o /spool/bin/rev /usr/src/ports/extra/rev.c || exit 1
cc -o /spool/bin/column /usr/src/ports/extra/column.c || exit 1
cc -o /spool/bin/rs /usr/src/ports/extra/rs.c || exit 1
cc -o /spool/bin/lam /usr/src/ports/extra/lam.c || exit 1
cc -o /spool/bin/from /usr/src/ports/extra/from.c || exit 1
cc -o /spool/bin/ar-write /usr/src/ports/extra/ar-write.c || exit 1
cc -o /spool/bin/leave /usr/src/ports/extra/leave.c || exit 1
cc -o /spool/bin/clock /usr/src/ports/extra/clock.c || exit 1
cc -o /spool/bin/nl /usr/src/ports/extra/nl.c || exit 1
cc -o /spool/bin/colcrt /usr/src/ports/extra/colcrt.c || exit 1
cc -o /spool/bin/ul /usr/src/ports/extra/ul.c || exit 1
cc -o /spool/bin/cube /usr/src/ports/extra/cube.c || exit 1
cc -o /spool/bin/life /usr/src/ports/extra/life.c || exit 1
cc -o /spool/bin/mandel /usr/src/ports/extra/mandel.c || exit 1
cc -o /spool/bin/ctags /usr/src/ports/extra/ctags.c || exit 1
cc -o /spool/bin/mtree /usr/src/ports/extra/mtree.c || exit 1
cc -o /spool/bin/soelim /usr/src/ports/extra/soelim.c || exit 1
cc -o /spool/bin/htmltext /usr/src/ports/extra/htmltext.c || exit 1
cc -o /spool/bin/unifdef /usr/src/ports/extra/unifdef.c || exit 1
cc -o /spool/bin/locate /usr/src/ports/extra/locate.c || exit 1
cc -o /spool/bin/locate.code /usr/src/ports/extra/locate-code.c || exit 1
cp /usr/src/ports/locate.updatedb.sh /spool/bin/locate.updatedb || exit 1
chmod +x /spool/bin/locate.updatedb || exit 1
cp /usr/src/ports/rgrep.sh /spool/bin/rgrep || exit 1
chmod +x /spool/bin/rgrep || exit 1
cc -o /spool/bin/uuencode /usr/src/ports/extra/uuencode.c || exit 1
make -f /usr/src/ports/extra/Makefile.integrity integrity || exit 1
cc -o /spool/bin/compress /usr/src/ports/extra/compress.c || exit 1
cc -o /spool/bin/gzip /usr/src/ports/extra/gzip.c || exit 1
cc -o /spool/bin/zcat /usr/src/ports/extra/zcat.c || exit 1
cc -o /spool/bin/cpio /usr/src/ports/extra/cpio.c || exit 1
cc -o /spool/bin/getent /usr/src/ports/extra/getent.c || exit 1
cc -o /spool/bin/getopt /usr/src/ports/extra/getopt.c || exit 1
cc -o /spool/bin/realpath /usr/src/ports/extra/realpath.c || exit 1
cc -o /spool/bin/what /usr/src/ports/extra/what.c || exit 1
cc -o /spool/bin/ident /usr/src/ports/extra/ident.c || exit 1
cc -o /spool/bin/whereis /usr/src/ports/extra/whereis.c || exit 1
cc -o /spool/bin/vis /usr/src/ports/extra/vis.c || exit 1
cc -o /spool/bin/unvis /usr/src/ports/extra/unvis.c || exit 1
make -f /usr/src/ports/Makefile.cf || exit 1
make -f /usr/src/ports/extra/Makefile.cf all || exit 1
cc -o /spool/bin/calendar /usr/src/ports/extra/calendar.c || exit 1
if test "$1" != -w
then
    make -f /usr/src/ports/games/Makefile.cf
fi
