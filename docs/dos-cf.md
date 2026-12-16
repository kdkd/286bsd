# Run 286BSD from a DOS CF card

The DOS CF demo uses two ordinary files on a bootable primary FAT16
partition. Use a primary ATA master in True IDE mode or build the XTIDE
variant for a master drive on an XTIDE controller.
Boot DOS in real mode, without EMM386 or JEMM.

Copy `build/286DOS.COM` and `build/286BSD.IMG` to the root of the DOS
drive. At the DOS prompt, run `C:\286DOS.COM`. The kernel takes over the
machine and mirrors ttyv0 to COM1 at 115200 baud, 8N1. `reboot` saves
dirty snapshots and returns to the machine's boot sequence.
The release loaders look up COM1 in the BIOS serial-port table, with
`0x3f8` as the fallback. Run `dmesg` to see the port the kernel selected.
If the DOS serial console uses a different rate, pass it at launch.
For example, `C:\286DOS.COM /B:9600` keeps a 9600 baud terminal usable
through the handoff. The supported rates are 1200, 2400, 4800, 9600,
19200, 38400, 57600, and 115200.

Use `/I:NAME.IMG` to boot a different image from the root of the DOS
drive. This lets you try a rebuilt image while keeping your current
`286DOS.COM` and `286BSD.IMG` or `286NET.COM` and `286NET.IMG` in place.
For example, `C:\NEWNET.COM /B:9600 /I:NEWNET.IMG` boots the new
server pair. Use one matching loader and image, and give the image an
8.3 name with the `.IMG` extension. The loader enters its recovery
console if the selected image is missing or fails validation.

After 286BSD starts, use `node tools/at-probe.mjs --serial DEVICE --baud 9600`
on the host to read the boot messages, memory report, and serial settings.
Use the host's call-out device, such as `/dev/cuaU0` on FreeBSD, and match
the baud rate passed to the DOS loader.
If a startup file sets `PS1`, pass its literal text to the probe with
`--prompt 'at286# '`, including any trailing space. Use `--command-wait 1200`
for guest build commands that need up to 20 minutes per command.

For a serial console that starts at the DOS prompt, pass the COM filename
to the probe. It waits up to 240 seconds for the boot prompt and 120
seconds per command on a serial device. At 9600 baud and below it sends
one byte every 100 milliseconds. At the 286BSD prompt, it verifies the
echo before pressing Enter and retries a line after clearing it.
Override the timing defaults with
`--boot-wait`, `--command-wait`, or `--byte-delay` if needed.
Use `--check-status` for scripted probes that should stop at the first
guest command with a nonzero exit status.

```sh
node tools/at-probe.mjs --serial /dev/cuaU0 --baud 9600 \
  --dos-loader NEWNET.COM --dos-image NEWNET.IMG --command 'diskctl io'
```

For a long native rebuild, `--command-wait` accepts up to 86,400
seconds. Use `--live` to see console output during a command, and
`--serial-log FILE` to save the incoming bytes.
If you reconnect during a running command, `--wait-for-prompt` listens
until the next 286BSD prompt without sending a keystroke. Any supplied
commands run immediately after that prompt, so `echo $?` reads the
build's exit status.

```sh
node tools/at-probe.mjs --serial /dev/cuaU0 --baud 9600 \
  --wait-for-prompt --command-wait 43200 --live --serial-log at-build.log \
  --command 'echo $?'
```

If the DOS program block cannot hold the process arenas and extended
RAM is unavailable, 286BSD can place the arenas in conventional RAM
below the loader. It uses that memory after switching to protected
mode. The first 64 KiB and the loader's own program block stay outside
the reclaimed range. Any remaining space in the range can hold the CF
snapshot buffer. On this path, `meminfo` reports `reclaimed DOS`.

If the BIOS reports zero extended memory with an XMS driver loaded,
choose a FreeDOS boot menu entry that skips the driver. On the tested
IBM AT, option 2 (`Load FreeDOS low with some drivers (Safe Mode)`)
skipped FDXMS286 and kept the serial console available. To make that
entry the default on a card with the same menu, set `MENUDEFAULT=2,5`
in `C:\FDCONFIG.SYS`. Booting this way exposed 6,016 KiB to the loader,
and `meminfo` showed 285 KiB of process arenas above 1 MiB. The loader
queries the BIOS for memory and checks the A20 gate before using it.
On split-shell CF builds that use high arenas, `dmesg` reports whether
A20 was already open or how the loader enabled it.

The IBM AT reported BIOS equipment word `0x4263`. Its math coprocessor
calculated the square root of 15129 as 123 under FreeDOS. The split-shell
CF kernel reports the BIOS coprocessor flag as `npx0` in `dmesg`.

