# Native server rebuild on the IBM AT

[IBM AT demo](at-demo.md)

## Full native server rebuild

The 6 MHz IBM AT rebuilt the server shell, kernel, and DOS repacker
from its mounted CF source tree. The shell reported `real 27907.13`
seconds, about 7 hours and 45 minutes. This run used base source digest
`24b180ea51e8a14e9c8bd0d061c4cb00a094fd2ed36f1dfb350f78f8fff7b725`.

```sh
srcmount
NET_FLAGS='-DCF_XTIDE=1 -DNE2K_BASE=0x320'
time sh /usr/src/sys/kern/rebuild-shell.sh -n world
cksum /spool/net-obj/linked-kernel.com /spool/spoolget.com
sync
```

| Output | Bytes | `cksum` |
| --- | ---: | ---: |
| `/spool/net-obj/linked-kernel.com` | 65,010 | 254350297 |
| `/spool/spoolget.com` | 5,547 | 1786649253 |

FreeDOS used the repacker built on the AT to write a new CF image and
loader alongside the original pair. The AT booted that new pair from
XTIDE, brought up the NE2000, and compiled and ran `hello.c` from the
rebuilt system's source tree.

On December 13, the AT repeated the build with `time make buildworld`.
The shell reported 22,673.47 seconds, about 6 hours and 18 minutes.
This run used base source digest
`a10ef7d92ba7cbf1399c0eca992aba6aa7eb9622c676c4330fca74e2ad508c81`.
It built a 65,018-byte XTIDE loader, an 18,430-byte resident shell,
a 3,292-byte worker runtime, and a 6,509-byte DOS repacker.

`make installworld` staged the build on CF. FreeDOS used `SPOOLGET /I`
to install the staged files as `ZGNAT.COM` and `ZGNAT.IMG` alongside
the original pair. The AT booted that pair from XTIDE, brought up the
NE2000, and verified that `/etc/build-id` matched the staged install
marker.

The packaged update then booted as `ZGGNET.COM /B:9600 /I:ZGGNEW.IMG`
after `SPOOLGET /R` merged the writable files. The original and native
boot pairs stayed on the card. The system clock was within two seconds
of the serial bridge. A guest logged in over Telnet, compiled and ran
the home-directory C example, and logged out. HTTP served the original
422-byte home page. The ATA driver reported zero transfer errors.

The next packaged polling build booted as
`ZSMNET.COM /B:9600 /I:ZSMNEW.IMG` with base source digest
`2374f55a97865b6beac33786fb1e525090db3b55391dbaf3b2dda88a0c45187b`.
FreeDOS checked the downloaded archive before extracting it and ran
`SPOOLGET /R` to migrate writable files into the new image. The guest
logged in over Telnet and ran the preserved Lua program. Its CGI still
handled GET and HEAD. The system clock was within two seconds of the
serial bridge, and the disk counters showed zero ATA transfer errors.

A guest fetched `rs.c` and `jot.c` to `/usr` and compiled both on the
AT. The shell reported 4.58 seconds for `rs` and 5.26 seconds for `jot`.
The tools converted a seeded series of random letters into two rows of
eight and transposed a separate two-row table. The guest removed the
temporary sources and binaries after the test.

The AT then booted `ZPLNET.COM /B:9600 /I:ZPLNEW.IMG` with base source
digest `62aa89a5cf50282bbb53b3585f396c21bfcf1cd772ad7858433d7d12888f7565`.
FreeDOS verified the archive and migrated the writable files with
`SPOOLGET /R`. The previous `ZSM` pair stayed on the card. The new
system obtained a DHCP lease and its clock was within one second of
the serial bridge.

On that build, the 6 MHz AT streamed 100 KiB through a kernel pipe
into two CF files in 3.42 seconds. The files held 65,535 and 36,865
bytes, with checksums `12032898` and `150668733`. The ATA counters
reported zero transfer errors.

A Telnet guest fetched and ran a GCC IA-16 test of `pathconf` and
`fpathconf`. The test checked the limits for a directory and both ends
of a pipe, and verified errors for missing files and closed descriptors.
It ran in 0.10 seconds and the guest removed the test program afterward.

