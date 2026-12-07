# 286BSD 1.90

286BSD is a BSD-inspired operating system for the Intel 80286. FreeDOS can
launch its COM loader, which switches the machine into protected mode
and starts the kernel. Reset the machine to return to DOS. The CF build can
also boot directly from a primary ATA master.

The kernel schedules four shells and eight workers in protected mode.
The DOS build gives shells 63 KiB. Workers use 4 KiB, or 6 KiB on the AT
CF and disk-loaded shell builds. Each process has a private local descriptor
table. There are four interactive terminals, one
VGA/COM1 console and three simultaneous Telnet sessions. Each session can
run two children. At boot the loader probes BIOS extended memory and
checks the A20 gate. With sufficient extended memory it moves process
arenas and TCP buffers above 1 MiB. It can also run in conventional
memory. `meminfo` reports the detected memory and arena placement. The
physical address range ends at 16 MiB. The loader uses the documented
286 instruction set and does not require LOADALL.

## Build and boot

NASM and Node.js build the system image. GNU Make drives the build.
QEMU and DOSBox-X run the demos, and mtools adds the loader to a FreeDOS
floppy image.

The build assembles the shell separately and packs it with its root file
catalog into the COM. When a console or Telnet session starts, the kernel
expands the packed image directly into that shell's arena. The CF build
still fetches stock file contents from disk as needed. The disk-loaded
shell stores common directory prefixes once in its catalog. The kernel unpacks
the worker startup and libc archive into a shared store at boot. Each
shell reads its copy of a small file into scratch space only when it opens
it. The disk-loaded shell streams larger stock files through that same
space. Native file descriptors also read stock files in bounded chunks.
Stock files share sectors so small files consume only their own bytes.

From an extracted release archive, boot the disk-loaded workstation or server.

```sh
make run-cf DISK=build/cf-boot.img
make run-server
```

`make run-server` boots `build/cf-server.img` and forwards Telnet to
`127.0.0.1:2323` and HTTP to `127.0.0.1:8080`. Set `DISK` to boot a
different server image. The commands below
build and boot the smaller floppy demo.

```sh
make
make run
# In another terminal
telnet 127.0.0.1 2323
```

The QEMU test boot image uses an ISA NE2000 at I/O port `0x300`. QEMU
forwards the loopback port to guest `10.0.2.15:23`. Set `PORT=...` to
change the host port. Remote accounts are `guest`, `games`, and
`operator`, all passwordless. The console starts as `root`. Keep the
Telnet demo on loopback or an isolated retro network.
The disk-loaded image includes a README in each account's home directory
and a small native C example in the guest home.

The disk-loaded shell supports `if`, `case`, `for`, `while`, and `until`
in disk scripts. Use a standalone assignment such as `ARCH=$(uname -m)`
to capture a simple command's output. See `man sh` for the syntax and limits.
Use `command -v NAME` to find a tool or test whether it is available.
Use `mkdir -p DIR ...` to create missing parent directories on CF or in RAM.

Anonymous passive FTP serves `/pub` and shared `/tmp`. Uploads to
`/tmp` are limited to 511 bytes and commit when the data connection
closes cleanly. The published COM is the running image. The port forwarded for passive data
defaults to 2120 on both sides. The TFTP server publishes `286BSD.COM`
in octet mode on host ports 6969 for requests and 1069 for transfers.
The TFTP client uses the configured route. RAM destinations hold up to
511 bytes. Pass `-` to send the file to standard output. On the disk-loaded
shell server, the client can stream multi-block transfers through stdout
or directly to `/spool`, with a 32,767-byte limit per spool file. A spool
download starts writing after the first valid block and saves any received
prefix if the transfer fails.

