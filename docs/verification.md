# Verification

```sh
make test
make test-console
make test-286
make test-build
make test-deep
make test-cf
make test-cf-boot
make test-cf-286 CF_SPLIT_SHELL=1 CF_WIDE=1 DOSBOX_BOOT_CYCLES=1200
BSD286_TEST_DHCP_LEASE=1 make test-cf-server CF_SPLIT_SHELL=1
BSD286_TEST_NETMASK=1 make test-cf-server CF_SPLIT_SHELL=1
BSD286_TEST_HOSTNAME=1 make test-cf-server CF_SPLIT_SHELL=1
BSD286_TEST_TRACEROUTE=1 make test-cf-server CF_SPLIT_SHELL=1
BSD286_TEST_UDP_SOCKET=1 make test-cf-server CF_SPLIT_SHELL=1
make test-cf-telnet-capacity
make test-vt-swap
make test-ata-recovery
make test-freedos-source FREEDOS_IMG=/path/to/x86BOOT.img
make test-guest-freedos test-freedos-286 FREEDOS_IMG=/path/to/x86BOOT.img
make test-dos-spoolget FREEDOS_IMG=/path/to/x86BOOT.img
make test-dos-spoolpack FREEDOS_IMG=/path/to/x86BOOT.img
make test-freedos-286-build FREEDOS_IMG=/path/to/x86BOOT.img
BSD286_BOOT_DOSBOX=dosbox-x make test-native-kernel FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-server FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-server-runtime FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-xtide-runtime FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-server-admin FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-xtide-admin FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-server-shell FREEDOS_IMG=/path/to/x86BOOT.img
make test-native-server-selfhost FREEDOS_IMG=/path/to/x86BOOT.img
make test-cf-update
make test-httpd
make test-tftpd
make test-irc
make test-gopher
make test-gopherd
make test-fingerd
```