The AT compiled `colcrt` in 4.65 seconds. Buffering its output cut the
time to write a 4,800-byte nroff preview to CF from 11.01 to 2.75
seconds. Both versions produced checksum `896546774`. The guest
removed the test files and the ATA counters showed zero transfer errors.

FreeDOS then verified the next release archive and migrated `/usr` to a
separate image. The AT booted `ZTPNET.COM /B:9600 /I:ZTPNEW.IMG` with
base source digest
`22bd2ad25be256acc40b9c1eb814690b9fc0a6d437f577d7a82315b231510cfa`.
Its clock was within two seconds of the bridge, and the preserved Lua
program still ran. The previous `ZPL` pair remained available to boot.

An unredirected `dd | split` pipeline wrote 100 KiB to CF in 3.43
seconds. A Telnet guest then ran `fetch | split` against a chunked HTTP
response from the bridge. It wrote 131,123 bytes in 13.94 seconds.
The host and guest agreed on all three checksums. The first two files
held 65,535 bytes each and the third held 53 bytes. Both runs reported
zero ATA transfer errors. The verification removed its temporary files.

The 6 MHz AT computed the SHA-256 digest of its 422-byte HTTP home page
in 4.93 seconds from a Telnet session. A second run after a native
`printf | colcrt` pipeline took 4.94 seconds. Both digests matched the
host's copy of the page, and the ATA counters showed zero transfer errors.

The AT booted the next release with `ZCQNET.COM /B:9600 /I:ZCQNEW.IMG`.
FreeDOS verified the transfer and `SPOOLGET /R` merged the writable
files. The previous `ZBQ` pair stayed available, and the Lua example
still ran from `/usr`. The clock was within two seconds of the serial
bridge. The AT ran the new `from` command, appended and extracted an
`ar` member, accepted piped input from `logger`, and compiled and ran
a C program using `strlcpy` and `strnlen`.

The same build read a byte at offset 65,536 from `/dev/zero` with `hd`
in 0.39 seconds. It streamed 100 KiB from `dd` through a pipe into two
CF files in 3.45 seconds. The ATA counters showed zero transfer errors.

The previous AT test booted `ZDUNET.COM /B:9600 /I:ZDUNEW.IMG`. FreeDOS verified
the incoming archive, and `SPOOLGET /R` retained the writable files from
`ZDTNEW.IMG`. The previous pair remains bootable. The server returned
HTTP 200, and a Telnet guest ran the retained Lua demo. On serial, a
script ran a nested `case`, reached word 35 in an expanded `for` list,
and retained 40 variables with 110-byte values.

The 6 MHz AT also compiled both parts of `dig` from C and queried A,
MX, and TXT records from a test resolver over the NE2000. The ATA and
NE2000 counters showed zero transfer errors and overruns. The test
removed its temporary programs and source files.

The AT also booted `ZDVNET.COM /B:9600 /I:ZDVNEW.IMG`. FreeDOS verified
the incoming archive and `SPOOLGET /R` retained the writable files.
The preceding loader and image remain available. The AT compiled and
ran a C program with sixteen arguments and ran a shell script using a
35-word list, a long function, and a redirected brace group.

Over Telnet, a guest used `cpio` to archive, list, and extract the home
directory's `hello.c`. Removing the temporary input copy before
extracting freed a slot in the guest's eight-entry home filesystem.
`cmp` and `cksum` confirmed the restored bytes. The same build served
the home page over HTTP and reported zero ATA transfer errors.

The AT now boots `ZEBNET.COM /B:9600 /I:ZEBNEW.IMG`. FreeDOS verified
the archive before the updater merged the writable files. The preceding
`ZEA` loader and image remain bootable. The kernel detected the 80287,
estimated the CPU at 6 MHz, and read the FAT16 partition through XTIDE.
The system clock was within two seconds of the serial bridge.

The new build created a 1 KiB temporary file under `/usr/tmp`, reported a
56-byte writable filename limit, and compiled a C program that verified
an unsigned file-scope `char` wraps from 255 to zero. The retained Lua
example ran, a guest logged in over Telnet, and HTTP returned the same
home page. The ATA transfer error and NE2000 overrun counters were zero.

