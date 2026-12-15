# FreeBSD imports

The bundled `true` and `false` are translations of FreeBSD 2.2.8
utilities. The guest C compiler can also compile their original source,
the original `yes.c` with its K&R-style parameters, and `bin/sync/sync.c`.
`basename` and `dirname` follow the original lexical algorithms.
`cksum` uses the imported CRC table, and `/etc/services` and
`/etc/protocols` include selected entries from the historical files.
The `uniq` group selection follows the original `show()` routine.
The guest-buildable `rot13` adapts the fixed-rotation path of Berkeley
`caesar`. The packaged `caesar` adds the frequency guess with fixed-point
arithmetic. The AT reset follows the keyboard-controller path of
FreeBSD's `cpu_reset()`.
The packaged `bcd` retains the original 48-column card layout and
punch patterns from FreeBSD 2.2.8.

The optional Ash images run FreeBSD 2.2.8 `wc` with 512-byte input
blocks and 32-bit counters. Its `-c` path uses the size from `fstat`
for regular files. [FreeBSD 2.2.8 wc source](https://cgit.freebsd.org/src/tree/usr.bin/wc/wc.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)

FreeBSD 2.2.8 `head` uses 512-byte reads for both line and byte counts.
It ran in QEMU with 639 KiB of conventional memory and no extended RAM.
[FreeBSD 2.2.8 head source](https://cgit.freebsd.org/src/tree/usr.bin/head/head.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)

The optional Ash images bundle the GNU `sort` and BSD `uniq` from
FreeBSD 2.2.8. The `uniq` port grows its line buffers on demand and
uses a 32-bit repeat count. [GNU sort port](../ports/sort/README.md)

The optional [Wumpus port](../ports/wump/README.md) runs the FreeBSD 2.2.8
cave game from a split CF image with extended memory.
The packaged `pig` adapts the original text filter for the native compiler.
[FreeBSD 2.2.8 pig source](https://cgit.freebsd.org/src/tree/games/pig/pig.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
The packaged `random` adapts the original line sampler and exit-status
mode to use integer arithmetic on the 286.
[FreeBSD 2.2.8 random source](https://cgit.freebsd.org/src/tree/games/random/random.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
The packaged `lam` joins files side by side with the historical width,
padding, separator, and record terminator options. Its input and output
buffers let repeated standard input operands keep sharing one stream.
In a 639 KiB QEMU guest, writing a 29,900-byte joined file used 1,650
system calls with buffering, down from 34,143, with an identical checksum.
[FreeBSD 2.2.8 lam source](https://cgit.freebsd.org/src/tree/usr.bin/lam/lam.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
The packaged `from` reads Unix mbox envelopes and filters senders. The
sample mailbox is under `/usr/src/examples/mail`.
[FreeBSD 2.2.8 from source](https://cgit.freebsd.org/src/tree/usr.bin/from/from.c?h=release/2.2.8)
The packaged `soelim` expands roff `.so` requests with a bounded include
stack. The original command and manual are under `/usr/src/freebsd-2.2.8`.
[FreeBSD 2.2.8 soelim source](https://cgit.freebsd.org/src/tree/usr.bin/soelim/soelim.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
The packaged `colcrt` renders nroff half-lines and overstruck underlines
using a rolling 132-column buffer. It builds with the native compiler
and uses a smaller buffer when extended RAM is unavailable.
[FreeBSD 2.2.8 colcrt source](https://cgit.freebsd.org/src/tree/usr.bin/colcrt/colcrt.c?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2),
[FreeBSD 2.2.5 colcrt(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.5-RELEASE&query=colcrt&sektion=1)
The native `ul` displays overstruck underlining and bold on ANSI
terminals. `ul -i` shows the formatting on a second line in plain text.
[FreeBSD 2.2.8 ul(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=ul&sektion=1)
The packaged `unifdef` selects branches of `#ifdef` and `#ifndef`
for named symbols and compiles with the native C compiler. The original
source and manual are under `/usr/src/freebsd-2.2.8`.
The 6 MHz IBM AT built the port in 4.68 seconds and produced the same
3,596-byte executable as the QEMU build.
[FreeBSD 2.2.8 unifdef source](https://cgit.freebsd.org/src/tree/usr.bin/unifdef/unifdef.c?h=release/2.2.8)
The packaged `locate` searches a compressed index of system files and
source paths. It reads the FreeBSD 2.2.8 pathname database format.
`locate.code` builds a compatible index from a list of absolute paths.
The IBM AT built a 7,132-byte index of 646 source files in 53.68
seconds with 87 ATA sector writes. Its buffered `locate` found
`kernel.asm` in 1.35 seconds. The live `find` walk took 38.80 seconds
on the same build.
In a later run on the same AT, reading the pathname list in blocks cut
the encoder's time from 13.27 to 3.15 seconds. Both versions produced
the same 6,998-byte database, with zero ATA transfer errors.
[FreeBSD 2.2.8 locate source](https://cgit.freebsd.org/src/tree/usr.bin/locate?h=release/2.2.8)
The unmodified `shar.sh` creates shell archives on CF. Run it with `sh`
and pass a directory and its text files as separate relative operands.
Run the resulting archive with `sh` from the extraction directory.

```sh
sh /usr/src/freebsd-2.2.8/usr.bin/shar/shar.sh project project/main.c > /usr/project.shar
```

[FreeBSD 2.2.8 shar source](https://cgit.freebsd.org/src/tree/usr.bin/shar/shar.sh?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
The packaged `banner` reads glyphs from the FreeBSD 2.2.8 banner font
on CF and draws them with the native C compiler's runtime. The font
notice is in `ports/games/banner.c`.
[FreeBSD 2.2.8 banner source](https://cgit.freebsd.org/src/tree/usr.bin/banner/banner.c?h=release/2.2.8)
The `strlen` and `strcmp` routines follow the original FreeBSD pointer walks.
The unmodified source and the notices are in `vendor/freebsd-2.2.8`.
To regenerate the imports and reference pages with `mandoc`, run
`make import-base FREEBSD_SRC=../freebsd-src-official`.