With `CF_SPLIT_SHELL=1` and `CF_DIRS=1`, create `/spool/ftp` in the guest
to publish the files directly inside it through the anonymous FTP `/cf`
directory. The server lists them and streams downloads up to 32,767 bytes.
Subdirectories of `/spool/ftp` stay outside the FTP view.
The disk-loaded server accepts a `REST` byte offset for a resumed download.
Use `curl -C - -u anonymous:guest ftp://127.0.0.1:2121/cf/demo.bin -o demo.bin`
to continue a partial local download. [RFC 3659, section 5](https://datatracker.ietf.org/doc/html/rfc3659#section-5)

Create `/spool/incoming` to enable anonymous FTP uploads to `/incoming`.
The server lists completed uploads there. Uploads can create files up to
32,767 bytes and become visible when the data connection closes cleanly.
Existing files are protected from replacement. Move completed files out
of `/spool/incoming` from the shell to make room for more uploads.

```sh
curl --user anonymous:guest ftp://127.0.0.1:2121/pub/286BSD.COM -o booted.com
curl --user anonymous:guest -T demo.c ftp://127.0.0.1:2121/tmp/demo.c
curl --user anonymous:guest -T demo.bin ftp://127.0.0.1:2121/incoming/demo.bin
```

The disk-loaded shell server can serve static files over HTTP. Create
`/spool/www` and put `index.html` there for the home page. The server
accepts GET and HEAD for regular files directly in that directory. Use
letters, digits, periods, hyphens, and underscores in published names.

```sh
make run-cf CF_NET=1 DISK=build/cf-server.img HTTP_PORT=8080
```

In the guest, run `mkdir /spool/www` and
`write /spool/www/index.html <title>286BSD</title>`. From the host,
request `http://127.0.0.1:8080/`.

Run `inetd` to see which built-in services accept new requests. From the
root console, use commands such as `inetd telnet off` or `inetd http on`.
The same controls are available for FTP and TFTP. Existing connections
and transfers can finish. Add the commands to `/root/rc` to apply them
at boot.

For an outbound session from the disk-loaded server, run `telnet HOST` or
`telnet HOST PORT`. The client resolves IPv4 names and negotiates ECHO and
SUPPRESS-GO-AHEAD. Press Ctrl-] for the `telnet>` prompt, then type `quit`
or press Return to resume. [Telnet protocol, RFC 854](https://www.rfc-editor.org/rfc/rfc854.html)

Run `traceroute HOST` on the server to trace IPv4 hops using ICMP echo probes.
Use `-m HOPS` to change the 30-hop limit or `-q PROBES` to send one to three
probes per hop. A `*` marks a timeout and `!` marks an unreachable reply.
See `man 8 traceroute`. [ICMP messages, RFC 792](https://www.rfc-editor.org/rfc/rfc792.html)

The release server image includes `syslogd`. From the root console, run
`syslogd &` to receive UDP syslog on port 514. View entries with
`tail -f /var/log/messages`. The daemon prefixes the sender's IPv4 address,
replaces nonprintable bytes, and saves up to 72 characters per record in the
same persistent eight-entry log as `logger`.

The server image includes `cron` for scheduled native jobs. Put entries
such as `0 2 * * * /spool/bin/backup /spool/data` in `/spool/crontab`.
Use `cron -n /spool/crontab` to run the jobs due in the current UTC minute.
Add `cron /spool/crontab &` to `/root/rc` to start it at boot. The daemon
reopens the file each minute and runs jobs sequentially. See `man 1 cron`
for the accepted fields and argument syntax.

Use `/spool/bin/fetch -o - http://192.0.2.1:8000/demo.c > /spool/demo.c`
to download a file over HTTP. The host may be a numeric IPv4 address or
a name that resolves to an IPv4 address. The client preserves the host and port
in the HTTP `Host` header. It writes the
body of a 200 response to standard output and reports transfer errors on
standard error. It accepts a Content-Length of up to 32,767 bytes or a
body delimited by the remote connection closing. [HTTP/1.0 message length](https://www.rfc-editor.org/rfc/rfc1945#section-7.2.2)

The `ftp` client performs anonymous passive transfers in binary mode.
It accepts an IPv4 address or a DNS name and checks the server's final
transfer reply. The `ftpget HOST PORT REMOTE-PATH` form still downloads
to standard output. [RFC 959](https://www.rfc-editor.org/rfc/rfc959.html)

```text
ftp get 192.0.2.1 21 /pub/demo.c > /spool/demo.c
ftp put 192.0.2.1 21 /incoming/demo.c < /spool/demo.c
```

Run `/spool/bin/nc 192.0.2.1 7000` to exchange bytes with a TCP peer.
Redirect input and output to transfer files. On an interactive terminal,
Ctrl-D ends input and lets the peer finish sending its reply.
`/spool/bin/nc -l 7000` accepts one incoming connection.

For an NE2000 on a separate LAN, set the IPv4 address and on-link
gateway from the local console. The disk-loaded server accepts
`ifconfig ne0 inet ADDRESS netmask MASK` for contiguous masks from /1
through /30. The default static mask is /24. Changing the address requires
closing active network sessions. `dhclient` can request an address, mask,
gateway, and resolver. [RFC 2132, subnet mask option](https://datatracker.ietf.org/doc/html/rfc2132#section-3.3)

The disk-loaded server renews finite leases
in the background and tries a broadcast rebind if its server stops replying.
If the lease expires, existing connections close and the interface requests
a new address. Manually setting the address returns it to static
configuration. [RFC 2131, section 4.4.5](https://datatracker.ietf.org/doc/html/rfc2131#section-4.4.5)

```text
ifconfig ne0 inet 192.0.2.15
route add default 192.0.2.1
netstat -rn
ping -c 3 192.0.2.1
host example.net 192.0.2.53
tftp 192.0.2.53 get demo.c - | cc -o demo -
```

`host` performs a DNS A lookup over UDP. The configured resolver defaults
to QEMU's `10.0.2.3`. The disk-loaded server follows up to four CNAME
records within the original three-second lookup deadline. It can use the
address in the same answer or query the canonical name separately.
Embedded shells report direct A records. TCP fallback is unsupported.
[RFC 1034 CNAME processing](https://datatracker.ietf.org/doc/html/rfc1034#section-3.6.2)

### Launch from FreeDOS

For an AT with a DOS CF card, copy `build/286DOS.COM` and
`build/286BSD.IMG` from the release to `C:\` and run `286DOS` from DOS.
The image supplies the disk-loaded shell, writable `/spool`, snapshots,
and swap. The card's FAT16 files appear read-only under `/dos` on boot.
With an ISA NE2000 at I/O port `0x300`, copy `286NET.COM` and `286NET.IMG`
to the same DOS volume and run `286NET` to boot the server build.
See [the DOS CF guide](docs/dos-cf.md) for building and using these files.

Get the [FreeDOS 1.4 Floppy Edition](https://www.freedos.org/download/)
and extract `144m/x86BOOT.img`. Run the following command from the project
directory.

```sh
make run-freedos FREEDOS_IMG=/path/to/x86BOOT.img
```

Exit the installer to the DOS prompt and run `A:\286BSD.COM`. The make
target stages a copy of the boot image before adding the loader. Use a
real-mode DOS boot with EMM386/JEMM disabled.

For a minimal loader test on a physical IBM AT, copy `build/286AT.COM`
to its DOS disk and run `286AT`. This build skips NIC probing. The VGA console
shows the ISA, PIT, keyboard, and storage setup during boot. COM1 mirrors
the console at 115200 baud, 8N1. On the local console, `stty speed`
reports the baud rate and `stty speed 9600` changes it. Physical networking requires an NE2000
compatible with the current driver and configuration. A driver for the
AT’s 3Com card depends on the precise card model and I/O address.
The console's `reboot` command saves mounted snapshots and requests a
reset through the keyboard controller.

`tools/at-probe.mjs` collects the boot and memory reports over COM1.
With a source companion preloaded, it can also assemble and export
the COM over the same connection. Repeat `--command` to run shell
commands. `--put` uploads an ASCII file to a new path in `/root`, `/tmp`,
or the AT CF build's `/spool`. It verifies the resulting bytes after normalizing
line endings to CRLF. `--get GUEST --out LOCAL` retrieves the exact
bytes of a guest file, including large files on `/spool` and `/dos`.
Use `--cf-image` instead of `--serial` to run the same probe against a
standalone CF image in QEMU. Emulator writes go to a temporary overlay.

```sh
node tools/at-probe.mjs --serial /dev/cu.usbserial --baud 115200
node tools/at-probe.mjs --serial /dev/cu.usbserial --export rebuilt.com
node tools/at-probe.mjs --serial /dev/cu.usbserial \
  --put demo.c --to /root/demo.c --command 'cc -o demo demo.c' --command './demo'
```

## Try it

```text
uname -a
ls /
ls /bin
ls /sbin
ls /usr/bin
ls /usr/sbin
cat /etc/passwd
dmesg | grep atkbdc0
ifconfig
netstat -rn
netstat -i
arp -a
ping -c 1 gateway
logger a message from this terminal
tail -n 1 /var/log/messages
who
w
users
id
top -b
date
vmstat
sysctl -a
meminfo
stty -a
```

The system tree includes `/etc` and `/usr/include`, a read-only
boot filesystem, private volatile session homes, and a shared
kernel-backed `/tmp`. Each account's private home is shared across its
logins and survives a disconnect. `dmesg` replays the same boot messages printed
on the console. `logger` adds user-tagged records to the shared
eight-entry log. `/var/log/messages` displays these records with
uptime timestamps. Disk-loaded CF builds save the log during the idle
sync, with `sync`, and during a clean halt or reboot. The kernel can
recover the previous log snapshot if the newer copy is damaged.
On disk-loaded CF builds, run `tail -f /var/log/messages` to watch new
entries from another terminal. `tail -f FILE` also follows appends to a
file in `/spool` and starts at the beginning when the name is replaced.
Use `-n 0` for new entries only. Press Ctrl-C or `q` to stop.
`wall MESSAGE` broadcasts up to 72 characters to
the console and every logged-in Telnet session. `w` reports live
sessions, login and idle times, and the
most recent command. `last` lists the twelve most recent login records.
On disk-loaded CF builds, these records survive reboot. An unfinished
session from an earlier boot is marked `previous boot`.
`top` refreshes on VGA and Telnet until you press `q`. Use `top -b` for
a single snapshot. The disk-loaded shell shows process states, user
arena size and residency, accumulated CPU time, and executable names.
The memory line gives the resident user arenas, the total arena pool,
and the memory reported by the BIOS. CPU percentages come from the
last completed 100-tick sample.
`date` reads the AT clock. On the disk-loaded shell, use `date '+%F %R'`
for an ISO date and time through the minute. Formats accept `%Y`, `%y`, `%m`,
`%d`, `%H`, `%M`, `%S`, `%F`, `%R`, `%T`, and `%%`.

The shell supports pipelines of up to four commands, `<`,
`>`, and `>>`, small scripts
with one command per line, and filesystem tools including `ls`, `cd`,
`cat`, `cp`, `mv`, `find`, `grep`, `head`, `tail`, `wc`, and `cmp`. The
disk-loaded `ls` sorts names and uses columns on a terminal. Use `-1` for
one name per line, `-a` for all entries, `-A` to omit `.` and `..`, `-d` to
list the directory itself, `-F` for types, and `-r` for reverse order.
Use `-l` for modes, byte sizes, and available modification times, `-t`
to sort newest first, and `-S` to sort largest first. `-r` reverses the
selected order. Long listings include timestamps from CF and DOS files.
The
text toolbox also includes `cut`, `rev`, `sed`, `sort`, `sum`, `tr`,
`uniq`, `tee`, and POSIX `cksum`. Use `uniq -c` to count adjacent
duplicates, `-d` to select repeated lines, or `-u` to select singletons.
On the disk-loaded shell, `command > /spool/log 2>&1` sends both standard
output and standard error to the file. Use `>>` to append both streams.
Large files supplied with `<` stream through `cat`, `cksum`, `cut`, `grep`,
`head`, `md5`, `more`, `sed`, `tee`, `tr`, and `wc`. For example, `wc -c < /dos/BIG.BIN` can count a file larger
than 64 KiB without copying it into the shell's pipeline buffer.
Use `md5 FILE` for a file checksum or `md5 -q FILE` for the digest alone.
The disk-loaded shell's `tee` can copy piped or redirected input to a spool
file while passing it on to the next pipeline stage. Use `-a` to append.
`grep` defaults to literal patterns and accepts lines up to 3,072 bytes from disk,
or 5,632 bytes with the disk-loaded shell. On CF builds, use `grep -c` to
count selected lines and `grep -q` to stop at the first match with a status
and no output.
On the disk-loaded shell, `grep -E '^(foo|bar)-[0-9]+$' FILE` uses extended
patterns. It supports groups, alternatives, `*`, `+`, `?`, `^`, `$`, `.`,
ASCII bracket ranges and negation, and backslash escapes. Patterns can
use up to 64 matcher states, 12 bracket classes, and eight nested groups.
Counted repetitions, backreferences, and named character classes are
unsupported. [Extended regular expressions](https://man7.org/linux/man-pages/man7/regex.7.html)
`sed` supports `s/old/new/[g]`. On the disk-loaded shell, `cut -c FIRST[-LAST]`
accepts column numbers through 65,535.
The AT CF and disk-loaded shell builds can compare large disk files with
`cmp`. Use `cmp -s` to report the result through the exit status alone.
Run `edit FILE` for full-screen editing on VGA, serial, or Telnet. Arrow
keys, Home, End, Backspace, and Delete work within the editing buffer.
Ctrl-W saves the current file. Home directories and `/tmp` hold files up
to 511 bytes, and `/spool` supports larger files. Ctrl-X exits, and a second
Ctrl-X confirms discarding unsaved changes. Use `ed` for line editing,
with numeric and literal `/text/` addresses. The shell supports cursor
editing and command history.
`history [COUNT]` lists recent commands in order on disk-loaded shells.
The history keeps up to sixteen commands per terminal as space permits.
On disk-loaded shells, type part of a previous command and press Ctrl-R
to find it. Press Ctrl-R again for an older match or Down to return toward
the command you were typing.
On disk-loaded shell builds, press Ctrl-F in `edit` to find literal text,
then Ctrl-N to find the next occurrence. Search wraps at the end of the
file. Press Ctrl-G and enter a line number to jump to it. Escape cancels
either prompt. Page Up and Page Down move by one screen of text.
Press Ctrl-O and enter a new `/spool` pathname to save a copy and continue
editing it. This also works with text opened from mounted source or FAT16
files. Ctrl-O preserves existing destinations. Ctrl-Z reverses the most
recent edit. Press it again to redo that edit.
On disk-loaded shells, `vi FILE` opens the same buffer in normal mode.
Use `i` or `a` to insert text, Escape for normal mode, `dd` to delete a
line, and `u` to undo. Use `:wq` to save and quit or `:q!` to discard
changes. `man 1 vi` lists the supported motion and editing commands.
On the local color VGA console, `viewbmp FILE` displays uncompressed
8-bit indexed BMP images up to 320 by 200 pixels. It reads the image from
CF or FAT16 a row at a time. Press a key to restore the text display.
VGA text output is suspended during viewing, while COM1 remains active.
Run `desk [DIRECTORY]` on the local VGA console for graphical file browsing.
Use the arrows to select entries, Left to go up, and Enter to open a
directory, text file, or BMP. Use N to rename, M to create a directory,
C to change the shell's working directory, and Q or Escape to quit.
Ctrl-L opens a directory by path.
On a compatible PS/2 controller, click an entry to select it and double-click
to open it. Text files open in the graphical editor. Click to place the caret,
or move it with the keyboard. Use Ctrl-W to save, Ctrl-O to save a copy, and
Ctrl-X to return to the same directory and selection. You can use all the
editor commands described above with or without a mouse. Closing the BMP
viewer also returns to the same selection. Use X to run a native executable,
then press a key to return to the file browser.
Use Ctrl-C to copy a file from `/spool`, `/dos`, or another readable volume.
Use Ctrl-X to cut a file or directory in `/spool`. Browse to a destination
in `/spool` and press Ctrl-V to paste. Existing names are preserved, and a
copied file appears after its data is written. A copy can hold up to 32,767 bytes.
Run `make test-bmp` to check the viewer, browser, mouse, and restored console in QEMU.
[VGA mode 13h register settings](https://wiki.osdev.org/VGA_Hardware#Sample_Register_Settings)
[PS/2 mouse packet format](https://wiki.osdev.org/PS/2_Mouse)

Native C programs on disk-loaded builds can use `vga()` from `<sys/vga.h>`
in the foreground on `ttyv0`. Compile and run the included example in the guest.

```sh
cc -o /spool/vgademo /usr/src/usr.bin/vgademo/vgademo.c
/spool/vgademo
```

`VGA_ENTER` opens a blank 320 by 200 indexed display and `VGA_PRESENT` shows
it. `VGA_PALETTE` loads 768 RGB bytes starting at palette index zero.
`VGA_WRITE` copies up to 512 pixel bytes from the buffer to a linear screen
offset. `VGA_TEXT` draws up to 40 eight-pixel VGA font cells at the offset,
with the foreground index in the high byte of `color` and the background in
the low byte. Calls return zero on success and -1 when unavailable or invalid.
`VGA_KEY` returns a queued keyboard byte or -1 if the queue is empty.

Use `VGA_MOUSE_OPEN` with the cursor's palette index in `color` to enable a
PS/2 mouse when present. `VGA_MOUSE_READ` fills a six-byte buffer with the X
and Y coordinates and button flags as three little-endian words. Bits 0 to 2
hold the current buttons and bit 8 reports a new left click, with X and Y
giving its position. Use `VGA_MOUSE_HIDE` before repainting under the pointer.
`VGA_LEAVE` restores text. The kernel also restores text on exit, interrupt,
fault, or stop. A resumed program can request graphics mode again.

Run `browse [DIRECTORY]` on the AT, disk-loaded shell, or non-CF builds
to navigate mounted directories on VGA, serial, or Telnet. Up and Down
select entries, Left goes to the parent, and Enter opens a directory or
opens the selected file in `edit`. Press `c` to use the displayed directory
as the shell's working directory, `r` to refresh, or `q` to return to the shell.
The disk-loaded browser also moves through long directories with Page Up
and Page Down. Press `n` to rename the selected `/spool` entry. Existing
destination names are preserved. Press `m` to create a directory in the
current location.
On the AT CF and disk-loaded CF builds, press `x` to run the selected
native executable without arguments.
These builds also support `export PATH=/dir:/other` to search absolute
directories for native commands in the current session. `which` reports
the selected command. `export PATH=` clears the external command search.
The disk-loaded shell also accepts `NAME=value`, `$NAME`, `${NAME}`,
`export NAME`, and `unset NAME`. The variable table is private to each
terminal session and holds 352 bytes of names, values, and record data.
Use `env` to display exported shell variables. `HOME`, `PWD`, and `TERM`
follow the login, current directory, and terminal. `PATH` can be assigned
using its current value, for example `PATH="$PATH:/spool/bin"`.
`${NAME:-word}` supplies a default for an unset or empty variable, and
`${NAME:+word}` supplies an alternate for a set, nonempty variable. Omit
the colon to test only whether the variable is set. Defaults can nest.

```text
CC=${CC:-cc}
$CC -o hello hello.c
MESSAGE="hello from 286BSD"
echo "$MESSAGE"
[ "$CC" = cc ]
```

The disk-loaded `test` and `[` accept quoted and empty operands, `!`,
string comparisons, signed 16-bit integer comparisons, and file checks
such as `[ -x /bin/sh ]` and `[ -s /etc/passwd ]`. See `man 1 test`.
In scripts, `if` and `elif` accept a condition followed by `; then`, or
`then` on its own line. A completed block returns the status of its
selected branch. The shell supports up to four nested blocks.
Disk scripts can feed literal here-documents to commands. For example,
`cat >conftest.c <<'EOF'` copies the following lines through the line
before `EOF`. The shell uses a CF spool slot for input over 1,024 bytes.
Run `sh FILE [ARG ...]` or execute a path whose first line is `#!/bin/sh`.
Scripts accept up to nine arguments and can read their path with `$0`,
arguments with `$1` through `$9`, and the argument count with `$#`.
`exit STATUS` returns a status to the calling shell. Script arguments
share the shell variable table while that script is running.
The root console can set its search path on boot from `/root/rc`.
Other accounts can set their own startup commands in `.profile` in their
home directory. It runs after login on VGA or Telnet, once per session.
At the prompt, Tab completes built-in commands and file or directory names
at the end of the line. If several names match, it extends the common prefix.
Telnet negotiates terminal type and window size. `more` uses the terminal
height. Press Space to advance a page, Enter to advance one line, or `q`
to quit. With the disk-loaded shell, press `b` to move back a page.
`less FILE` also accepts Page Up and Page Down, and stays open at the end
of a file. Press `g` or Home to return to the beginning. Press `/`, enter
up to 40 characters, and press Enter to find that text after the current
page. The search works across disk sectors without loading the entire file.
With the source disk mounted, `man 1 ls` and related commands show
rendered reference pages from FreeBSD 2.2.8. Those pages describe the
original utilities and their full option sets.
On disk-loaded images, `man 1 nc`, `man 1 fetch`, and `man 1 syslogd`
describe the installed ports. `man 2 poll` and `man 2 getdirentries`
document the corresponding native calls. Use `apropos KEYWORD` or
`man -k KEYWORD` to search the installed pages by description or name.
Use `whatis NAME` or `man -f NAME` for an exact name match. Put multi-word
keywords in quotes.
Use spaces around pipe and redirection operators. The pathname can follow
`>` directly on a here-document line. A stage holds up to
1,024 bytes in RAM. On the disk-loaded shell, larger stages can use an
available spool slot and hold up to 32,767 bytes. Native programs and
the streaming filters can read those stages. An overflowing foreground
producer stops and the shell reports that the pipe is full. `head` closes
the pipe when it has enough lines, so `yes | head -n 3` works with the
guest-compiled `yes`.
Output redirected to `/dev/null` is discarded as it arrives. Files
hold up to 511 bytes, with eight private and twelve
shared file or directory slots. The system binaries are dispatched by
the shell using either short names or their system paths.

Run `sleep 30 &` or `spin`, then use `jobs`, `ps`, `fg PID`, and
`bg PID`. Ctrl-C terminates a foreground child and Ctrl-Z stops it.
`stop PID`, `kill PID`, and `wait PID` work from the prompt. `wait`
collects the child’s status and releases its slot. Job control is
session-local and operates on individual children. Pipelines run
sequentially through the buffer.

### Compile and share a native program

The disk-loaded console starts in `/root` with `README` and `hello.c`.
Run `cc hello.c` and `./a.out` to compile and run the example.

```text
write demo.c #include <stdio.h>
append demo.c int main(void) {
append demo.c int width = 6;
append demo.c puts("Hello from the 80286.");
append demo.c return width * 7; }
cc -o /tmp/hello demo.c
size /tmp/hello
nm /tmp/hello
od /tmp/hello
/tmp/hello
echo $?
ar t /lib/libc.a
```

The program prints its message and exits with status `42`. A second
Telnet user can run the same file. Plain `cc demo.c` builds `./a.out`
for the current shell. The compiler accepts `int main()`,
`int main(void)`, and `int main(int argc, char **argv)` with up to
eight scalar locals per function. An `int` declaration can name several
variables and optionally initialize each one. A file can define up to four
helpers before `main`, with up to two parameters each. The disk-loaded
compiler accepts `char *` parameters and locals alongside integers. Assign
an array, array element address, string literal, argument, zero, or the
result of a helper declared to return `char *`. Use
`p[i]`, `*p`, `p++`, or `p--`, and pass these pointers to file and string
routines. `strchr` and `strrchr` return the first or last matching byte,
including the terminating NUL. A missing character returns a null pointer.
For example, `while (*p) putchar(*p++);` prints a string.
On a disk-loaded build, `execl(path, arg0, ..., 0)` starts a native
executable in the current process. Open descriptors, file positions,
the working directory, and pending standard input carry over.
See `man 3 execl` for the path and argument rules. [FreeBSD 2.2.7 exec(3)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=exec&sektion=3)
`fork()` copies a native worker into the other worker slot on its
terminal, when that slot and a resident arena are available. Parent
and child share open file descriptions and their file positions.
Use `waitpid(pid, status, 0)` to collect a child, or `WNOHANG` to check
without waiting.
`pipe(fd)` gives native programs a read descriptor in `fd[0]` and a
write descriptor in `fd[1]`. The two workers can transfer data concurrently
through a 512-byte queue. Readers see EOF after the last writer closes
and the queue drains.
Local variables use stack frames, so helpers can recurse. A function can
use fixed arrays with checked indices, up to 768 bytes in total on the
disk-loaded builds and 512 bytes on the other builds. The AT CF and
disk-loaded CF builds accept up to four arrays per function.
The other builds accept one. The compiler handles assignments,
`if` / `else`, `while`, `for (;;)`, `break`, `continue`, and `return`.
On the AT CF and disk-loaded CF builds, `for` clauses accept assignment,
conditions, and postfix increment or decrement on integer locals.
A `switch` can contain up to eight integer
or character cases, including fall-through, with two levels of nesting.
An `exit(status)` statement can terminate a program from a helper function.
Conditions support short-circuit `&&` and `||`. Expressions support
parentheses, unary minus, unary `!`, arithmetic, character
constants, decimal, octal, and hexadecimal literals, and function calls.
The disk-loaded compiler also supports `<<`, `>>`, `&`, `^`, `|`, and unary `~`.
Use `sizeof` with supported types, variables, local arrays, and literals.
It returns 80286 byte counts, including the terminating NUL of a string literal.
The disk-loaded compiler accepts identifiers up to 15 characters.
Integer variables support `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `^=`, and `|=`.
Assignments and postfix increments of integer variables can also yield
values inside expressions, as in `while ((ch = getchar()) != EOF)`.
Native `printf` statements accept literal formats with `%d`, `%u`, `%s`,
`%c`, and `%%`, with up to eight arguments.
Comparisons and short-circuit `&&` and `||` can appear in integer
expressions and produce `0` or `1`.
Right shifts of negative integers preserve the sign bit.
The known headers are `stdio.h`,
`stdlib.h`, `string.h`, `unistd.h`, and `sys/types.h`. Programs can take up to
seven arguments. On disk-loaded builds, `getopt(argc, argv, "a:b")` handles
grouped short options and required arguments. The compiler links the
parser and its option state into programs that use it.
The native `<ctype.h>` functions classify ASCII letters, digits and
whitespace, and convert letter case.
The disk-loaded shell accepts single and double quotes and
backslash escapes in native arguments, executable paths, and redirection
paths. Use `''` to pass an empty argument. The preamble accepts up to eight integer
`#define` constants for expressions and array bounds.
On that shell, a final unquoted `&` backgrounds a native command with
arguments. Use `jobs` and `wait PID` to check the job and its exit status.
On CF builds, `man cc`, `man sh`, and `man intro` load their entries
from the root filesystem on demand.

The runtime uses a project-specific flat executable format and a
fixed layout. The ROM tree exposes the actual startup bytes in `/lib/crt0.o`
and the runtime routines `puts`, `fputs`, `putchar`, `getchar`, `atoi`,
`strlen`, `strcmp`, and `sleep` in `/lib/libc.a`. The compiler binds those
routines directly. String routines accept literals and `argv[index]`.
`fputs` accepts `stdout` as its stream.
The disk-loaded compiler also accepts `memcpy` and `memset` and can pass
local arrays to `strlen`, `puts`, and `atoi`.
The disk-loaded compiler supports `logwrite(message)` to append a message
to the kernel log. It returns zero on success and accepts a NUL-terminated
message in a readable buffer of at least 72 bytes.
Native programs can look up their process, parent, user, and group IDs
with `getpid()`, `getppid()`, `getuid()`, and `getgid()`.
The disk-loaded server supports IPv4 datagram sockets through
`socket`, `bind`, `sendto`, `recvfrom`, and `close`. A listener can bind
the interface address, loopback, or all local addresses. Each socket can
hold one datagram of up to 506 bytes while its process runs or is swapped out.
The address buffer is a 16-byte `sockaddr_in`, including its length and
family bytes. The port and address use network byte order. With
`MSG_DONTWAIT`, a call returns -2 when it would block. A blocking send
allows two seconds for ARP and transmit retries. `netstat` lists bound ports.
[FreeBSD 2.2.8 send(2)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=send&sektion=2)

Native server programs can use `resolve(host, address)` from `<netdb.h>`.
It parses an IPv4 literal or uses the system DNS resolver for an A
record. It writes four network-order bytes on success and returns zero.
Errors return -1 for invalid input or an unavailable route, -3 for timeout,
-4 when another query is active, or -5 when there is no matching A
record or the alias limit is reached. Lookups and canonical targets share
the shell `host` command's 64-byte wire-name limit.
[RFC 1035 DNS messages](https://datatracker.ietf.org/doc/html/rfc1035#section-4.1)

Use `socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)` and `connect(fd, addr, 16)`
to open an outbound TCP connection to a remote IPv4 address. The server
reserves two slots for native TCP alongside its Telnet, FTP, and HTTP
services. Use `read`, `write`, and `close` on the descriptor. Reads can
return short counts and return zero after the peer closes its sending side
and the receive queue is empty. Writes can return short counts when the
send queue fills. Closing queues FIN after pending output.
`shutdown(fd, SHUT_WR)` queues FIN and keeps reads available.
`SHUT_RD` discards pending input and makes subsequent reads return EOF.
`SHUT_RDWR` applies both operations.

To receive TCP connections, bind a stream socket to a port with
`bind(fd, addr, 16)`, then call `listen(fd, 1)` and
`accept(fd, peer, peer_len)`. The peer address and length can be zero
when the program only needs the new descriptor. The listener can stay
open between connections. An accepted connection remains usable after
closing the listener. Accepted and outbound connections share two slots,
and the listener queues one connection for acceptance at a time.
[OpenBSD accept(2)](https://man.openbsd.org/accept.2)

Native programs on the disk-loaded server can call
`poll(records, count, timeout_ms)` to wait on terminals, files, and sockets.
Each of up to 32 records holds three 16-bit words for the descriptor,
requested events, and reported events. Pass an `int` array with the native
compiler. A zero timeout checks immediately, and -1 waits indefinitely.
Positive timeouts use the 10 ms kernel tick. The event flags are in
`<poll.h>`. [OpenBSD poll(2)](https://man.openbsd.org/poll.2)

On disk-loaded builds, `gettimeofday(buf, 0)` reads the AT clock as UTC.
The `int[4]` buffer holds the low and high words of the unsigned seconds
since 1970, then two zero words for microseconds. The clock covers 1980
through 2079 at one-second resolution. The prototype is in `<sys/time.h>`.
Set the clock from the root console with `date YYMMDDHHMM[.SS]`.
The RTC is set in UTC, with years 80 through 99 treated as 1980 through
1999 and years 00 through 79 treated as 2000 through 2079.

Native programs have four additional descriptors and inherit the shell's
working directory. On the AT CF and disk-loaded CF builds, `chdir(path)`
changes the calling program's directory, including for relative `open`
calls. `getcwd(buf, size)` writes the path and returns `buf`, or returns
zero when the buffer is too small. The shell keeps its own directory.
Native programs can read stock files and the mounted source volume.
On disk-loaded builds, open a directory with `O_RDONLY` and read it with
`getdirentries(fd, buf, size, basep)`. It returns complete, four-byte-aligned
records, or zero at the end. The directory can be rewound with
`lseek(fd, 0, SEEK_SET)`. The record layout and file type constants are
in `<sys/dirent.h>`. The guest compiler can pass an integer array as the
buffer and a two-word array for the base position.
[FreeBSD 2.2.8 getdirentries(2)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=getdirentries&sektion=2)
On these CF builds, `stat(path, buf)` and `fstat(fd, buf)` return the
file type and a 32-bit byte count. `<sys/stat.h>` describes the layout.
The guest compiler can pass an `int[3]` buffer and read the type, the
low size word, and the high size word in that order.
Native `mkdir`, `rmdir`, and `unlink` use the same writable directories
as the shell. `rmdir` requires an empty directory, and `unlink` keeps an
open descriptor valid until it closes. `mkdir` uses the filesystem's
existing access rules for shared directories and account homes.
On disk-loaded builds, `rename(old, new)` moves or replaces a regular file
within one writable filesystem. CF replacements use the same recovery
journal as `mv` when the files are in different groups.
In shared `/tmp` and their own home, they can create, truncate, append to,
and update regular files up to 511 bytes. `open` accepts `O_RDONLY`,
`O_WRONLY`, `O_RDWR`, `O_CREAT`, `O_EXCL`, `O_TRUNC`, and `O_APPEND`.
Access follows the account's home and shared directory boundaries.
On disk-loaded builds, `dup` and `dup2` let two descriptors share an
open file or socket and its current position. A duplicate remains
usable after the original descriptor closes.
Use `dup2` with destination 0, 1, or 2 to redirect standard input,
output, or error before calling `execl`.
Open descriptors follow shell renames and keep an unlinked file alive
until its last descriptor closes. `read` and `write` carry bytes,
including CRLF and binary data. Standard error goes directly to the
terminal during a pipeline.

The disk-loaded shell can attach large inputs from CF or FAT16 directly
to native programs with `< FILE`. Programs can read, seek, inspect, and
close fd 0. The file stays open while a background job is asleep or
swapped out. For example, `tar -tf - < /spool/backup.tar` lists an archive
through standard input.

`lseek` accepts `SEEK_SET`, `SEEK_CUR`, and `SEEK_END` for regular files.
The guest's signed 16-bit `off_t` can represent seek results through
32767. A failed seek leaves the descriptor's offset alone. A write past
EOF zero-fills the gap in a writable RAM file. `ftruncate` shrinks or
zero-extends writable files within the 511-byte limit and preserves
the offsets of all open descriptors.

`isatty(fd)` identifies terminal descriptors. `ioctl(fd, TIOCGWINSZ, buf)`
returns four little-endian 16-bit fields in an eight-byte buffer. The
fields hold rows, columns, horizontal pixels, and vertical pixels in that
order. Pixel sizes are zero. The guest C compiler uses a `char[8]` array
for this call. The result tracks Telnet window size updates.
On disk-loaded builds, native programs can open `/dev/tty` for direct
access to their session's terminal. It remains usable while the shell
redirects standard input or output. The descriptor supports read, write,
duplication, window-size queries, and `poll()` on the server image.

```text
cc -o fdcat /usr/src/usr.bin/fdcat/fdcat.c
./fdcat /etc/hosts /etc/passwd
echo from stdin | ./fdcat
cc -o fdappend /usr/src/usr.bin/fdappend/fdappend.c
echo more text | ./fdappend notes
cc -o fdlast /usr/src/usr.bin/fdlast/fdlast.c
./fdlast /etc/services 80
cc -o ttysize /usr/src/usr.bin/ttysize/ttysize.c
./ttysize
```

Run `./ttysize -w` to query again on each key and press `q` to exit.

The runtime's `sync()` commits the mounted disk snapshot when present.
The compiler supports computed argument indices and reads individual bytes
with `argv[index][byte]`. Out-of-range argument indices yield an empty
string, and out-of-range byte indices yield zero.
`getchar` reads from the foreground terminal and
treats Ctrl-D as EOF. It can also read a file through `<` or the previous
command’s buffered output through `|`.
`ar t`, `size`, `nm`, `od`, and `strings` inspect real data.
`objdump -d` disassembles common instructions emitted by the C compiler.
The symbols and executable format are specific to this toolchain.

```text
cc -o fold /usr/src/usr.bin/fold/fold.c
echo 12345678 | ./fold 3
```

The guest-buildable `fold` adapts the FreeBSD 2.2.8 display-column logic
and accepts its width as a positional argument.

Run `du -sk /spool` for a directory total in 1 KiB units. By default `du`
reports totals for each directory in 512-byte units. Use `-a` to include
individual files and `-s` for a total per operand. It sums file lengths
rounded up to 512 bytes. `df` reports the spool's free allocation slots.

`diff OLD NEW` compares two regular files up to 32,767 bytes each. It
skips common lines at both ends and writes a normal-format patch for the
changed lines. Its status is zero for identical files, one for differences,
and two on error.
`patch OLD DELTA > NEW` applies a normal-format patch and verifies the
removed text against the original. It writes the result to standard output.

The disk-loaded compiler accepts up to four arguments per C helper.
Each argument can be an integer or a near character pointer.
It supports up to eight file-scope `int` variables, including `static int`,
with integer constant initializers and private storage for each process.
It accepts up to eight nested `#ifdef`, `#ifndef`, and `#if` conditions,
with `#elif`, `#else`, and `#endif`. `#if` and `#elif` accept an integer,
an integer macro, or `defined(NAME)`, with optional `!`.
Define integer constants or empty flags before C declarations or use
`cc -DNAME[=VALUE]`. A quoted include can load these definitions
from a configuration header beside the source file. Headers can be up to
1,023 bytes. The compiler stores up to eight macros with names of up to
15 characters.

For a small program, put a rule such as `demo: demo.c` or `demo: demo.s`
in your `Makefile`. Tab-indented recipe lines run shell commands. Prefix
a command with `@` to suppress its echo. The disk-loaded shell prepares
a recipe's prerequisites from left to right, building those with their
own rules. A spool target is current when it is strictly newer than all
its dated spool prerequisites. Equal or unavailable timestamps trigger
a build. Missing prerequisites and cycles stop the build.
Disk-loaded shells accept Makefiles up to 1,023 bytes and support pipes and
redirection in recipes when `make` runs directly. Each rule or recipe line
can use up to 159 bytes. Recipes expand `$(NAME)` and `${NAME}` from
`NAME = value` assignments, with `CC` set to `cc` by default. Use `$@`
for the target, `$<` for its first prerequisite, and `$$` for a literal
dollar sign. A trailing backslash joins rule or assignment lines, and `#`
starts a comment on those lines unless escaped. Use `make -n` to preview
the commands that would run. The 159-byte limit applies after expansion.
On the disk-loaded shell, a rule with no recipe can group other targets.
Make builds them in the order listed and stops if a build fails.

```makefile
CC = cc
demo: demo.c
	$(CC) -o $@ $<
```

`as -o demo demo.s` builds a worker executable. On disk-loaded builds it
accepts 3,071 bytes of source, 2,560 bytes of code, 32 labels, and `db` or
`dw` lists. It supports byte and word registers in `mov`, `add`, `sub`,
`cmp`, and `xor`, along with `loop` and `int`. Register operands can be
paired with memory addresses such as `[0x1000]`, `[bp-2]`, and
`[bx+si+16]`. The register selects byte or word access.
Immediate operands, absolute memory operands, and `db` and `dw` data
can refer to labels with a numeric displacement, such as `[table+2]`.
Use `org` before emitting code or data to specify the base address for
absolute label references. The default origin is zero. Declare numeric
constants with `NAME equ NUMBER`. Use a previously defined constant in
`org`, or use a constant anywhere an absolute label is accepted.
`db` also accepts quoted bytes. Use `SIZE equ $ - LABEL` to get the length
of data starting at a label. Build and run the supplied example.

```text
srcmount
as -o /spool/asmhello /usr/src/ports/hello.s
/spool/asmhello
```

Use `as -b -o FILE SOURCE` to write raw machine code. `times N db VALUE`
and `times N dw VALUE` repeat a data value. `times N - ($ - $$) db 0`
pads the output to byte position `N`. The supplied boot-sector example
uses this form to place its signature at bytes 510 and 511.
`/usr/src/ports/pmboot.s` is a second boot sector. It sets up a descriptor
table, enters 286 protected mode, and writes directly to VGA text memory.
The native assembler accepts `lgdt` and `lidt` with memory operands,
`lmsw` with a word register, register moves to and from segment registers,
and far jumps with a segment and offset.

```text
as -b -o /spool/bootdemo.bin /usr/src/ports/bootdemo.s
uuencode /spool/bootdemo.bin BOOTDEMO.BIN
```

The clock module keeps its 96-byte limit. The assembler's two passes
resolve up to eight labels for `call`, `jmp`, `jz`, and `jnz`.
A program can use 16-bit register stack operations and simple arithmetic.
A two-line source containing `mov ax, 37` and `ret` returns status 37
when run.

The shell searches `$HOME/bin` after its system commands. With the source
disk mounted, run the installer from your home directory to compile seven
ports and call them by name. A full install uses all eight of the account's
file records, including the `bin` directory.

```text
srcmount
cd
sh /usr/src/ports/install.sh
jot 4 -2
echo 123456 | colrm 2 4
echo Hello | rot13
```

To install selected targets, create `bin` and run
`make -f /usr/src/ports/Makefile bin/jot`, substituting the target you want.
On the disk-loaded workstation and server images, run `srcmount` and
the installer for your image to rebuild the ports into `/spool/bin`.

```text
sh /usr/src/ports/install-workstation.sh
sh /usr/src/ports/install-server.sh
```

The workstation installer builds eighteen ports. The server installer
builds ten. They also work on a fresh writable CF image with spool
subdirectories. Use `export PATH=/spool/bin` to run the tools by name.
The `cal`
port accepts a numeric month and a four-digit Gregorian year from 1800.
`dd` copies binary data with `if=FILE`, `of=FILE`, `bs=BYTES` up to 512,
and `count=BLOCKS`. Omit an input or output file, or use `-`, for the
corresponding standard stream.
On the disk-loaded shell, build `comm`, `pax`, `stat`, `tar`, or `untar` with
`make -f /usr/src/ports/extra/Makefile.cf /spool/bin/comm`, substituting the
target pathname. All five are installed on the workstation image. `comm` compares
two sorted text files, using `-1`, `-2`, and `-3` to suppress output columns.
One input can be `-` for standard input. It accepts lines up to 255 bytes.
`stat FILE` reports the type and full 32-bit length. Use `stat -f %z FILE`
to print only the length in bytes.
`tar -tf ARCHIVE` lists an uncompressed
V7 or USTAR archive, and `tar -xOf ARCHIVE MEMBER` writes the first matching
regular member to standard output. Use `-` for standard input. For binary
members, redirect the output to a spool file.
Use `pax -w FILE [FILE ...] > /spool/backup.tar` to write a USTAR archive
of regular files up to 32,767 bytes each and recursively include directory
operands. The archive uses relative member names and records fixed
ownership, mode, and times. Paths can be up to 63 bytes and traversal
can descend up to 18 levels below each operand.
Run `untar ARCHIVE` from a writable destination directory to restore
regular files and directories. It creates needed parents, preserves
existing files, and requires relative member names within the destination.
Use `untar - < ARCHIVE` to read through standard input.
`jot` generates ascending integers from an optional start value, and
`unexpand` converts leading blanks using eight-column tab stops.
The CF workstation includes `expand -t WIDTH [FILE ...]`, with support
for redirected and piped input. It builds natively using `getopt` and
`isdigit` and leaves bytes outside tab expansion unchanged.
The separate `/usr/src/ports/echo.c` port can be compiled as `bsd-echo`.
It includes the historical `-n` option and the final `\c` suffix.
Build `fmt.c` separately for paragraph wrapping and `catn.c` for line
numbering. Both are filters that read standard input. `catn -b` skips
empty lines, and `catn -n` counts every line.
The FreeBSD `file2c.c` port emits a comma-separated list of input bytes,
with optional opening and closing lines supplied as arguments. As with
other native text filters, CRLF input is delivered as LF.
The full source disk includes `/usr/src/ports/extra/printf.c`. It takes
one format word with `%d`, `%s`, and `%%`, and understands `\n` and `\t`.

## Build from inside 286BSD

The guest can compile native utilities with `make world` and reassemble a
bootable kernel with `make bootstrap`. Build commands and toolchain
requirements are in [Rebuilding 286BSD](docs/rebuilding.md).

### Run with root files and swap on the DOS CF card

`make cf-partition` builds `build/286ATCF.COM` and a 4 MiB
`build/cf-partition.img`. Set `DISK` to a new image path for subsequent
builds. Use an inactive primary MBR partition of type
`0xda`, at least 8192 sectors long, separate from the DOS partition.
Write the image at the start of that partition and launch `286ATCF.COM`
from DOS. The loader expects a CF card in True IDE mode as primary ATA
master. The image is a partition payload, so writing it to sector zero
of the card would overwrite the DOS partition table.

The kernel keeps the paths and shell commands in memory and reads
stock text files from CF when they are opened. The COM and partition
image must come from the same build to load the stock root files.
The console shell can still open saved homes and `/spool` when the
installed root files are from an earlier build. The partition
also provides the source overlay, snapshots, and swap. `srcmount` reads
the source index a sector at a time using a 512-byte conventional-memory
cache. Both shell commands and native programs search newly written indexes
by pathname order. New CF images pack adjacent source files into shared
sectors and use free sectors beyond the spool groups when needed.
Earlier source images still mount. The kernel enables
swap automatically when the partition has the expected swap layout.

From the local console, run `mount_msdos` to mount the card's primary
FAT16 partition read-only at `/dos`. The disk-loaded shell displays ASCII
VFAT long names and accepts either case through the long name or 8.3
alias. An invalid or non-ASCII long name falls back to its short alias.
The total path limit is 63 bytes. The embedded shell uses 8.3 names.
Use `ls`, `cd`, `cat`, `head`, `more`, and
`cksum`, `wc`, `grep` or open a file from a native program. These reads follow fragmented FAT
chains and handle files larger than 64 KiB. Copies into a RAM directory are
limited to 511 bytes. The CF test exercises the mount with 1 MiB of emulated RAM.
With the disk-loaded shell, `find /dos -type f -name '*.TXT'` walks FAT16
directories and matches the displayed names. Use `-type d` for
directories or `-type c` for character devices. The shell accepts quoted
paths and name patterns.

The partition image provides a shared `/spool` with 56 disk-backed slots.
Each file can hold up to 32,767 bytes. Native programs can
create, read, overwrite, append, seek, and truncate its files. The shell
can list and remove them. `cat`, `head`, `more`, `cksum`, `wc`, and `grep` stream
their contents. The disk-loaded shell build caches four CF root or spool
data sectors for native reads, shell streaming, and FTP and HTTP downloads.
`diskctl cache` reports
hits and misses, with counters that wrap at 65,536.
On the AT and disk-loaded shell builds, `cp /dos/REPORT.TXT /spool/report`
streams the copy directly to CF and `tail` scans spool files backward
from the end. The disk-loaded shell can also take the tail of stock root
and mounted source files. The guest C example can copy a DOS file to a new
spool file.

```text
cc -o /tmp/fdcp /usr/src/usr.bin/fdcp/fdcp.c
/tmp/fdcp /dos/REPORT.TXT /spool/report
```

On the AT and disk-loaded shell builds, `cc -o /spool/prog source.c` saves a program directly
to CF. Run it by pathname, including after reboot. Executables on CF can
hold up to 2,560 bytes of code with the disk-loaded shell or 2,048 bytes
with the embedded AT shell. Both support up to 512 bytes of literals.
The disk-loaded compiler accepts source files of up to 5,631 bytes.
Earlier native binaries still run. The loader and binary inspection commands read larger
executables into the compiler's existing workspace. Ordinary buffered
commands accept spool files up to 1528 bytes.
`write` and `append` work with spool paths on all CF builds. On the AT and
disk-loaded shell builds, `>` and `>>` stream to spool files up to the file
size limit. The `ed` and `edit` editors reuse the compiler workspace to
open and save spool files. Their limit is 5,439 bytes with the disk-loaded
shell and 2,815 bytes with the embedded AT shell.
`sh /spool/script.sh` reads a script incrementally, with up to 159 bytes
per command line. The disk-loaded shell also streams scripts from `/dos`
and the mounted `/usr/src` source volume. On the AT and disk-loaded shell
builds, scripts support
`if COMMAND`, `then`, `else`, and `fi` on separate lines, with up to four nested
conditionals. `$?` reports the previous command's exit status inside a script.

File data is written directly to CF. Each group of seven files commits name
and length updates to its own pair of checksummed directory sectors.
`mv` renames spool files in place. The disk-loaded kernel can replace a file
in another directory group using a three-sector redo journal. Boot the disk
with 286BSD 1.05 or later to recover an interrupted replacement before editing
it offline or booting an earlier kernel. Embedded shells require both files
to share a directory group for replacement.
`df` reports occupied and available file slots on `/spool`.
Older 4608-sector partitions retain their seven spool files. Older
4096-sector partitions can boot with their RAM filesystems and snapshots.

Build a new image with `CF_DIRS=1` to enable subdirectories in `/spool`.
Directories use one slot each. The shell supports `mkdir`, `cd`, `ls`,
`find`, `rmdir` for empty directories, and `mv` of a directory to a new name.
Use `cfspool` with a relative path such as `notes/today.txt` to transfer
a file in a subdirectory. Earlier images use their flat directory format.
Build with `CF_WIDE=1` for 112 slots with subdirectories. Every file can
still hold 32,767 bytes. The wide image uses a 6 MiB partition, or a 7 MiB
whole disk with `make cf-boot`. This format needs the current kernel and
`cfspool` tool. The kernel still mounts existing smaller spool volumes.

With the guest stopped, `cfspool` can list, import, and export files in a
raw partition or whole-disk image. Import uses a new spool name and export
creates a new host file.

```sh
node tools/cfspool.mjs put build/cf-boot.img hello.c hello.c
node tools/cfspool.mjs ls build/cf-boot.img
node tools/cfspool.mjs get build/cf-boot.img 'result file.txt' './result file.txt'
```

The CF build also restores the latest valid snapshot of `/tmp`, `/root`,
and `/home` at boot. It can stage snapshots in conventional memory if
there is about 26 KiB free after reserving the kernel and process arenas.
Every 30 seconds it saves pending changes. `sync` flushes them immediately,
and `diskctl off` flushes them before disabling snapshots. `mount` and
`diskctl` show the current backing. If every snapshot is corrupt, the
shell starts with a RAM-only `/tmp` and home directories.
`halt` and `reboot` flush the mounted snapshots before stopping or resetting.
On boot the root console runs `/root/rc` once if the restored home contains
that file. Save it with `sync` to use it on the next boot.

The AT CF build reserves 278 KiB for process arenas with the embedded
shell and 270 KiB with the disk-loaded shell. The network CF build uses
253 KiB or 271 KiB, respectively. All CF builds have four worker banks shared by eight
worker slots. Swap writes only sectors
that differ from the shared worker startup image, including any changed
code, data, and stack. Reloading starts with the startup image and restores
the changed sectors in a single ATA transfer.

A worker started from `/spool` can reload clean code sectors from its
executable during swap-in. The disk-loaded shell build can omit up to five
sectors, and the embedded AT build can omit up to four. The kernel compares
the resident bytes before omitting a sector from the swap write and verifies
the executable checksum before resume. It reads the executable into a
shared 3 KiB cache in one ATA request. The file stays pinned against writes
while used by the worker, even if its original name is removed. `swapctl`
counts transfers to and from the swap extent.

### Boot a standalone CF image

`make cf-boot` writes `build/cf-boot.img`, normally a 5 MiB whole-disk image for a
dedicated primary ATA master. The MBR uses BIOS CHS reads to load and
verify the kernel. The kernel then mounts the root files, swap, snapshots,
and `/spool` from the same disk. The standalone image has a single 286BSD
partition. Use `make cf-partition` when keeping DOS on the card.
Set `CF_NET=1` with either target to build the NE2000 server variant.
Set `CF_SPLIT_SHELL=1` to store the shell template and command overlays
in their own CF extent. The kernel verifies the template when it starts a
shell. If the template is missing or damaged, `ttyv0` offers a built-in
recovery console with reboot and halt commands. The compiler and
assembler, the editors and file browser, the text filters, and the
administration tools share one area. Each group is read and verified when invoked, and the shell
clears that area on return. A damaged group reports an error and leaves
the shell usable.
The AT and server images store the language group and compiler library
before the main shell template. The AT area follows virtual-console swap.
The server stores the assembler in a separate extent before the language group.
The language commands use the shared overlay window. The compiler
loads library support into its read buffer as needed while building a program.
Use this layout with `CF_NET=1` for the server or `CF_VT_SWAP=1` for the
low-memory AT build.

The AT builds provide four VGA consoles. Use Alt+F1 through Alt+F4 to
switch between them. `ttyv0` starts as root and mirrors COM1. The other
consoles start a login prompt when selected and accept `guest`, `games`,
or `operator`. The AT build skips the TCP buffers and keeps a single
sector of packet scratch for disk I/O.

Set `CF_VT_SWAP=1` with `make cf-boot` or `make cf-partition` to build
the smaller AT variant. `ttyv0` stays resident and the other three
consoles share one shell arena. Switching between those three saves or
reloads the shell on the marked CF partition and keeps each VGA page
in memory. Switches skip sectors filled with zeros. `swapctl` reports
console I/O separately from worker I/O. The process arenas use 151 KiB
with the embedded shell and 147 KiB with the disk-loaded shell.
Combining this variant with `CF_SPLIT_SHELL=1` lets console swap read the
verified shell template and write only sectors that differ from it. A
parked console also reloads unchanged sectors of its active command from
the verified overlay on CF. A failed template or overlay check while
parking falls back to saving the resident contents against a zeroed arena.
`swapctl` reports template reads, overlay reads, and swap writes separately.

The release archive includes 7 MiB workstation, server, and low-memory
images with 112 spool slots. All three load the shell template from CF.
`ls -l` shows UTC modification times for files written to `/spool` and
files imported with `cfspool`. The timestamp is stored with the directory
entry and follows the file on rename.
The workstation image comes with eighteen native
ports in `/spool/bin` and adds them to root's search path on boot. The
separate DOS coexistence partition uses the 56-slot format.
Run `make release` with NASM, Node.js, QEMU, and `zip` to build the
versioned archive under `build/`. It installs the workstation ports and
the server's `cron`, `diff`, `du`, `fetch`, `ftp`, `ftpget`, `nc`, `patch`,
`syslogd`, and `telnet` in QEMU and verifies them after reboot before packaging.
The guest source volume includes this README at `/usr/src/README.md`.
Disk source volumes hold up to 1,024 entries. CF builds can read additional
source files in the reserved sectors between the bootstrap data and the
source index. Source images using the original data area still mount.
The archive also includes the host test and release scripts.

```sh
make run-cf
make run-cf CF_NET=1 DISK=build/cf-server.img
make run-cf DISK=build/cf-lowmem.img
```

The server command attaches the NE2000 and forwards its ports to loopback.
To generate a fresh workstation image, run
`make cf-boot CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/fresh.img`.
`make test-cf-286` checks standalone boot in DOSBox-X with 1 MiB and a
286 CPU selected. `make test-cf-server` boots the network image in QEMU
and exercises the server over a private virtual link.
`make test-cf-dirs` runs the hierarchical spool and reboot checks.

### Save shared files and swap stopped workers

The marked secondary IDE disk also reserves space for two file snapshots
and stopped workers. From the local console, run `diskctl mount` to load
the newest valid snapshot. Run `sync` to save `/tmp` and the four account
homes. Mounting again after reboot reloads them. Each snapshot has
checksums and a generation number so the loader can fall back to an
earlier slot. Disks written by earlier releases still restore `/tmp`.

`swapctl on` puts eight worker slots behind four resident memory
banks. When a worker needs a bank, the kernel can evict a stopped or
sleeping worker to the marked disk. `bg` or `fg` reads a stopped
worker back. A sleeping worker can page back in automatically at
its deadline. The guest
reserves enough conventional address space for the fallback layout.
The kernel checks the disk marker before any snapshot or swap write.
`swapctl` reports the sectors transferred by completed swaps.

## Verification

The emulator commands and coverage are in [the verification guide](docs/verification.md).

## FreeBSD source

The bundled `true` and `false` are translations of FreeBSD 2.2.8
utilities. The guest C compiler can also compile their original source,
the original `yes.c` with its K&R-style parameters, and `bin/sync/sync.c`.
`uname -a` uses the BSD field order. `uname -m` and `uname -p` report
`i286`, `uname -o` reports `286BSD`, and `uname -i` reports `GENERIC`.
`uname -r` prints the release number.
`basename` and `dirname` follow the original lexical algorithms.
`cksum` uses the imported CRC table, and `/etc/services` and
`/etc/protocols` include selected entries from the historical files.
The `uniq` group selection follows the original `show()` routine.
The guest-buildable `rot13` adapts the fixed-rotation path of Berkeley
`caesar`. The AT reset follows the keyboard-controller path of
FreeBSD's `cpu_reset()`.
The `strlen` and `strcmp` routines follow the original FreeBSD pointer walks.
The unmodified source and the notices are in `vendor/freebsd-2.2.8`.
To regenerate the imports and reference pages with `mandoc`, run
`make import-base FREEBSD_SRC=../freebsd-src-official`.

This product includes software developed by the University of California,
Berkeley and its contributors.