286BSD keeps its writable filesystem, snapshots, and swap inside
`286BSD.IMG`. The image has 112 writable file and directory slots under
`/usr`. The DOS filesystem mounts read-only at `/mnt/dos` and retains its
own files and directory structure. For example, use `cp /mnt/dos/DEMO.C /usr/demo.c`
and then `cc -o /usr/demo /usr/demo.c`.
The release image includes native tools such as `cal`, `diff`, `patch`,
and `tar` in read-only `/usr/bin` on the default search path.

For a short standalone demo, copy the release's `build/PMDEMO.COM` to
the DOS drive and run `PMDEMO`. 286BSD assembles this program in the
guest during release packaging. It enters 286 protected mode, writes
to VGA and COM1 at 115200 baud, 8N1, and waits for a reset.

The image file must retain its original size and be writable under
DOS. It can use up to 256 contiguous runs of FAT16 clusters. By default,
the kernel uses an existing marked 286BSD partition in preference to the
image file. An explicit `/I` selects the named DOS image.

For the network build, copy `build/286NET.COM` and `build/286NET.IMG`
and run `C:\286NET.COM`. It uses an ISA NE2000 at I/O port `0x300` and
has been tested in QEMU with 1 MiB of RAM. Both pairs can share a DOS
volume. Each image holds its own writable files and settings.
The network image includes the server ports and the built-in HTTP,
Telnet, FTP, and TFTP services. Configure the network at the console
with `ifconfig` and `route`, or use `dhclient`. Run `dmesg` for the
detected adapter and `ifconfig ne0` for its current IP address.

For a card jumpered to I/O port `0x320`, run
`make release NE2K_BASE=0x320` and use the two `286NET` files from the
archive whose name ends in `-ne320.zip`. The guest polls the adapter.
For that archive's QEMU server image, run
`make run-server NE2K_BASE=0x320 NE2K_IRQ=10`.

## Check a CF image from FreeDOS

Run the release's `SPOOLGET.COM` before using a new or copied CF image.

```dos
SPOOLGET /C C:\286NET.IMG
```

This verifies the kernel checksum and the active writable directory,
including parent links and duplicate names. Each directory group needs
one readable bank. The image stays unchanged.
Exit status is 0 when the check passes and 1 when it fails. If a rename
is pending, boot the matching 286BSD loader to finish it before checking
again. For a checksum of the entire original release image, use
`SHA256SUMS` or `SHA256.TXT` from its release archive.

## Export a guest-built file from FreeDOS

The release includes `SPOOLGET.COM`. After saving a build artifact in
`/spool`, reboot to DOS and pass the image, a path relative to `/spool`,
and a new DOS filename.

```dos
SPOOLGET C:\286BSD.IMG xtide.com C:\NEWNET.COM
SPOOLGET C:\286BSD.IMG "bin/tool with spaces" C:\TOOL.BIN
```

Use the exact case of the spool path. The utility reads the CF image
without changing it and creates the destination only if it is new.
If it reports a pending spool rename, boot the matching 286BSD loader
to finish that rename before exporting.

To build the utility on the disk-loaded 286BSD AT workstation, run
the following commands.

```sh
srcmount
as -O -I /usr/src/sys/kern -I /usr/src/ports -b -o /spool/spoolget.com /usr/src/ports/spoolget.s
```

## Preserve files when updating a CF image

After rebooting to FreeDOS, unpack the replacement image and its loader
under spare names. Use the replacement release's `SPOOLGET.COM` to make
a new image with the current image's files, home and `/tmp` snapshots,
and saved logs. Use a fresh release image as the second input.

```dos
SPOOLGET /U C:\286NET.IMG C:\RELEASE.IMG C:\NEXTNET.IMG
```

Both images must use the wide CF spool format. The new image can have
a different size because it supplies the read-only ranges and sets the
output size. The command keeps both input images and uses the new image's
read-only `/usr/bin` catalog. It adds writable files under `/spool/bin` and
`/usr/man/man1` through `/usr/man/man9` whose names are absent from
the current image. It keeps the current entries when names match.
The three-image form checks
for enough spool slots before creating the destination. Run `df -ki /spool`
in 286BSD to see the available slots before rebooting to FreeDOS.
Allow space for one additional image on the DOS drive. `SPOOLGET`
prints one dot per MiB it copies or verifies, then reports when it
starts merging. These steps can take several minutes on an AT.
Once the command succeeds, move
the original loader and image to backup names and put the new loader
and image under the original names.