On this build, a Telnet guest downloaded and compiled the updated
`gzip`. It compressed 12 KiB of documentation in 9.01 seconds with
`gzip -k` and encoded two copies as separate members in 17.66 seconds.
Both archives matched the checksums of the host-generated files. The
input and the first archive remained intact when the guest repeated
the named compression command.

The same AT rebuilt an encoder that updates the CRC in two 16-bit words.
It took 6.38 seconds for the 12 KiB file and 12.39 seconds for two members.
The archives had the same byte counts and checksums as the first run, and
the native executable shrank from 3,542 to 3,410 bytes.

The AT now boots `ZECNET.COM /B:9600 /I:ZECNEW.IMG`. The update
preserved the writable CF files and kept the preceding `ZEB` loader
and image available. A Telnet guest saw its UTC login time in `w`
and the idle seconds for the serial console. The installed `gzip -k`
created a 23-byte archive from 64 zero bytes. The AT rebuilt and ran
a C program that uses `<stddef.h>` and wraps an unsigned `char`.
HTTP returned the same home page after the restart. The NE2000 overrun
and ATA transfer error counters were zero.

A Telnet guest compiled `fsck_cf` and `hd` with the AT's native compiler.
The read-only checker verified the 127-sector kernel and all 16 directory
groups of the inactive rollback image in 3.81 seconds. `hd` read two
files as a single stream, including a three-byte window across their
boundary. Both commands exited with status zero.

The AT now boots `ZEDNET.COM /B:9600 /I:ZEDNEW.IMG`. The update copied
and verified the writable state and kept the `ZEC` loader and image for
rollback. The installed `fsck_cf` verified the inactive image. The installed
`hexdump` read across standard input and `/etc/passwd` in one stream. In a
new Telnet session, `w` showed the client's address and a dash for the
local console. HTTP returned the preserved home page byte for byte.
The NE2000 overrun and ATA transfer error counters were zero.

The ZEE update booted `ZEENET.COM /B:9600 /I:ZEENEW.IMG` from the `db6e8e8`
release build. The updater verified the archive, copied the writable
files, and kept the `ZED` boot pair available. The AT obtained its DHCP
lease and reported a clock within two seconds of the serial bridge.
HTTP returned the same 422-byte page after the restart. A new Telnet
session displayed the peer address and login time in `w`.

The AT verified all 127 kernel sectors and 16 directory groups in the
inactive `ZEDNEW.IMG`. Earlier, the checker with directory graph
validation also verified `ZECNEW.IMG` in 3.85 seconds. The serial console
passed `md5 -p`, a multi-input `hexdump`, `gzip -k`, and a native compile
using `<stddef.h>` and an `unsigned char` global. The final disk and
network counters showed zero ATA transfer errors and NE2000 overruns.

A Telnet guest ran a script that filled most of the 20 KiB shell
variable table with twelve 1,664-byte values. `getopts` updated the
nearly full table and nested shells restored the original values after
the next snapshot ran out of space. The script and its temporary
directory were removed after the check.

The AT now boots `ZEFNET.COM /B:9600 /I:ZEFNEW.IMG` from build `dcf4188`.
FreeDOS verified the archive and copied the writable state. The ZEE
boot pair remains available for rollback. The clock was within two
seconds of the serial bridge after DHCP and the one-time clock sync.
Telnet reported the new build ID, and HTTP served the same 422-byte home
page. The kernel reported zero NE2000 overruns and ATA transfer errors.

The serial console listed bundled tools under `/usr/bin` and found the
`fetch` manual in the read-only source index. The AT ran `md5 -x` and
used the native `bsd.prog.mk` rules to compile a test program, install it
under `/usr/local/bin`, and install its manual under `/usr/man/man1`.
The program ran by name and `man -w` found the page. The test files and
directories were removed afterward.

