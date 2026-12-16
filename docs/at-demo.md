# IBM AT demo

Use the XTIDE server bundle on a bootable FreeDOS FAT16 card. Copy the
matching `286NET.COM` and `286NET.IMG` to the DOS drive. The standard
XTIDE bundle uses the controller at `0x300` and an NE2000 at `0x320`.
The packaged server requests a DHCP lease at startup. Edit
`/root/rc.conf` to configure a static address instead.
The packaged server sets the clock once after networking starts.
`ntpdate_flags` selects the server and optional port.
Use an isolated LAN for the passwordless demo accounts. See the
[DOS CF guide](dos-cf.md) for the card and serial setup.
[Serial transcript from the physical AT](ibm-at-transcript.txt)

## Boot and inspect the machine

If FreeDOS runs `CTTY COM1` at startup, open the host serial terminal
before powering on the AT. Keep its modem control signals asserted
until the DOS prompt appears. FreeDOS can report "device not ready"
on VGA if the AT's serial port sees no DSR when `CTTY` runs.

With the serial terminal set to 9600 baud, 8N1, start the loader from
the FreeDOS prompt. Leave the VGA display visible. Try one command on
the keyboard and the next over serial. Both use ttyv0 and show the
same prompt and output.

```dos
C:\286NET.COM /B:9600
```

```sh
uname -a
cat /etc/build-id
dmesg
meminfo
df -h
vmstat -i
iostat -I
ifconfig ne0
banner -w 40 286BSD
```