Use `/R` when you want the release to replace existing programs and
manual pages with matching paths. It also imports missing bundled
files. It preserves other files and keeps both input images. This form
requires a new output filename. Use `/U` to keep local edits to bundled
programs and manuals.

```dos
SPOOLGET /R C:\286NET.IMG C:\RELEASE.IMG C:\NEXTNET.IMG
```

The two-image form, `SPOOLGET /U CURRENT.IMG STAGED.IMG`, updates a
disposable staging image in place and copies the current `/spool`
as a unit. This form requires images of the same size. If the operation
fails, extract a fresh staging image before retrying.

## Rebuild the workstation from its CF card

From the workstation console, rebuild the resident shell, overlays, and
matching kernel. On XTIDE, pass `AT_FLAGS=-DCF_XTIDE=1` to the make target.

```sh
srcmount
sh /usr/src/sys/kern/rebuild-shell.sh
make -f /usr/src/sys/kern/Makefile.sh native-linked-kernel-vt
reboot
```

In FreeDOS, run the repacker with two unused filenames.

```dos
SPOOLGET /P C:\286BSD.IMG C:\NEW286.IMG C:\NEW286.COM
```

It checks the rebuilt shell and overlays against the linked kernel and
checks the patch locations against the CF source index. The new image
retains the current spool, snapshots, and source tree. Allow enough
DOS disk space for a second copy of the image.

After a successful run, save the old `286BSD.IMG` and `286DOS.COM` under
backup names and rename the new files to `286BSD.IMG` and `286DOS.COM`.
Use the same launch command and serial speed as before.