The ZEG update booted `ZEGNET.COM /B:9600 /I:ZEGNEW.IMG` from the
`d7faa0c` release build. FreeDOS verified the update and copied the
writable state. The ZEF and ZEE boot pairs remain on the card. DHCP
restored the lease, and the clock was one second behind the serial
bridge after startup. The kernel reported zero NE2000 overruns and
ATA transfer errors. HTTP served the same 422-byte page as ZEF.

On the serial console, `pathchk -p reports/today` passed and `man -w`
found the installed page. A Telnet guest completed `life` with Tab,
compared signed 32-bit integers with `test`, and generated and applied
a `diff -U0` patch in `/usr/tmp`. The patched file matched the new
file byte for byte.

On the same 6 MHz AT, a Telnet guest compiled both versions of the
native CF packer and compressed a 31,466-byte fixture from XTIDE CF.
The original took 521.00 seconds and the buffered version took 56.99
seconds. Both produced the same 28,047-byte file with checksum
`3257257400`. The kernel recorded zero ATA transfer errors and NE2000
overruns, and the guest removed the scratch directory afterward.

The ZEH update booted `ZEHNET.COM /B:9600 /I:ZEHNEW.IMG` from release
build `92fbfa2`. FreeDOS verified the archive and copied the writable
state. The AT checked the 127 kernel sectors and 16 directory groups
of the retained ZEG image. DHCP restored the lease, and the clock was
two seconds behind the serial bridge after startup. HTTP returned the
same 422-byte home page. The kernel recorded zero ATA transfer errors
and NE2000 overruns during the serial checks.

On the serial console, `expr` compared whole numbers above its
arithmetic range, and `zinfo` and `zrun` read the bundled story from
XTIDE CF. A Telnet guest applied a `diff -U0` patch, used exported
`MAKEFLAGS=-n` to print a recipe without running it, and confirmed
that `cp -p` preserved both executable and non-executable file modes.

A Telnet guest downloaded the optional FreeBSD 2.2.8 development tools
and ran them from writable CF on the 6 MHz AT. The macro processor
expanded a fixture with file inclusion and output diversions in 1.22
seconds. The formatter produced a 278-byte C file in 1.23 seconds,
matching the host output. Its in-place mode preserved execute permission
and kept an exact backup. The guest removed the test files afterward.
[BSD m4](../ports/m4/README.md) and [BSD indent](../ports/indent/README.md)

The ZEI update booted `ZEINET.COM /B:9600 /I:ZEINEW.IMG` from release
build `7879f51`. FreeDOS verified the update archive and copied the
writable files. That update kept the ZEH and ZEG boot pairs on the card.
DHCP restored the lease, the clock was one second behind the serial
bridge, and HTTP returned the previous 422-byte home page.

A Telnet guest ran a 43,653-byte executable directly and through
`execl`. It returned status 42 both times. On the 6 MHz AT, the
FreeBSD 2.2.8 `yacc` produced the classic split parser, header, and
state report in 33.58 seconds, with each file matching the host
reference checksum. It generated the compact native C parser in
13.22 seconds. The AT compiled that parser with `cc` in 2.89 seconds,
then evaluated arithmetic expressions and rejected a syntax error.
The kernel recorded zero ATA transfer errors and NE2000 overruns
during the test. [BSD yacc](../ports/yacc/README.md)

The FreeBSD 2.2.8 regular expression library's 25,440-byte test program
ran from the same CF system in 2.80 seconds over Telnet. It checked
captures, backreferences, input containing NULs, and errors on out-of-range
patterns. [BSD regex](../ports/regex/README.md)

The same AT ran the 36,302-byte `bsdsed` over Telnet. It applied a DOS
script with captured substitutions, branches, and character translation
in 0.61 seconds. A pipeline returned `at[286]`, and a separate substitution
preserved the expected bytes across CF sector boundaries. The kernel
recorded zero ATA transfer errors and NE2000 overruns.
[BSD sed](../ports/sed/README.md)

The next update booted `ZEJNET.COM /B:9600 /I:ZEJNEW.IMG` from release
build `0da2e0d`. FreeDOS verified the update archive, then copied and
verified the writable files. The ZEI and ZEH boot images remain on the
card. DHCP restored the lease, the clock was one second behind the
serial bridge, and HTTP served the same 422-byte home page.