The boot report gives the CPU family, the 286 clock estimate, the
BIOS ROM model byte and date, the BIOS counts for floppy drives and
serial and parallel ports, the console port, the CF model and sector
count, the Ethernet address, and the coprocessor flag. If the video BIOS
reports its memory capacity through VBE, the VGA line includes it. A
valid video option ROM at `0xc0000` also gets a `vgabios0` line with its
byte length and CRC16.
The checksum uses CRC-16/CCITT-FALSE over the mapped ROM bytes.
[IBM option ROM layout](https://bitsavers.trailing-edge.com/pdf/ibm/pc/ps2/PS2_and_PC_BIOS_Interface_Technical_Reference_Apr87.pdf#page=173)

`meminfo` shows how much extended memory the BIOS reported and where the
process arenas are placed. `meminfo -s` repeats the login summary,
including the clock estimate when available. If `ne0` has no lease and
DHCP is available, run `dhclient` at the console, then check `ifconfig ne0`
again.

Compare `/etc/build-id` on the AT and in the emulator to identify the
installed base sources. It records a SHA-256 digest of the kernel and
base system sources and files from the read-only root image.

The split XTIDE build from `18af8dcf` booted on the 6 MHz IBM AT and ran
the bundled SubC sample. Ctrl-C stopped `make buildworld` during assembly
over serial and returned status 130. A separate Telnet check stopped an
assembler pass while a second guest session remained usable.
The follow-up build from `84bf82e6` also reported the active
`make buildworld` command and CPU time when Ctrl-T was pressed over serial.
The build from `f3df1773` preserved writable CF state during installation
and ran the bundled SubC sample on the same AT. A native `execv` test
accepted 320 bytes of arguments and returned an error for 321 bytes.

## Compile on the AT and serve a page

```sh
srcmount
diskctl io
time cc -o /spool/demo-hello /usr/src/usr.bin/hello/hello.c
/spool/demo-hello
diskctl io
mkdir -p /spool/www
write /spool/www/at-demo.txt Hello from an IBM AT.
```

Compare the two `diskctl io` reports to see the 512-byte sector transfers
performed by the driver while loading and compiling the C source.

To time a read from the DOS partition, run the following from a machine
booted from `286NET.IMG` on CF. The expected count is 256 complete
records and 131,072 bytes.

```sh
time dd if=/mnt/dos/286NET.IMG of=/dev/null bs=512 count=256
```

This command transfers 1 MiB through the character devices and measures
the cost of generating zero bytes and passing them through `dd`.

```sh
time dd if=/dev/zero of=/dev/null bs=512 count=2048
```

Use the address from `ifconfig ne0` in the next two commands, run on a
second machine. Log in to Telnet as `guest`.

```sh
AT_IP=192.0.2.10
curl "http://$AT_IP/at-demo.txt"
telnet "$AT_IP"
```

On the packaged server, open `pico notes.txt` in the guest session.
Ctrl-W finds text, Ctrl-O saves the file, and Ctrl-X returns to the shell.
The physical AT passed this test after FreeDOS copied the old writable
state to a new XTIDE image. The HTTP page matched its previous contents
byte for byte, and the kernel reported zero ATA transfer errors.
[AT console and Telnet output](ibm-at-transcript.txt)

Run `time sievebench 256` in the Telnet session. While it runs,
use `w` and `top -b` at the console to show both sessions and the running
workload. Run the same sieve on the modern host with the following commands
from the source checkout. Compare the checksum and elapsed time. Record the
host compiler options with the result.

```sh
mkdir -p build
cc -O2 -o build/sievebench-host ports/extra/sievebench.c
time build/sievebench-host 256
```

## Show the coprocessor and protected mode

```sh
time npxbench 1024
time npxbench -s 1024
/spool/bin/pmcheck
echo $?
dmesg | tail -n 1
```

On an AT with a usable 80287, the first benchmark identifies the x87
path. Both runs should print the same checksum. `pmcheck` confirms it is
in protected mode at privilege level 3 and attempts a privileged
instruction. Its exit status is 126. Enter a command in the second
session to show that the kernel and other login are still running.

An optional Dhrystone 2.1 binary measures an integer workload and checks
its results. Build it with GCC IA-16, copy `DHRY` to the DOS CF card, and
run `/mnt/dos/DHRY 30000` on the AT. The host build runs the same benchmark
on modern Unix. [Dhrystone build instructions](../ports/dhrystone/README.md)

### Measurements on the IBM AT

The video card identified itself as a Diamond SpeedSTAR Plus with BIOS
2.0. Its 32 KiB option ROM had CRC16 `0x6b78`. A FreeDOS probe measured
four independent 64 KiB banks in one plane, consistent with 1 MiB of
video RAM across four planes. The optional VGA cache used that plane
for read-only CF sectors in text mode. A repeated source checksum read
55 CF sectors with the cache enabled and 72 with it disabled.
[VGA cache measurements](cf-storage.md#experimental-vga-sector-cache)

The 6 MHz IBM AT launched 286BSD from FreeDOS on its XTIDE CompactFlash
card. The workloads ran over Telnet. The AT built `sievebench` and
`pmcheck` from the mounted source tree. The Dhrystone binary was built
with the GCC IA-16 options in the port instructions and its SHA-256
matched after transfer.

| Workload | Elapsed | Result |
| --- | ---: | --- |
| `sievebench 256` | 125.63 s | Checksum 512 |
| `npxbench 1024` | 0.41 s | x87, checksum 8598 |
| `npxbench -s 1024` | 0.45 s | Software, checksum 8598 |
| Dhrystone 2.1, 30,000 iterations | 29.23 s | 1,026 Dhrystones/s, validation passed |

In a later Telnet session, the guest compiled `cube.c` on the AT in
2.72 seconds. `time ./cube 32 > /dev/null` rendered one rotation in
0.62 seconds. With output redirected to a file, the AT and an arm64 Mac
produced the same 23,040 bytes and `cksum` value `1985600094`.
[IBM AT benchmark transcript](ibm-at-transcript.txt)

`mandel` draws a text Mandelbrot set with fixed-point arithmetic.
The AT and an arm64 Mac produced the same 3,200 bytes with `mandel 78 40 192`
and returned `cksum` value `3388763810`. With output sent to `/dev/null`,
the three native AT runs took 13.72, 13.72, and 13.71 seconds. The Mac's
`cc -O2` build averaged 0.311 ms over 4,096 renders in one process.
[IBM AT benchmark transcript](ibm-at-transcript.txt)

The same sieve built with `cc -O2` on an arm64 Mac also returned
checksum 512. `pmcheck` reported privilege level 3 and exited with
status 126. The Telnet session remained available afterward.
On the split CF build, `dmesg` records the last user fault with its
process ID and register values. The vector and error fields use
65535 when the kernel has no corresponding value.
The AT recorded vector 13 with error code 0 after `pmcheck`.

The Z86Q test image booted from the DOS CF card and detected 6,656 KiB
of memory, including 6,016 KiB above 1 MiB. A shell script on `/dos`
checked expanded case patterns, and the native compiler built and ran a
C program from the same directory. The AT served a JSON report from
`/cgi-bin/status` using `httpd` and `atinfo-json`. An HTTP client checked
the content type, the physical NE2000 MAC address, and the live memory
and spool counts. The CF driver reported zero ATA transfer errors.

The Z33X update preserved the writable state and booted from FreeDOS.
The shell ran a 31 KiB native executable from `/dos` and reported its
exit status of 77. A separate guest Telnet session ran `uname -a` and
found the `col(1)` manual in the read-only system tree. The ported
`col` reduced a backspace overstrike to its final character on the
serial console. The CF driver reported zero ATA transfer errors after
these checks.

The optional GCC IA-16 FTP client also ran on Z33X. One session
changed directories, listed the remote directory, downloaded a
217-byte binary file, uploaded a 24-byte file, and quit. Both files
matched the checksums at the other end of the transfer.
[FTP build and usage](ia16.md#open-an-ftp-session)

The Z58X update verified the release archive's CRC in FreeDOS and
merged the writable CF files into the new image. On the AT, the new
shell ran a continued pipeline from a DOS file and used `sed c` from
a DOS script. A relative executable path with input redirection ran
the 31 KiB test program and returned status 77. A separate Telnet
session logged in as guest, ran `uname -a` and found `col(1)`.
`vmstat -s` reported zero ATA transfer errors. The Z33X loader and
image were retained for rollback.

The Z61P update preserved the Z58X rollback image and verified the
release archive and image copy in FreeDOS. A script on `/dos` passed
pipeline input to a parenthesized command list, ran a nested pipeline,
and formatted a table with `column -t`. A guest Telnet session verified
the build ID and found `column(1)`. The relative 31 KiB executable test
returned status 77, and `vmstat -s` reported zero ATA transfer errors.
FreeDOS removed one obsolete test image, `Z74NEW.IMG`, after its header,
size, and absence from the boot files were checked. After the update,
`df -k` reported 25,408 KiB available on `/dos`.

The Z63D update preserved Z61P for rollback. FreeDOS verified the
archive CRC and the copied image, then merged the writable CF state.
On the AT, the native shell passed input through a multiline case
pipeline and `cc` built a program with `-DDEMO286=286`. Relative
execution of the 31 KiB DOS file returned 77. A guest Telnet login
verified the build ID and found `column(1)`. `vmstat -s` reported zero
ATA transfer errors. FreeDOS removed the obsolete `ZSTBSD.IMG` after a
check of its header, size, and the boot files. `df -k` reported 25,280 KiB
available on `/dos` after the update.

The separate Z64K image booted with 106 free `/spool` slots and loaded
bundled commands from `/usr/local/bin`. On the physical AT, a script
generated by GNU Autoconf 2.13 detected the native compiler, updated
its cache, and wrote a Makefile through `config.status`. Native `make`
ran `cc -DBSD286_DEMO=286 -o buildhello hello.c`, and the resulting
program printed `Configured value 286`. `chmod -x` blocked execution
with status 126 and `chmod +x` restored it. The run recorded zero ATA
transfer errors. A separate guest Telnet login verified the build ID,
the packaged commands, and the `chmod(1)` manual.

FreeDOS kept the Z63D and Z61P images available for rollback. The
separate image fit in the existing free space. After the update,
`df -k` reported 13,184 KiB available on `/dos`.

For Z65R, FreeDOS downloaded the loader and image directly to CF.
Both passed CRC32 verification before `Z65RNET.COM /B:9600 /I:Z65RNEW.IMG`
booted the new build. A cold restart through the AT's PDU outlet brought
FreeDOS back after the warm reboot failed to return to its serial prompt.
The Z64K, Z63D, and Z61P rollback pairs remained on CF.

The 6 MHz AT started with 104 free `/spool` slots. It reran Autoconf,
built and executed the sample, and ran `make -f recursive.mk`. The child
recipe printed `Recursive build mode child`, then the parent printed
`Back in all`. `vmstat -s` counted 52,722 ATA sector reads and 263 writes
with zero transfer errors. A separate Telnet login verified build ID
`11305bcca46c0c22e29e2d95c041d592d331f2254788149c34d4d5f8747275b8`
and 1,088 KiB available on `/dos`.

On the same build, a native compilation of `m4` produced 3,272 bytes
of code. Swapping a stopped instance of that executable out wrote 12
sectors. Swapping the bundled `/usr/local/bin/m4` out wrote five sectors
because the kernel could read its code back from the CF catalog. Both
processes showed `W` in `jobs` and recovered their macro definition
after `fg`. The test recorded zero ATA transfer errors.

FreeDOS verified the Z66D loader and image before starting
`Z66DNET.COM /B:9600 /I:Z66DNEW.IMG`. It deleted the obsolete
`Z33XNEW.IMG` after checking the image header, size, and DOS startup
files. The Z65R, Z64K, Z63D, and Z61P rollback pairs remained on the card.
After boot, `df` reported 1,024 KiB available on `/dos`.

On Z66D, `dmesg` reported that the keyboard controller enabled A20.
Native `make depend` recorded the sample's local and system headers.
The program printed `Header version 7`, then printed `Header version 11`
after a header edit and rebuild. An invalid include preserved the
previous `.depend`. The run recorded zero ATA transfer errors, and
an independent guest Telnet login checked build ID
`3c4e7d683a41448fb110df3163c961e626aef18f406bab97254e3e6977a8ae9b`.

The AT also set its clock with `ntpdate` against a local test server.
With the source file's timestamp fixed, `make -q` reported the program
current, then returned 1 after an edit to the header alone. Rebuilding
produced `Header version 19`. The ATA error count stayed at zero.

The native assembler completed the server compiler's symbol layout on
the AT in about 28 minutes. Its `cksum` result was `2598612059 16824`,
matching QEMU with the same sources and input map. `vmstat -s` counted
one stray PIC interrupt while the assembler was running and zero ATA
transfer errors.

`banner -w 24 BSD | cksum` reported `1519452241 562` on the AT,
matching the FreeBSD 2.2.8 banner output with CF line endings.

In a serial console test, the AT fetched `primes.c` over HTTP, verified
its checksum, and compiled it with the native `cc`. Generating the 49
primes from 65000 through 65535 into a CF file took 0.54 seconds. The
result matched the host reference checksum of `3584142803 343`.

The AT also compiled `awk` and `split` from C sources transferred over
FTP. The serial console reported 4.82 seconds for `awk` and 3.31 seconds
for `split`. The resulting `awk` printed `IBM AT 0 0` from a `BEGIN`
rule. `split -a 2 -d -b 2` produced three files that rejoined to the
original six bytes.

The AT built `zcat` in 3.65 seconds. It expanded a 10,025-byte `.Z`
file into 48,000 bytes in 7.33 seconds. `cksum` reported `4213467257`,
matching the original file.

The native compiler built `join` in 5.09 seconds. The AT joined a
34,513-byte CF input in 18.54 seconds and printed all four matches
from a duplicate-key group past byte 32,768.

The AT built the CF version of `dd` from the mounted source tree.
On the serial console, it copied 2,048 complete 512-byte records from
`/dev/zero` to `/dev/null` in 3.12 seconds. It reported 1,048,576 bytes
transferred. A later run on the updated server took 3.08 seconds.
Reading one MiB from the boot image on the DOS CF partition took
10.61 seconds, about 97 KiB/s, with zero ATA transfer errors.
With the updated `dd`, the same CF read took 10.48 seconds with 512-byte
blocks and 9.09 seconds with 16 KiB blocks. Copying one MiB from
`/dev/zero` to `/dev/null` took 3.15 and 0.45 seconds, respectively.

The GCC IA-16 OpenSSL AES benchmark encrypted 65,536 bytes in
8.60 seconds on the AT. The final ciphertext block was
`76fef326738cfefa4fad3e070e319dc5`, matching the Mac and both emulators.
[AES benchmark build instructions](ia16.md#benchmark-openssl-aes)

The native compiler built both SHA-256 versions on the 6 MHz AT. Each
version hashed the same 6,959-byte source file twice. The previous
version took 70.33 seconds per run and the updated version took 54.45
seconds per run. All four digests matched the hash computed on the
development host.

With 256-byte input reads, `sha256` hashed a 4,097-byte CF file in
32.63 seconds on each of two runs. The installed build took 33.76
seconds on each of its two runs. Both builds matched the host digest.
The buffered build also hashed the same bytes through a pipe.

The AT served seven concurrent Telnet logins on `ttyp0` through
`ttyp6` while the serial console remained usable. An eighth connection
did not reach the login prompt. After the last guest logged out, a new
operator session took `ttyp6` and reported its own login environment.

A native test process opened `/etc/hosts` and read its first byte. After
it was stopped and swapped out on the AT, `ps` showed `W` and `top`
showed `SWAP` with zero resident memory. Resuming the process restored
its open file position and let it read the next byte. `swapctl` reported
four 512-byte sectors written and the same four sectors read back.

FreeDOS refreshed the bundled tools in a new CF image using
`SPOOLGET /R`. After boot, `sha256`, `tar`, and `untar` matched the
release checksums, and the previous boot pair stayed available. The AT
used `tar -zxf` to extract a 118 KiB archive with correct member checksums.
The command returned an error for the same archive with a damaged gzip
trailer. The driver reported zero ATA transfer errors.

The 6 MHz IBM AT compiled `gzip.c` with its native compiler. It compressed
a 9,612-byte text sample to 1,492 bytes in 4.94 to 4.95 seconds across
three timed runs. A host gzip decoder recovered the original bytes from
the file sent back over Telnet.

The CF-backed `gunzip` decoded a 33,026-byte stream with a 32 KiB
back-reference on the AT and on the DOSBox-X 80286 model with zero
extended memory. Both decoder builds produced the host checksum on
the AT. Across three CRC-only checks per build, the median was 6.28
seconds with CF history and 5.37 seconds with extended RAM history.
`vmstat -s` counted 82 ATA sector reads and 130 writes per CF-backed
check, and 79 reads and zero writes per RAM-backed check.
[Decoder builds](ia16.md#decompress-gzip-archives)

The AT compiled the HTTP client and resumed a 65,535-byte file from a
32,769-byte prefix in 2.14 seconds. The result matched the host checksum.
An earlier response with the wrong start offset returned status 1 and
preserved the prefix's length and checksum.

The GCC IA-16 `unzip` listed and streamed members on the AT. It
verified a 160 KiB deflated member with a data descriptor in 18.93
seconds and returned status 1 for the same member with a damaged CRC.
The driver reported zero ATA transfer errors.

The next FreeDOS update booted the new image and preserved the prior
boot pair. From a file on the DOS partition, a shell script verified
attached input redirection, a native C reader sharing the descriptor's
position, `head` and `tail`, and descriptor close. The same boot also
passed `md5 -q -s abc` and `less -F`. `dmesg` reported the 6 MHz 80286,
80287 and NE2000 MAC address `00:40:c7:22:15:5a`.

GCC IA-16 builds of the original FreeBSD 2.2.8 `fold` and `colrm` ran on
the same AT after their CompactFlash copies passed `cksum`. `fold`
reopened stdin for two files and wrapped both at three columns. `colrm`
removed columns 2 through 4 from `abcdef` and printed `aef`.
The original `uniq` counted `one` and `ONE` together with `-ic`.
The AT also ran the GCC IA-16 termcap, C locale, and IPv4 resolver
checks from CF.

The AT compiled `colrm`, `expand`, and `xargs` in a guest Telnet
session. `colrm` removed two columns from a 40,004-byte CF input and
piped the remaining 40,002 bytes to `cksum` in 14.52 seconds.
`expand` used stops at columns 2, 5, and 7. `xargs` kept a quoted
argument intact across two reads. The kernel reported zero ATA errors.
[GCC IA-16 build instructions](ia16.md)

On the server build, the AT ran the GCC IA-16 Z-machine interpreter's
instruction test from CF. It also played the opening of the archived
Zork I story from the DOS partition. The interpreter displayed West of
House, opened the mailbox, and showed the leaflet in the inventory.
[Zork I story](https://github.com/historicalsource/zork1/blob/master/COMPILED/zork1.z3)
[Story license](https://github.com/historicalsource/zork1/blob/master/LICENSE)
[Interpreter build instructions](rebuilding.md#build-the-extended-z-machine-interpreter)

The AT compiled the native HTTP server
and served `/cgi-bin/status?format=html` over its NE2000. The page
reported the 80286 CPU and identified the InnoDisk CF drive with its
device name escaped for HTML. The temporary HTTP server ran on port 8081.

The 6 MHz AT compiled `life` in 3.06 seconds and animated a glider over
Telnet. Reusing the overlapping neighbor counts cut the median time for
16 generations from 9.66 to 3.82 seconds across three runs each. Both
versions produced the same 559-byte output and checksum. The kernel
reported zero ATA transfer errors during the comparison.

## Compile a configured program on the AT

The physical AT ran the original generated GNU Autoconf 2.13 `configure`
from `/usr/src/examples/autoconf`. It detected the native C compiler and
created the Makefile. The script printed warnings for unsupported signal
traps and continued. `make` built the program, and `./buildhello` printed
`Configured value 286`. Follow the README in the example directory to
repeat the build in writable storage.

The AT also served the sample `/usr/www/index.html` page over its NE2000.
A guest logged in through the browser relay, ran `make` and `./hello` in
the guest home, and removed the executable with `make clean`.

The `ZMONET.COM` and `ZMONEW.IMG` update preserved the writable CF files
and left `ZNRNET.COM` and `ZNRNEW.IMG` available. The AT received a DHCP
lease, synchronized its clock, and accepted a guest Telnet login.
The guest searched its README with `rgrep` and ran all three `awk`
rule types in a pipeline. `install -C -m 644` removed execute permission
without changing the file contents, and `chmod 755` restored it.
The kernel reported zero ATA transfer errors and zero NE2000 overruns.

The IBM AT later started `ZCTNET.COM /B:9600 /I:ZCTNEW.IMG` after
FreeDOS verified CRC32 `C87DF776` and `SPOOLGET /U` copied the writable
state. The previous `ZMONET.COM` and `ZMONEW.IMG` pair stayed on CF.
The build identified the 6 MHz 80286, 80287, 6,016 KiB of extended RAM,
XTIDE at `0x300`, and serial at `0x2f8`. It started the server on the
NE2000 at `0x320`, served the root console at 9600 baud, and accepted
a guest Telnet login. The clock showed `2026-12-13 07:09:43 UTC` at boot.

The next polling build booted as `ZUDNET.COM /B:9600 /I:ZUDNEW.IMG`.
FreeDOS `SPOOLGET /R` refreshed the bundled programs and kept local
files, including the 422-byte home page and the installed `gsort`.
The previous `ZCT` pair stayed on the CF card as a recovery option.
The AT served the same home page over HTTP and the native TFTP daemon
on port 69. A swapped-out `syslogd` stayed on disk through traffic to
another port and paged in to log a datagram sent to port 514. Both
checks completed with zero ATA transfer errors.

The AT then booted `ZGDNET.COM /B:9600 /I:ZGDNEW.IMG`. The writable
copy retained the home page and `gsort`, and the two prior boot pairs
remained on the card. The new image served six rounds of commands with
three concurrent Telnet logins. The installed `gopherd` served the
sample under `/usr/gopher`, and both the menu and article matched the
original files over Ethernet. The Gopher client also fetched them
over loopback.

The AT booted `ZHMNET.COM /B:9600 /I:ZHMNEW.IMG` after FreeDOS verified
the update archive and refreshed the CF image. The prior `ZGD` pair
stayed available. The web page and Gopher menu kept their checksums.
A Telnet guest compiled a memory test in 0.79 seconds. It filled and
verified 55,000 heap bytes, checked that a forked worker had a private
copy, and exited in 1.42 seconds. The same session rendered the HTTP
home page with `htmltext` and ran `jot -w 'part-%03d' -s , 3`.

In another guest Telnet session, `cc` built `quiz` into a 2,793-byte
executable in 3.20 seconds. It accepted a corrected answer at the
terminal and read the bundled questions from CF. On an image with the
game installed, run `quiz purpose command` to play.

On the 6 MHz AT, buffered `diff -u` reduced the time to produce a
14,231-byte patch from 39.07 to 5.42 seconds. ATA sector writes fell
from 28,349 to 390. Both runs produced identical bytes and reported
zero ATA transfer errors. The inputs were 7,356 and 6,729 bytes.

With two sorted files totaling 48,102 bytes, buffered `comm -12`
produced the same 9,624-byte result in 7.07 seconds, down from 27.12.
The measured intervals used 5,116 system calls and 187 ATA sector
writes, down from 64,888 calls and 358 writes.

Buffering `hd` input on the AT cut the median time to dump a 65,535-byte
file to `/dev/null` from 3.64 to 2.09 seconds. The measurement intervals
counted 6,118 and 1,386 system calls respectively. Verbose dumps of the
first 8,193 input bytes both produced 41,035 bytes with the same checksum.

For a calendar file with 450 dated entries, block I/O reduced the
reminder run from 43.60 to 4.24 seconds. Both runs wrote the same
4,658 bytes, and ATA sector writes fell from 9,317 to 112.

With a 31,548-byte input, buffered `rev` produced the same
31,444-byte output in 5.41 seconds, down from 22.63. ATA sector writes
fell from 1,748 to 903.
The AT also compiled `ident` and matched the expected output for three
RCS tags in a binary fixture, including a 256-byte tag.

In a guest Telnet session, the native compiler built `ctags` in 3.84
seconds. The 3,211-byte executable indexed a C fixture in 0.32 seconds.
Its sorted tags for two functions and two macros matched the host output.

The AT ran a 22,968-byte Lua 1.0 interpreter with software floating point.
The script used a table and a function to print `2.5` and `sum = 286`.
The shell reported `real 0.56`. A Telnet guest compiled the CGI launcher
and served a Lua page with the request method and query string. The
same endpoint handled HEAD, and the ATA driver reported zero transfer
errors. [Lua build](ia16.md#run-lua-10) [Guest CGI](dos-cf.md#guest-cgi-programs)

## CompactFlash update on the IBM AT

The staged XTIDE update on the 6 MHz AT booted from FreeDOS with
`ZLQNET.COM /B:9600 /I:ZLQNEW.IMG`. `SPOOLGET /R` copied and verified the
new image while preserving the writable volume. The previous boot pair
remained available as `ZTPNET.COM /B:9600 /I:ZTPNEW.IMG`.
The new build reported base source digest
`694ba762351d3f4b63ea1b5fefb6aafb6bc38937b6c06e8f031be06ac0543128`
on serial and Telnet. It obtained the NE2000 lease and set the clock at
boot, then served the home page over HTTP. `w` showed the serial console
idle while the Telnet guest ran the command.

A streamed 100 KiB split took 3.39 seconds and both output checksums
matched. Native `tar` restored a shell script's execute permission.
Running the restored script by its relative path printed the length of
its 304-byte quoted assignment. The retained Lua interpreter ran its
existing demo, and the ATA counter showed zero transfer errors.

The next XTIDE build booted as
`ZAQNET.COM /B:9600 /I:ZAQNEW.IMG` after FreeDOS verified the archive
and copied the writable files. The ZLQ boot pair remains on CF. The
new base source digest matched on serial and guest Telnet.
`a5fa29d235fb547519d1b3ba3ab0fb62b5018c34266c5235de2143874c28c2a1`

The serial console generated a tag index for `/root/hello.c` and
`vi -t main` opened the file with the cursor on line 3. Native `tar`
restored an executable script that printed its 304-byte quoted value's
length and retained spaces in a multiline assignment list. The 100 KiB
pipeline took 3.42 seconds and returned the same two checksums.
The retained Lua interpreter ran, DHCP renewed the address, and the
clock was within two seconds of the bridge. HTTP returned 200, the ATA
counter showed zero transfer errors, and the console synced the CF.

A Telnet guest fetched the source of `mtree` over HTTP and built it in
2.81 seconds. The native executable described a test tree in 0.32 seconds,
including an eight-byte file with a space in its name. A directory-only
run listed both directories. The guest removed the temporary files and
the ATA counter still reported zero transfer errors.

The 6 MHz AT also ran both versions of `hd -s 65536 -n 1 /dev/zero`.
The old version took 22.91 seconds. Reading skipped bytes in 512-byte
blocks took 0.36 seconds and returned the same byte and offsets. The
new version also dumped 65,537 bytes with the correct final offset.
Both runs reported zero ATA transfer errors.

The next staged XTIDE test booted `ZBQNET.COM /B:9600 /I:ZBQNEW.IMG`
from FreeDOS. PKUNZIP unpacked the verified archive and `SPOOLGET /R`
copied and checked the writable state. The `ZAQ` boot pair stayed on
the card. The running system reported source digest
`f69ab60735d4d675c052151dcd6d1ca358269dc20653d69010958ebf29a86dd7`
over serial and Telnet. Its clock was one second behind the bridge.

On the serial console, `file` recognized PKUNZIP as a DOS MZ executable,
and `od` read ranges from that file and from a pipe. The 100 KiB write
pipeline took 3.37 seconds and returned the expected two checksums.
The console also verified `vi -t`, the retained Lua demo, and restoration
of an executable script with `tar`. The driver reported zero ATA transfer
errors. A guest logged in over Telnet and the home page returned HTTP 200.

The guest compiled both versions of `lam`. Joining two files into
29,900 bytes took 24.31 seconds with the old version and 6.78 seconds
with block input and output. The ATA write count fell from 5,254 sectors
to 664. Both results had checksum `606592678`. The guest removed the
test files afterward.

The December 14 update grew the server image from 12 MiB to 14 MiB.
FreeDOS verified the archive, and `SPOOLGET /R` copied and verified
the writable state. The AT booted `ZDTNET.COM /B:9600 /I:ZDTNEW.IMG`.
The `ZDS` and `ZDR` boot pairs remained on the CF card for rollback.
The new image mounted writable `/usr` and the read-only source tree,
obtained its DHCP lease, and reported a clock within one second of
the serial relay. Native `cc` built a test that checked all sixteen
arguments, including the program name. The shell also expanded `${15}`
in a script. HTTP served the demo page, and a Telnet guest ran the
preserved Lua demo and found its Wumpus file. `df` reported 7 MiB
for writable `/usr`. The ATA driver reported zero transfer errors.
[Serial transcript](ibm-at-transcript.txt)

The next verified XTIDE release booted as
`ZDWNET.COM /B:9600 /I:ZDWNEW.IMG`. The `ZDV` boot pair stayed on the
card. FreeDOS verified the ZIP's CRC32 before extracting it, and
`SPOOLGET /R` verified the copied image before merging its writable
files. The AT obtained its DHCP lease, and its clock was within two
seconds of the serial bridge. A Telnet guest ran the packaged `cube`
and `ul`, reached the same cube checksum as the Mac, and used the
retained Lua demo. The writable `mtree` manual matched the new
read-only copy byte for byte. HTTP returned 200 and the ATA driver
reported zero transfer errors.
[Serial and Telnet transcript](ibm-at-transcript.txt)

The AT booted the next verified release with
`ZDXNET.COM /B:9600 /I:ZDXNEW.IMG`. The `ZDW` pair remains available
for rollback. The new image mounted writable `/usr` and the DOS card,
obtained its DHCP lease, and set the clock within two seconds of the
serial bridge. It kept the existing Lua demo and syslog history. Native
`cc` built the sixteen-argument test, and `/lib/cpp`, `gzip`, and `fetch`
were available from the new system. The standard HTTP page returned 200.

A Telnet guest then compiled the optional `httpfiles` server in 4.63
seconds and ran it on a separate port. It served an exact 65,535-byte
file, answered `HEAD`, and rejected an out-of-range request with 416.
It served the remaining 32,766 bytes from offset 32,769 in 2.09 seconds.
The ATA driver reported zero transfer errors.

A guest also compiled `expr` and `expr-match` in 4.66 and 2.83 seconds
respectively. Its basic regular expression extracted a configure option
value in 0.27 seconds and passed arithmetic and fallback tests over
Telnet.

A Telnet guest built both versions of `m4` on the 6 MHz AT. Expanding
a 29,927-byte file with output sent to `/dev/null` took 24.54 seconds
before buffering and 12.82 seconds after it. The corresponding
`vmstat -s` samples counted 42,659 and 7,767 system calls. Both programs
produced the same 33,800-byte output, and the driver reported zero ATA
transfer errors. [Telnet transcript](ibm-at-transcript.txt)

The AT booted `ZDZNET.COM /B:9600 /I:ZDZNEW.IMG` after FreeDOS
verified archive CRC32 `A24332BF` and `SPOOLGET /U` copied the writable
state from `ZDYNEW.IMG`. Both the `ZDY` and `ZDX` boot pairs stayed on
the card. The new build answered HTTP and accepted a Telnet login.
At the serial console, `set -C` preserved an existing file and `>|`
replaced it. Native C compiled a program using `<limits.h>` and printed
`8 -32768 65535` for `CHAR_BIT`, `INT_MIN`, and `UINT_MAX`.
The date parser returned `4294967295` for `2106-02-07 06:28:15` UTC.
The ATA driver reported zero transfer errors.

The AT now boots `ZEANET.COM /B:9600 /I:ZEANEW.IMG`. FreeDOS verified
archive CRC32 `BCE85A74`, and `SPOOLGET /U` copied and verified the writable
state from `ZDZNEW.IMG`. The previous pair remains on the card. The new
build returned HTTP 200, accepted a Telnet guest login, and compiled and
ran a C program using `<stddef.h>`. The ATA driver reported zero errors.
`diskctl partitions` reported a bootable FAT16 partition starting at
sector 63 and spanning 1,008,945 sectors on the 512 MB XTIDE card.

A Telnet guest timed two native `m4` builds on the same 6 MHz AT.
Each read a template that included a second file twice through a parent
include. With output saved to CF, the original took 10.64 to 10.67 seconds.
Buffering each input stream cut the time to 4.50 to 4.54 seconds and the
measured system calls from about 21,200 to 3,160. Both produced the same
15,388 bytes, and the drive reported zero transfer errors.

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