The main QEMU network smoke test uses Ethernet frames over an inherited
socket. It exercises multiple Telnet logins,
session isolation, job control, ICMP in both directions, shared files,
pipes, device logs, native program sharing and execution, and reconnect.
The split-shell CF server checks the NE2000 receive status at each PIT
tick with NIC interrupts masked. It checks the ring directly every
eight ticks and resumes it on the next tick when the receive budget is
used up. In QEMU, a boot and five seconds at the idle prompt made 76
receive-ring reads, down from 589. Both builds served 12 HTTP requests.
[DP8390D interrupt status register](https://bitsavers.trailing-edge.com/components/national/_dataBooks/1992_National_Local_Area_Network_Databook.pdf#page=159)

When the NE2000 reports a full receive ring, the driver stops the adapter
for at least two full PIT intervals before restarting it. The server keeps
its TCP connections and counts the event in `vmstat -s`. With the overrun
status forced once in QEMU, an open HTTP request and four subsequent
requests completed. [DP8390D receive-ring overflow](https://www.alldatasheet.com/html-pdf/8365/NSC/DP8390D/374/9/DP8390D.html)

The IRC test uses a loopback listener and compiles the client inside
the 1 MiB server guest.

The Gopher fixture splits menu and document delimiters across TCP
transfers, checks exact binary data, and verifies that a truncated text
reply exits with an error. The IBM AT compiled the same client in 2.32
seconds and retrieved a menu and fragmented text over Ethernet.
[Gopher, RFC 1436](https://www.rfc-editor.org/rfc/rfc1436.html)

The Gopher server fixture checks the configured menu, text line endings,
binary data, rejected paths, and a new request after an idle connection.
The IBM AT compiled it in 3.04 seconds and served exact text and a
717-byte binary file over its NE2000.

The Finger server fixture checks blank and named queries, fragmented
`/W` queries, CRLF text replies, and a new query after an idle client.
The IBM AT compiled it in 3.27 seconds and served both sample profiles
over the NE2000.

The IA-16 Z-machine interpreter wrote a 198-byte transcript on the IBM
AT from a Telnet session. The test checked screen and transcript
selection, the original case of edited input, and refusal to overwrite
the recording. Zork I paused and resumed logging and restored a saved
inventory in QEMU and on the DOSBox-X 80286 model.
Both emulators checked nested memory output, byte counts, ZSCII
newlines, and rejection of tables that overrun dynamic memory.

The `find -newer` checks compare dates and times on writable `/usr`
and FAT files, including nested FAT directories and references from
either filesystem. They also cover equal timestamps, missing
reference timestamps, and NUL-delimited pipeline output.

The TFTP daemon test compiles the server in the guest and checks port 69
handoff, access by basename, wrong transfer IDs, retransmission, and an
empty final block after exact file data. The IBM AT compiled the daemon
in 3.97 seconds and served the same 1,024-byte test file on port 6969.
[TFTP, RFC 1350](https://www.rfc-editor.org/rfc/rfc1350.html)

Blocking UDP receivers sleep until their socket has a datagram or loses
its bound interface address. In a five-second, 503-tick QEMU comparison
with one idle `syslogd`, context switches fell from 1,009 to 4 and system
calls fell from 2,069 to 1,566. The socket tests verify that `syslogd`
stays swapped out through traffic to another port, pages in for its own
datagram, and that DHCP expiry releases a receiver bound to the old IP.

A blocked TCP `accept` stays swapped out through the first SYN and
pages in when the handshake finishes. Three five-second QEMU samples
with an idle `timeserver` recorded 1,009 to 1,011 context switches before
the change and four per sample afterward. DHCP expiry also wakes a TCP
`accept` bound to the old address. The native assembler linked the
updated XTIDE loader in 65,010 bytes.

A native stream blocked in `read` wakes for its data, a peer FIN, or a
reset. The socket test swaps the reader out and verifies that input on
its other connections leaves it on disk. Three five-second QEMU samples
with one idle connected reader recorded 1,007 to 1,009 context switches
before the change and four per sample afterward. The native XTIDE
loader linked in 65,012 bytes.

A blocking TCP `connect` sleeps through address resolution and the
handshake. During one second of unanswered ARP retries in QEMU, context
switches fell from 207 to four. A process swapped out during those
retries paged in to return the connection error when resolution timed out.

The disk-loaded pager and `vi` sleep between checks for terminal input.
Over 127 clock ticks with one idle Telnet session in QEMU, the pager
used 538 system calls, down from 236,931. `vi` used 665 calls, down from
249,794. Both accepted keyboard input afterward, including search input.
Over the same interval, the VGA desktop used 664 calls instead of
239,830, and the bitmap viewer used 537 instead of 224,451. The QEMU
test moved the selection and mouse cursor, checked the displayed bitmap,
and returned to the desktop after a native program exited.

The CF server supports four concurrent native TCP connections. On QEMU
with 1 MiB and 4 MiB, all four sessions returned distinct queued data.
A fifth connection could open after a slot was released. The Telnet
capacity tests continued to pass with three and seven logins.

A GCC IA-16 program checked default seeds, reseeding, and independent
`rand` and `random` streams in 1 MiB QEMU and DOSBox-X with its 286 CPU
selected. The same executable passed in a guest Telnet login on the
physical IBM AT.

The Telnet capacity test fills every slot, checks that an additional
connection does not receive a login, and reuses a slot after logout.
It runs with 1 MiB and 8 MiB to cover the conventional and extended
memory layouts.
The build test checks stock byte identity, checksums, a guest-edited
clock divisor, and a full emulator run from the exported COM.
The console test sends AT keyboard scancodes and checks VGA text memory
for boot probes, command-line editing, and history recall.
The FreeDOS test uses a disposable copy of the 1.4 boot floppy.
Set `BSD286_DOS_TRACE=1` to stream the guest serial output. If a test
fails, its working images and per-boot serial logs remain in the
printed temporary directory.
DOSBox-X checks that the COM reaches the shell from a FreeDOS floppy
with a 286 CPU selected. The build test adds a test-only autorun that
compiles and runs C, assembles the stock AT COM from the DOS companion,
and verifies the exported bytes. QEMU uses its 486 model.

The split-shell CF loader checks the real-mode FLAGS register to
identify a 286 or a 386 or later CPU. `dmesg` and `sysctl hw.model`
include the result, while `uname -m` reports the `i286` ABI. The boot
report also reads the BIOS model byte and date from the system ROM.
[Intel processor identification note](https://kib.kiev.ua/x86docs/Intel/AppNote485/241618-038.pdf#page=63)
[IBM BIOS technical reference](https://bitsavers.trailing-edge.com/pdf/ibm/pc/ps2/PS2_and_PC_BIOS_Interface_Technical_Reference_Apr87.pdf#page=179)

On a detected 286, the kernel times a loop of register multiplies against
PIT channel 2 during boot. The multiplies take most of each iteration,
reducing the effect of instruction fetch stalls. `dmesg` reports an
estimate, and `sysctl hw.clockrate` reports it in whole MHz. A zero
value indicates an unavailable estimate. At 1200 cycles in DOSBox-X's
286 mode the boot message should give a nonzero estimate. The result
depends on the emulator's execution budget and is only a boot test.
[Intel 80286 multiply timing](https://bitsavers.trailing-edge.com/components/intel/80286/210498-005_80286_and_80287_Programmers_Reference_Manual_1987.pdf#page=284)
[IBM PC AT system timers](https://www.bitsavers.org/pdf/ibm/pc/at/6139362_PC_AT_Technical_Reference_Sep85.pdf#page=37)

On the physical IBM AT, both timing routines ran during the same
FreeDOS session. The original loop used 41,309 PIT ticks and reported
4 MHz. The register-multiply loop used 26,817 ticks and reported
6 MHz. After launch, `dmesg` and `sysctl hw.clockrate` both reported
6 MHz.

The split-shell CF loader queries VBE controller information in real
mode. If the BIOS supplies a valid memory count, the VGA line in boot
output and dmesg includes the reported KiB. Headless QEMU boots report
1024 and 16384 KiB with the matching ISA VGA configurations. With VGA
disabled, the optional video RAM field is absent.
[VESA controller information](https://www.phatcode.net/res/221/files/vbe20.pdf#page=19)

The video BIOS on the tested IBM AT did not return a VBE memory count.
Its `vt0` line reports the text console. A separate FreeDOS probe of
the Diamond SpeedSTAR Plus confirmed four independent 64 KiB banks
in one plane, consistent with 1 MiB across four planes.
[IBM AT video measurements](at-demo.md#measurements-on-the-ibm-at)

The native kernel test assembles the AT workstation kernel from its
original assembly sources using the matching generated shell include.
It boots the guest-assembled COM from FreeDOS, compiles and runs a C
program, and can check the same COM with the DOSBox-X 286 CPU.

The DOS repack test rebuilds the workstation shell and kernel in 286BSD.
It edits a shell include, kernel source, and worker runtime in a writable
directory, checks a selective rebuild, then repacks the CF volume in FreeDOS.
It compares the image and loader with the host packer and boots the
new pair to check the edits, verify libc, and compile another C program.

The native workstation CF packer buffers reads and writes and indexes
matches by their first byte. On the DOSBox-X 80286 model at 6,000 cycles
per millisecond, packing a 31,466-byte fixture went from 53.65 to 6.05
seconds. Both versions produced the same 28,047-byte stream. The packed
worker runtime also matched when the input came through a pipe. The
workstation suite verifies a packet that refers back exactly 256 bytes.

The extended executable checks load a full 48 KiB image in QEMU and
reject it when its worker arena is too small. A separate 43,653-byte
GCC IA-16 program checked its embedded data when run directly and
through native `exec` on writable CF and FAT16. The same program ran
from both filesystems on the DOSBox-X 80286 model.

The full release with the 48 KiB loader passed its QEMU checks. The
extracted archive matched all 27 SHA-256 entries in its manifest.
The optional BSD `m4` passed file inclusion, macro arithmetic, and
CF-backed output diversions in QEMU with 4 MiB. It also ran on the
DOSBox-X 80286 model. The fixture verifies signed 16-bit output and a
diversion that spans several CF sectors.

The BSD `indent` port produced the same 278-byte output on the host,
in a 4 MiB QEMU guest, on the DOSBox-X 80286 model, and on the IBM AT.
The QEMU test also exercises a long C string, verifies backups and
execute modes, and checks that broken input leaves the existing output
intact.

Berkeley `yacc` generates the same C source, token header, and state
report as FreeBSD 2.2.8 for the calculator fixture. That includes
separate code and table files with `-r`. The `-N` mode fits the same
grammar into the native C compiler. QEMU with 4 MiB and DOSBox-X with
its 80286 CPU model both compiled and ran the generated calculator.
QEMU also verified the stack limit. The larger FTP grammar exhausted
the worker heap.

The FreeBSD 2.2.8 regex library's linked test verifies basic and extended
expressions, captures, backreferences, 32-bit and larger matcher states,
binary input, and the error paths for oversized and deeply nested
patterns. It passed in 4 MiB QEMU and DOSBox-X in 80286 mode. The
same binary took 2.80 seconds on the IBM AT.

The FreeBSD 2.2.8 `sed` port passed CRLF scripts, captures, branches,
standard input, binary data, and lines crossing the 512-byte input buffer
in 4 MiB QEMU. DOSBox-X on its 80286 model repeated the script, pipeline,
long line, and appended-file tests. The final binary also ran the script,
pipeline, and long-line tests on the physical IBM AT.

The native server runtime test builds a DOS loader and an edited worker
runtime, checks recovery for a missing or truncated runtime file, then
boots and checks the archive and NE2000 HTTP. The XTIDE variant checks
the guest-assembled loader and its size against the CF boot area.

The administration overlay test rejects a change that moves a command
entry point, then boots the server with an edited `uname` and verifies
that missing or damaged overlay files leave the rest of the shell usable.
The XTIDE variant checks the native artifacts and loader size.

The complete server shell tests compare the guest-built resident shell
and its overlays with the stock image, then relink a local language
overlay edit. The shell test builds from the workstation image. The
self-hosting test assembles and repacks from the server image alone.
Both compare the images produced by FreeDOS and the host packer. The
rebuilt server displays its new help text, compiles C, and serves a
page over the emulated NE2000. Set `BSD286_BOOT_DOSBOX=dosbox-x` to also
boot the rebuilt server with a 286 CPU model.
Set `BSD286_TEST_RESIDENT_RELOCATION=1` to also edit the resident shell,
check that a selective rebuild rejects moved addresses, and boot the
edited resident within the same allocation. The edit crosses a sector
boundary when the stock image has a spare sector.

The on-link network supports ARP, ICMP echo, Telnet, FTP, and TFTP.
The disk-loaded shell server also supports static HTTP.
Userland implements BSD commands and a project-specific ABI.

Run `/spool/bin/pmcheck` on a CF release to see a user-mode protection fault.
The worker reads the PE bit and the privilege level in CS, then
attempts to clear the interrupt flag with `CLI`. Run `echo $?` from
the same shell to see status 126. A second Telnet session can keep
running commands and retains its files and shell state.

For a fatal kernel trap, the split CF build prints four hexadecimal
words on the console. The first is the vector, or `ffff` for the default
handler. The next three are the raw hardware stack words. On vectors
that push an error code, that code comes before the saved IP and CS.

The IBM AT booted the XTIDE server build from a FreeDOS CF card. BIOS
COM1 was at `0x2f8` and carried the 9600 baud serial console. `dmesg`
reported `npx0`, 6016 KiB of extended memory, and the InnoDisk iCF4000
512 MB card at `0x300` with 1,009,008 LBA28 sectors. The NE2000 at
`0x320` on IRQ 10 obtained a DHCP lease and has served HTTP. The 3Com
card is pending hardware verification.

The XTIDE workstation image also booted from FreeDOS in 86Box 6.0
with an IBM AT, 512 KiB of conventional memory, and a PC/XT XTIDE at
`0x300`. The guest compiled and ran a C program from `/spool`. The
executable was still in the CF image after halt. The emulated disk
reported an uncached write path without ATA `FLUSH CACHE` support.

The AT ran `ntpdate -q` against a local NTP test responder and printed
the expected UTC timestamp while leaving the guest clock unchanged.

On the split-shell builds, `atinfo -g` writes a plain-text CGI document
with the boot records, live `/spool` usage, and the memory breakdown
used by `top`. The server release checks the boot records against
`dmesg`. The HTTP test checks GET, HEAD, and resource counts before and
after a CF write.

The IBM AT compiled `atinfo` on the CF image and served the report over
NE2000. A LAN client received the report in about 1.6 seconds. HEAD
returned an empty body, and the reported slot counts matched `df -i` on
the serial console.

The raw CF update test starts `make buildworld` from nested shell scripts
and interrupts it after the assembler overlay checkpoint. After reboot,
`make BUILD_MODE=resume buildworld` reuses the compiler, resident map,
and completed make overlay. The test removes the assembler overlay
before resuming and compares both the rebuilt overlay and the reused
compiler to their saved contents. It installs the result from the guest,
boots the alternate slot, and compiles and runs a program there. The
test checks that user files and the original boot sector and kernel
survive, and verifies fallback after corrupting the alternate kernel.

On QEMU, the native `symdefs` emitted identical definitions for a
420-symbol input before and after buffering its reads. The sampled
system call count fell from about 9500 to 620. The tool also extracted
the original payload byte for byte and rejected a truncated table.

The native assembler's label filter reduced ATA reads from 6,368 to
5,057 while assembling 1,200 labels in QEMU with 1 MiB of memory. With
8 MiB, extended memory held the work extents and the same assembly
used 6,461 system calls, down from 7,678. On the DOSBox-X 80286 model
the workload took 2.99 guest seconds with the filter and 3.48 without.
All outputs matched NASM byte for byte.

A separate DOSBox-X run used the 80286 CPU model and 8 MiB of emulated
RAM. `make buildworld` ran from `rc.local` in 185.27 guest seconds, and
`make installworld` prepared slot B. The second boot selected slot B,
read a file saved on the first boot, and compiled and ran `hello.c`.

The GNU Autoconf example also ran from `rc.local` on the DOSBox-X 80286
model with 2 MiB of RAM. It copied all six project files in a shell loop,
recorded `i286-local-286bsd5.40` in Makefile, then used native `make` and
`cc` to build and run the example.

The 1.2 MB and 1.44 MB release floppies both reached the shell on the
DOSBox-X 80286 model with 640 KiB conventional memory and no extended
memory. QEMU with 640 KiB allocated also ran `uname -a`, read the system
welcome message, and wrote and read a file in `/tmp` on both images.

The FreeDOS update fixture merges writable files and snapshots from a
24,064-sector image into a 24,320-sector release image. It checks the
new image's read-only sectors and both original files, then boots the
merged result. The refresh mode also replaces the bundled programs and
manuals with the versions from the new release.

The native `join` comparison used 639 KiB of conventional memory in QEMU.
Both versions joined the same files, including duplicate keys, into
18,516 bytes with checksum 2265696765. Buffering the sequential input
cut the observed system call count from 23,111 to 13,222. Reading that
input through a pipe produced the same checksum.

The ATA recovery test throttles QEMU's disposable CF disk until a read
times out. It removes the throttle and checks that the same source file
returns the original checksum without a reboot. The driver reports the
failed I/O and resets the channel if it remains busy or requests a data
transfer. It allows time for each side of the software reset using PIT
channel 0. [ATA/ATAPI-6 software reset protocol](https://www.cs.utexas.edu/~dahlin/Classes/UGOS/reading/ATA-d1410r3a.pdf)