Over Telnet, `awk -f` ran a multiline script, `mkdep` generated and
appended dependency rules, and native `cc` built a program from the
same sources. It returned status 42. The guest toggled an execute bit
and checked the numeric and symbolic modes with `stat`. WHOIS sent
`alpha 286 test` with CRLF framing to a local fixture and printed its
reply. The kernel recorded zero ATA transfer errors and NE2000 overruns.

A guest downloaded the Patchbay puzzle source and compiled it on the
6 MHz AT in 2.31 seconds. Running the 26-move solution through the
terminal program took 2.12 seconds. The final board reached all 16
tiles with zero open ends.

The ZEK update booted `ZEKNET.COM /B:9600 /I:ZEKNEW.IMG` from release
build `659987f`. FreeDOS verified the new image and migrated the writable
files. The ZEI and ZEJ boot images remain on the card. DHCP restored the
lease, the clock was two seconds behind the serial bridge, and HTTP
returned the same 422-byte home page.

A Telnet guest downloaded the 41,784-byte Almquist shell and built a C
test program on the AT. The shell ran a pipeline, command substitution,
redirection, and a here document. The C child read an exported variable
through `execve` and returned status 42. The script took 0.50 seconds.
The interactive prompt echoed and erased characters as expected. The
kernel recorded zero ATA transfer errors and NE2000 overruns.
The verified shell is installed at `/usr/local/bin/ash` and can be
started with `ash -i`. Its license files are in `/usr/local/share/ash`.
[Almquist shell port](../ports/ash/README.md)

The ZEL update booted `ZELNET.COM /B:9600 /I:ZELNEW.IMG` with the
process arena fix and an executable `/bin/sh`. FreeDOS verified the
archive and copied the writable state. The ZEK and ZEJ boot pairs
remain on the card. DHCP restored the lease and HTTP served the same
422-byte home page.