The [server shell rebuild](rebuilding.md#rebuild-the-complete-server-shell)
uses `SPOOLGET /N` with the workstation build image and the matching
server image.

## Static HTTP downloads

Run `httpfiles 8082 /usr/www &` to serve files from the chosen directory.
Requests for `/` select `index.html`. GET and HEAD report the file size,
and an open-ended GET byte range lets clients resume a file up to 65,535
bytes. On QEMU, start the guest with `make run-server CGI_PORT=8082` to
reach the service from the host. [HTTP byte ranges](https://www.rfc-editor.org/rfc/rfc9110.html#section-14)

## CGI status page

The server image includes `httpd`, an optional CGI server. For QEMU, use
`make run-server CGI_PORT=8081`. At the guest root console, compile the
example into the root home and start the server.

```sh
srcmount
cc -o /root/atinfo /usr/src/ports/extra/atinfo.c
httpd 8080 /root/atinfo &
```

Open `http://127.0.0.1:8081/cgi-bin/status?format=html` for a page with
the detected hardware, memory usage, and live `/spool` slot counts.
The plain text report is at `/cgi-bin/status`. On the AT, use its IP
address and port 8080.
Run `atinfo-json` for hardware lines, writable spool slot counts, and
memory totals in KiB as JSON. To serve that report over HTTP, copy
`atinfo-json` to the DOS partition as `ATINFOJS` and start
`httpd 8080 /mnt/dos/ATINFOJS` in 286BSD.
`httpd` runs a native program from the CF catalog, `/root`, or `/mnt/dos`.
It accepts GET and HEAD at `/cgi-bin/status`, passes `-g`, the method,
and the query string as arguments, and reads the CGI response on stdout.

To start the bundled example at boot, set `httpd_enable=YES` and
`httpd_program=/usr/bin/atinfo` in `/root/rc.conf`. Set `httpd_port`
there to use a port other than 8080.

For a restart from the shell that started it, run `kill PID` followed
by `wait PID` before launching the replacement. This frees the worker
slot that the replacement needs to run its CGI program.
The program writes a `Content-Type` line for `text/plain`, `text/html`,
or `application/json`, then a blank line and the document body. CGI
header lines can end in LF or CRLF. The query string arrives with its
original URL encoding. [CGI/1.1 on Unix](https://www.rfc-editor.org/rfc/rfc3875.html#section-7.2)

## Guest CGI programs

Run `srcmount` at the root console, then log in as `guest`. Compile
the example and start the guest server from that login.

```sh
mkdir -p public_html/cgi-bin
cc -o public_html/cgi-bin/hello /usr/src/examples/cgi/hello.c
guesthttpd 8080 &
```

With `make run-server CGI_PORT=8081`, open
`http://127.0.0.1:8081/~guest/cgi-bin/hello?name=286`. The example
prints the guest UID, method, and query. New programs in
`/home/guest/public_html/cgi-bin` run with the same guest permissions.
Choose another port if the system status server already uses 8080.
See `man 8 guesthttpd` for its argument and response format.

The guest server runs `.m4` files through the bundled `m4`. Copy the
sample script from the source volume into the same directory.

```sh
cp /usr/src/examples/cgi/hello.m4 public_html/cgi-bin/hello.m4
```

Open `http://127.0.0.1:8081/~guest/cgi-bin/hello.m4`. The script writes
the CGI header and response after expanding its macros. Edit the greeting
in a text editor and reload the page to see the change.

The optional Lua 1.0 interpreter can serve scripts through a small
native launcher. Install `lua10`, mount the source volume, and run
these commands from the guest login. [Lua installation](ia16.md#run-lua-10)

```sh
mkdir -p public_html/cgi-bin
cc -o public_html/cgi-bin/luademo /usr/src/examples/cgi/lua.c
cp /usr/src/examples/cgi/lua.lua public_html/cgi-bin/luademo.lua
```

Open `http://127.0.0.1:8081/~guest/cgi-bin/luademo?name=286` with
the guest server running. The launcher runs the adjacent `.lua` script
with the HTTP method and raw query string in `method` and `query`.
The CGI invocation can execute up to 12,000 Lua instructions.

## Local startup commands

The root console runs `/root/rc` once at boot. The split-shell CF build
then runs `/etc/rc.local`. Create `/root/rc.local` to replace the site's
default script on an installed system with a read-only root filesystem.
The local script can set up networking, disable services with `inetd`,
or start a daemon such as `syslogd &`.

Set `inetd_services="telnet http"` in `/root/rc.conf` to enable only
those built-in listeners at boot. The default list includes Telnet, FTP,
HTTP and TFTP. Set `inetd_enable=NO` to leave all four off. Run
`inetd` from the console to see their current state.

A writable CF installation creates `/usr/tmp` at startup. `mktemp` and
GCC IA-16 `tmpfile()` use it when `TMPDIR` is unset. Set `TMPDIR=/tmp` to
use the small shared RAM filesystem. Files there hold up to 511 bytes each.
Home directories also use fixed RAM slots. Run `df -i "$HOME" /usr`
to check available slots, or `mktemp -dt work` for a scratch directory
on CF when working with several files.

On the server, the default `rc.local` requests a DHCP lease when it
finds `ne0`. To set a static address, put `ifconfig_ne0="inet 192.0.2.10
netmask 255.255.255.0"` in `/root/rc.conf`. Set
`defaultrouter="192.0.2.1"` if the site needs a static gateway. Set
`hostname` in the same file to name the system at boot.

Packaged servers run `ntpdate pool.ntp.org` after network setup and try
`1.pool.ntp.org` if the first server fails. Set `ntpdate_enable=NO` in
`/root/rc.conf` to skip clock sync. For a site-specific server and port,
set `ntpdate_flags`. Set `ntpdate_fallback` to choose a second server
and optional port, or to an empty string to disable the default fallback.
When you set `ntpdate_flags`, a fallback requires `ntpdate_fallback`. Use
`ntpdate -q pool.ntp.org` to check the server time. The clock uses UTC
and whole seconds. The command uses one unauthenticated NTP reply.
[NTP client protocol](https://www.rfc-editor.org/rfc/rfc5905.html)

Use `rdate HOST [PORT]` to print a timestamp from a TCP Time server.
It defaults to port 37 and displays UTC. Run `rdate -s HOST` as root
to set the hardware clock. [RFC 868 Time Protocol](https://www.rfc-editor.org/rfc/rfc868)

Packaged servers start `syslogd` on UDP port 514. Set
`syslogd_enable=NO` in `/root/rc.conf` to disable the listener or set
`syslogd_flags="-o /usr/remote.log"` to keep received messages in a
writable CF file. The daemon keeps one rotated copy when the file
reaches 16 KiB. Local `logger` entries go directly to
`/var/log/messages`.

## XTIDE at 0x300

Run `make release-xtide` to build the XTIDE server ZIP with the native
workstation and server tools installed. Copy `286NET.COM` and
`286NET.IMG` from the ZIP to the DOS drive as a pair, then run
`C:\286NET.COM /B:9600` for a 9600 baud serial console. The archive
includes SHA-256 checksums in `SHA256.TXT`.

For local development on the XTIDE card, the same archive includes
`286DOS.COM` and `286BSD.IMG`. Run `C:\286DOS.COM /B:9600` for the
workstation console with the full native assembler. Both pairs can
share the DOS partition. Each image has its own files and settings.

At the workstation console, use `srcmount` and the following command
to rebuild the XTIDE workstation loader as `/spool/kernel.com`.

```sh
make -f /usr/src/sys/kern/Makefile.at AT_FLAGS=-DCF_XTIDE=1 native-kernel-vt
```

After a reboot, use `SPOOLGET C:\286BSD.IMG kernel.com C:\NEW286.COM`
in DOS to export it. The rebuilt loader uses the corresponding
workstation image. Run `make dos-cf-xtide-workstation` on the host to
build a fresh workstation pair without preinstalled tools.

Run `make dos-cf-xtide-vga-cache` for an experimental workstation pair
that caches CF reads in spare VGA memory. Copy `build/xtide-vga/286DOS.COM`
to DOS as `VGA286.COM` and `build/xtide-vga/286BSD.IMG` as `VGA286.IMG`.
Start it with `C:\VGA286.COM /B:9600 /I:VGA286.IMG` and run
`diskctl cache` to see the available cache and its hit count.
[VGA cache details](cf-storage.md#experimental-vga-sector-cache)

The build uses the XTIDE revision 1 register layout, also called
Compatibility mode on newer cards, and defaults to an NE2000 at
`0x320`. Set `XTIDE_NE2K_BASE` to match a different NE2000 address.
The `wdc0` line in `dmesg` reports the PIO layout and port, and includes
the primary master's model and LBA28 sector count when the drive
provides them.

For a fresh image without preinstalled tools, run `make dos-cf-xtide`
and copy the pair from `build/xtide/`. After boot, run `srcmount`,
`cd /usr/src`, and `make ports` to build the native server tools.

From source, `make dos-cf` builds a fresh pair in `build/`. The output
image must be a new file. Set `DISK=build/new/286BSD.IMG` to choose its
path. Add `CF_NET=1` to build the network pair. The emulated hard-disk
test takes the FreeDOS 1.4 boot floppy
image as input to install DOS on a disposable disk.

```sh
make test-dos-cf FREEDOS_IMG=/path/to/x86BOOT.img
make test-dos-cf CF_NET=1 FREEDOS_IMG=/path/to/x86BOOT.img
make test-dos-reclaim-286 FREEDOS_IMG=/path/to/x86BOOT.img
```

Set `DOS_RELEASE_DIR` to the extracted archive's `build` directory to
test its shipped loader and image. The test copies the pair to a
disposable FreeDOS disk.

## Run larger native programs from FreeDOS

Use `make dos-cf-split` for standard ATA and `make dos-cf-split-xtide`
for XTIDE. Copy `286NET.COM` and `286NET.IMG` from `build/dos-split/`
or `build/dos-split-xtide/` to the DOS drive. The launcher uses the
same `/B:9600` and `/I:NAME.IMG` options as the server release.

With at least 1,920 KiB of extended memory, this build can run native
programs with a separate instruction segment. That includes the SubC
compiler that rebuilds itself. The assembler uses CF for its temporary
work extents until 4,672 KiB of extended memory is available.
The split DOS launcher mounts its companion FAT16 image file directly.
Raw CF partition boot uses the standalone kernel in the image's
127-sector boot area. Build fresh pairs on
the host or use the rebuilt DOS repacker after an in-guest `buildworld`.
`DOS_SPLIT_SUBC=1` adds the compiler, headers, and rebuild sources to
either FreeDOS split build. To include those files and the server tools
in an XTIDE release archive, run `make release-xtide DOS_SPLIT_SUBC=1`.
The archive filename ends in `-subc.zip`.

Use `make dos-cf-split-xtide DOS_SPLIT_TOOLCHAIN=1` to build a launcher
pair with Ash, `cc`, `/lib/cpp`, and `mininasm`. Copy the matching
`286NET.COM` and `286NET.IMG` from `build/dos-split-xtide-toolchain/`.
For standard ATA, use `dos-cf-split` and copy the files from
`build/dos-split-toolchain/`. The option includes SubC and its sources.
Build it with the [IA-16 cross-toolchain](ia16.md#use-the-dos-toolchain-from-macos).
After the DOS launch, run `srcmount` and `ash -i` to use the standalone
compiler.

`make release-xtide DOS_SPLIT_TOOLCHAIN=1` includes that toolchain and
the packaged server tools in the same server image. The archive filename
ends in `-toolchain.zip`.

[Build SubC and its sources](../ports/subc/README.md#rebuild-the-compiler-inside-286bsd)
[Rebuild and install the server](server-rebuild.md)

`make test-dos-cf-split FREEDOS_IMG=/path/to/x86BOOT.img` verifies the
two-file launch and rebuilds the bundled SubC compiler in QEMU.
It also compiles a program and checks `top` accounting in a 3 MiB guest.