The native compiler built a process test in 2.66 seconds over Telnet.
The program took 0.64 seconds to run shell commands with `system`, read
a command's output with `popen`, and feed two shell processes through
open pipes. Both writers collected the expected exit status and output.
The FreeBSD 2.2.8 `dc` calculator ran a shell escape, then printed
2 to the 200th power and the square root of 2 to 20 decimal places.
BSD `m4` ran a shell command and reported its exit status 37 as `9472`
through `sysval`.
The kernel recorded zero ATA transfer errors and NE2000 overruns.
[Native process library](native-userland.md#compile-and-share-a-native-program)

Three simultaneous Telnet sessions ran interactive Ash processes.
Each process kept its own exported value while a fourth session listed
all three in `ps`. The kernel recorded zero ATA transfer errors and
NE2000 overruns at the end of the test.

The updated `/usr/local/bin/ash` ran a DOS-formatted script in 0.26
seconds. It handled a CR and LF split across reads and preserved the
standalone CR in a quoted string. Ash found the FreeBSD `cat`, `env`,
and `uname` executables in `/usr/local/bin`. The earlier shell remains
available as `/usr/local/bin/ash.prev`.

A GCC IA-16 program then used `execve` to launch a DOS-formatted
script through `/usr/local/bin/ash`. The interpreter received its
`-e` option, the program's argument, and the replacement environment.
The test returned status 37 in 0.33 seconds.

FreeBSD 2.2.8 `basename`, `dirname`, and `sed` passed checksums after
transfer and are installed in `/usr/local/bin`. Ash's pipeline from
`printf` to BSD `sed` selected `80286` in 1.46 seconds. The kernel
recorded zero ATA transfer errors and NE2000 overruns. The installation
ran over Telnet without restarting the AT.

The native `grep` counted 128 matches in a 15,552-byte file. With
512-byte reads, two runs took 3.62 and 3.63 seconds. The build that read
one byte at a time took 12.24 seconds on the same input. Ash ran the
installed `/usr/local/bin/grep` in a pipeline over Telnet.

With FreeBSD 2.2.8 `wc` installed, Ash ran a three-stage pipeline from
`printf` through `grep` to `wc -l`. It counted one line in 1.47 seconds.
The `wc -c` fast path reported all 36,466 bytes in the installed BSD
`sed` executable.

The updated Ash ran a 105-branch `case` in 0.63 seconds and passed the
file existence and string comparison tests over Telnet. The previous
build remains at `/usr/local/bin/ash.crlf`. FreeBSD `head` read the
first line of a pipeline. Inside Ash, `man -w ash` resolved the manual
installed at `/usr/man/man1/ash.1`.

The December 15 polling server booted from FreeDOS as
`ZEMNET.COM /B:9600 /I:ZEMNEW.IMG`. FreeDOS verified the release archive
and copied the writable files. The earlier `ZEL` boot pair remains on CF
and its kernel and 16 directory groups passed `fsck_cf -n`. The AT brought
up the NE2000 at `0x320` with DHCP, set the clock within one second of the
serial bridge, and served its home page over HTTP. The running base
source digest matched on the serial console and guest Telnet.
`357e8eec2c451e039fbaba39ebe24d7cf76d5060c9f32cece376c7511c1d8cad`

The 6 MHz AT ran `ash -c 'man ash | head -n 1'` without a diagnostic
after `head` closed the pipe. Native `cc` built a program that initialized
a global array from a string macro and returned the expected status 27.
The Lua demo file survived the update, the bundled text adventure ran,
and `vmstat -s` reported zero ATA transfer errors before `sync`.

A guest used `ee` to write and read back a file over Telnet. The new
interactive `ash` accepted word erase, line erase, and end of file, and
its `sort -n | uniq -c` pipeline counted repeated numbers. The four tools
were installed under `/usr/local/bin` without a reboot. The previous Ash
binary remains at `/usr/local/bin/ash.before-edit`.

SubC compiled the structure example on the 6 MHz AT in 7.27 seconds.
The native assembler built the executable in 2.80 seconds and the program
returned 42. The installed compiler then built a second example using the
include file under `/usr/local/share/subc`. The updated `ee` saved a file
in the guest home. The older editor on PATH was retained at
`/spool/bin/ee.previous`. [SubC build and example](../ports/subc/README.md)

The AT compiled two separate SubC modules in 2.24 and 1.89 seconds and
linked them with the native assembler in 2.61 seconds. The executable
returned 42. A second program opened a CF file, allocated and resized a
heap block, and printed `stdio: disk 0286`. It took 12.51 seconds to
compile and 5.11 seconds to assemble. The updated compiler and headers
were installed under `/usr/local` without a reboot. The preceding compiler
remains at `/usr/local/bin/subc.single`. `vmstat -s` reported zero ATA
transfer errors before the final sync.

The buffered SubC build compiled a file I/O and heap test in 4.87 seconds
and wrote 41 ATA sectors. The native assembler took 16.45 seconds. The
program filled a 2,300-byte local array, checked its stream state, and
returned 42. The updated compiler and headers were installed without a
reboot, and the prior compiler remains at `/usr/local/bin/subc.before-buffer`.

The split FreeDOS loader booted the compiler test image as
`ZENNET.COM /B:9600 /I:ZENNEW.IMG` on the 6 MHz IBM AT with 6,016 KiB of
extended memory. The compiler had 52,695 bytes of instructions, 6,848
bytes of initialized data, and 24,884 bytes of BSS. It compiled the
structure example in 0.96 seconds, and the native assembler produced
the executable in 6.60 seconds. The program returned 42, and the XTIDE
driver reported zero transfer errors.

The AT rebuilt SubC from all 13 C source files in 35 minutes and 33
seconds. The native assembler produced a 59,550-byte compiler that
matched a QEMU rebuild from the same inputs byte for byte. The AT then
used the rebuilt compiler and assembler to build the structure example
again. It returned 42, and the system reported zero ATA transfer errors.

The full XTIDE server from `make release-xtide DOS_SPLIT_SUBC=1` also ran
on the same AT. FreeDOS verified the update archive's CRC32 and the CF
image's kernel and writable directory. The test copy started with
`ZEONET.COM /B:9600 /I:ZEONEW.IMG`, alongside the earlier boot pair.
The packaged `subc` compiled its structure example in 1.25 seconds.
The native assembler took 6.66 seconds, and the example returned 42.
After DHCP, the clock was within one second of the serial host. HTTP
served the sample site, and a Telnet guest built and ran the C example
from its home directory. The AT synchronized its writable files and
reported zero ATA transfer errors during the installation checks.

A later SubC binary ran from a guest Telnet workspace on this image.
It compiled an example with `-D` and `-I` in 0.35 seconds, finding a
quoted header next to the source file and selecting the first of two
include directories. The native assembler took 4.85 seconds, the
program returned 42, and the machine reported zero ATA transfer errors.

A later SubC build evaluated `#if`, `#elif`, and `defined` on the AT
while compiling the example in 0.42 seconds. The resulting program
returned 42.

Over Telnet, `subcc` compiled and linked two C files in 16.34 seconds.
The command used an include directory and an output name containing
spaces. It returned a program that exited with status 42, and the
XTIDE driver reported zero transfer errors.

The GNU Autoconf 2.13 example ran over Telnet with `CC=subcc` on the
same 6 MHz AT. Configure measured two-byte integers and pointers and
wrote the Makefile in 116.91 seconds. The build took 22.27 seconds.
The original and staged executables both reported the configured value
286 and the measured sizes. The AT reported zero ATA transfer errors.

The December 15 update at commit `11f7664e` started with
`ZEPNET.COM /B:9600 /I:ZEPNEW.IMG`. FreeDOS verified the archive
CRC32 and the CF image before booting it. The earlier ZEO boot pair
remains on the card. The updated server obtained its DHCP address
and served the sample site. The serial clock check was within three
seconds of the bridge.

On this image, `subcc -c sample.c` took 6.57 seconds and `file`
identified the output as a SubC link object. Linking the object
took 14.46 seconds. The resulting program returned 42. A shell
command substitution captured both the driver diagnostic and its
exit status when asked for an unsupported option. The XTIDE error
count stayed at zero.

The same AT compiled the `getopt.c` module and the descriptor test
from commit `be1fdbb7` in a guest Telnet session. The linked parser
handled a cluster of options, an attached argument, and the option
terminator. The descriptor test wrote binary data, read it back,
and checked a file position of 40,000 bytes with `lseek32`.
It compiled in 4.59 seconds and linked in 14.86 seconds. The XTIDE
driver again reported zero transfer errors.

With the compiler from commit `80458f3e` in the guest's workspace,
Autoconf 2.13 used `subc -E` and found both `string.h` and `sys/stat.h`
on the AT. Configure took 121.20 seconds and the build took 23.33 seconds.
The program reported its two-byte integer and pointer sizes. A separate
program compiled from preprocessed source and verified `stat`, binary
I/O and 32-bit file seeking. The XTIDE error count stayed at zero.

The `a88433f5` release booted on the AT with
`ZEQNET.COM /B:9600 /I:ZEQNEW.IMG`. FreeDOS verified the archive and
the CF image before booting. The previous ZEP pair remains available.
The clock was within two seconds of the bridge, and the server served
the demo page over Ethernet.

A 65,535-byte split executable returned 42 from both `/mnt/dos` and
writable `/usr`. The test read a byte at the end of its code segment
and another in the final sector of initialized data. `tail -b +2`
returned the expected 65,023 bytes from the FAT copy. `find -mtime`
matched a file with a date set in 2001. `subcc` compiled the sample in
6.64 seconds and linked it in 18.07 seconds. The XTIDE driver reported
zero transfer errors during the checks.

On the same boot, a Telnet guest copied in the `subcc` driver from
`3660e515` and used the installed SubC and assembler. The two
`subcc -msplit -c` operations took 8.06 and 7.47 seconds. Linking
the objects took 24.38 seconds. The program had 1,316 bytes of code,
8 bytes of initialized data, and 10,000 bytes of BSS. It printed its
message and returned 42 in 0.08 seconds. The XTIDE driver reported
zero transfer errors.

On the 6 MHz AT, FreeDOS wrote its initial register frame starting at
offset `0xffe6` of a newly loaded COM program. The first loader for
the `39ae3895` release extended through `0xfff1`, so that frame
overwrote the end of its root signature. The 65,212-byte loader reserves 64 bytes
for the startup stack and booted the same CF image with
`ZESNET.COM /B:9600 /I:ZERNEW.IMG`. The earlier ZEQ boot pair remains on
the card. QEMU reproduced the failure and booted with the same fix.

The AT obtained a DHCP lease and set its clock within one second of
the serial bridge. It served the demo page over HTTP. On the serial
console, `subcc -E sample.c | grep struct` returned the preprocessed
declarations. Compiling a split object took 8.62 seconds and linking
it took 23.34 seconds. The program printed its message and returned
42, with zero ATA transfer errors.

A Telnet guest built `nc` from commit `31ce2af9` in 2.85 seconds. It
received the peer's last message, sent five bytes after the peer
closed its write side, and exited with status 0. With `-w 1`, it
exited with status 1 after 1.23 seconds when the peer stayed silent.
The ATA error count stayed at zero.

A Telnet guest compiled `getent` in 2.80 seconds. The executable had
2,060 bytes of code and 172 bytes of data. It read the local account,
group, host, protocol, service, and shell databases. A lookup for a
missing transport returned status 2, and the ATA error count stayed at
zero.

The AT compiled `jot` in 5.32 seconds over Telnet. It inferred ascending
and descending ranges from omitted operands, handled combined flags,
and kept the seeded sequence and fixed-width formatting. The XTIDE
driver reported zero transfer errors.

### Full XTIDE release with the updated command set

The packaged `84fc5e93` build booted on the 6 MHz IBM AT using
`ZETNET.COM /B:9600 /I:ZETNEW.IMG`. FreeDOS verified the transfer CRC,
and SPOOLGET verified the new image and merged the previous writable
files. The AT obtained its DHCP lease and its clock was within two
seconds of the serial bridge.

The bundled SubC compiled the example to a split object in 8.55 seconds
and linked it in 23.06 seconds. The program printed its message and
returned status 42. A Telnet login checked the installed `getent`,
`jot`, `ls`, and `tput` commands. The AT served the demo page over
HTTP with status 200 and recorded zero ATA transfer errors.

[Complete server rebuild instructions](rebuilding.md#rebuild-the-complete-server-shell)

### Standalone compiler from FreeDOS

On December 16, the 6 MHz IBM AT booted the pair from
`make dos-cf-split-xtide DOS_SPLIT_TOOLCHAIN=1` with 6,016 KiB of extended
memory. The XTIDE controller was at `0x300`, and the NE2000 was at `0x320`.
The pair was tested as `ZTCNET.COM /B:9600 /I:ZTCDEMO.IMG` on the DOS card.

```sh
srcmount
ash -c 'cc -M /usr/src/ports/subc/sample.c'
ash -c 'cc -o /usr/xtsample /usr/src/ports/subc/sample.c'
/usr/xtsample
echo $?
vmstat -s
```

`cc -M` printed the `sample.o` rule. The native driver used SubC and
mininasm to build the sample, which printed its message and returned
42. The drive reported zero ATA transfer errors.

The same AT booted the combined server and compiler release from
`make release-xtide DOS_SPLIT_TOOLCHAIN=1` using
`ZTFNET.COM /B:9600 /I:ZTFNEW.IMG`. FreeDOS verified the transfer and
`SPOOLGET /U` copied the writable state from `ZARGNEW.IMG`. A file
under `/usr/tmp` kept its checksum, and the earlier boot pair stayed
on CF. The native compiler produced the same dependency rule and the
structure example again returned 42. HTTP served the 422-byte home
page. A Telnet guest ran `cc -M` from Ash and found the bundled
`stdio.h`. The ATA driver reported zero transfer errors.

In QEMU, a split server with 1,261 source records completed
`buildworld` and `installworld`. The DOS and host repackers produced
identical images, and the rebuilt server booted, compiled C, and
served HTTP. Both repackers accept the kernel's 2,048-record limit.
