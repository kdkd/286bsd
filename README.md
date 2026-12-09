# 286BSD 5.40

286BSD is a BSD-inspired operating system for the Intel 80286. FreeDOS can
launch its COM loader, which switches the machine into protected mode
and starts the kernel. Reset the machine to return to DOS. The CF build can
also boot directly from a primary ATA master.

## Quickstart

Install GNU Make, NASM, Node.js, and QEMU. From a checkout or an extracted
release archive, run this on the host.

```sh
make run-server
```

The first run from a checkout builds `build/cf-server.img` and installs the
workstation and server tools. Later runs use the same writable disk. The
release archive already contains the populated image.

At the `at286%` prompt, try these commands.

```sh
uname -a
ls -1 /spool/bin
look CON
zrun /spool/midnight.z3
```

Run `desk` in the QEMU VGA window to use the desktop. For a remote shell,
run `telnet 127.0.0.1 2323` in another host terminal and log in as `guest`.
In that session, run `export PATH=/spool/bin:$PATH` to find the installed
tools by name. Set `PORT=2324` on the `make run-server` command to choose a
different Telnet port.

Use `make release` to build a ZIP with the server, workstation, DOS, and
floppy images. Use `make release-xtide` for the FreeDOS server bundle on
an XTIDE-equipped AT. See [the DOS CF guide](docs/dos-cf.md) for setup.

## Build and boot

NASM and Node.js build the system image. GNU Make drives the build.
QEMU and DOSBox-X run the demos, and mtools adds the loader to a FreeDOS
floppy image. See the [boot and memory layout](docs/cf-storage.md#boot-and-memory-layout)
for process sizes and how the kernel loads files from CF.
The disk-loaded AT workstation can assemble both its own kernel and
the network server kernel from source inside 286BSD. See the [native build instructions](docs/rebuilding.md#assemble-the-at-kernel-from-source).

The workstation image from the archive boots with `run-cf`.

```sh
make run-cf DISK=build/cf-boot.img
```

`make run-server` also forwards HTTP to `127.0.0.1:8080`. Set `DISK` to boot
a different server image. Use these commands for the smaller floppy demo.

```sh
make
make run
# In another terminal
telnet 127.0.0.1 2323
```

The QEMU test boot image uses an ISA NE2000 at I/O port `0x300`. QEMU
forwards the loopback port to guest `10.0.2.15:23`. Remote accounts are
`guest`, `games`, and `operator`, all passwordless. The console starts as `root`. Keep the
Telnet demo on loopback or an isolated retro network.
The disk-loaded image includes a README in each account's home directory
and a small native C example in the guest home.

The disk-loaded shell supports `if`, `case`, `for`, `while`, and `until`
in disk scripts. Use a standalone assignment such as `ARCH=$(uname -m)`
or `` ARCH=`uname -m` `` to capture a simple command's output. See `man sh`
for the syntax and limits.
Use `command NAME [ARG ...]` to run a tool, or `command -v NAME` and
`command -V NAME` to locate or describe it.
Use `mkdir -p DIR ...` to create missing parent directories on CF or in RAM.
On disk-loaded shells, quote paths with spaces when using `cd`, `mkdir`,
`cp`, or `mv`.

Anonymous passive FTP serves `/pub` and shared `/tmp`. Uploads to
`/tmp` are limited to 511 bytes and commit when the data connection
closes cleanly. The published COM is the running image. The port forwarded for passive data
defaults to 2120 on both sides. The TFTP server publishes `286BSD.COM`
in octet mode on host ports 6969 for requests and 1069 for transfers.
The TFTP client uses the configured route. RAM destinations hold up to
511 bytes. Pass `-` to send the file to standard output. On the disk-loaded
shell server, the client can stream multi-block transfers through stdout
or directly to `/spool`, with a 65,535-byte limit per spool file. A spool
download starts writing after the first valid block and saves any received
prefix if the transfer fails.
The packaged server includes `/spool/bin/tftpput HOST LOCAL REMOTE` for
octet-mode uploads to a TFTP server that accepts writes.

With `CF_SPLIT_SHELL=1` and `CF_DIRS=1`, create `/spool/ftp` in the guest
to publish the files directly inside it through the anonymous FTP `/cf`
directory. The server lists them and streams downloads up to 65,535 bytes.
Subdirectories of `/spool/ftp` stay outside the FTP view.
The disk-loaded server accepts a `REST` byte offset for a resumed download.
Use `curl -C - -u anonymous:guest ftp://127.0.0.1:2121/cf/demo.bin -o demo.bin`
to continue a partial local download. [RFC 3659, section 5](https://datatracker.ietf.org/doc/html/rfc3659#section-5)

Create `/spool/incoming` to enable anonymous FTP uploads to `/incoming`.
The server lists completed uploads there. Uploads can create files up to
65,535 bytes and become visible when the data connection closes cleanly.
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

[Enable the CGI status page](docs/dos-cf.md#cgi-status-page).

Run `inetd` to see which built-in services accept new requests. From the
root console, use commands such as `inetd telnet off` or `inetd http on`.
The same controls are available for FTP and TFTP. Existing connections
and transfers can finish. Add the commands to `/root/rc` to apply them
at boot.

For an outbound session from the disk-loaded server, run `telnet HOST` or
`telnet HOST PORT`. The client resolves IPv4 names and negotiates ECHO and
SUPPRESS-GO-AHEAD. Press Ctrl-] for the `telnet>` prompt, then type `quit`
or press Return to resume. [Telnet protocol, RFC 854](https://www.rfc-editor.org/rfc/rfc854.html)

Run `finger USER@HOST` on the server image to query a remote Finger service.
Use `finger @HOST` to list remote users, `-l` to request more detail, or
append `:PORT` to the host to select a different TCP port.
[Finger protocol, RFC 1288](https://www.rfc-editor.org/rfc/rfc1288.html)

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

Use `/spool/bin/fetch -o /spool/demo.c http://192.0.2.1:8000/demo.c`
to download a file over HTTP. The host may be a numeric IPv4 address or
a name that resolves to an IPv4 address. The client preserves the host and port
in the HTTP `Host` header. It writes the
body of a 200 response to standard output and reports transfer errors on
standard error. It accepts a 32-bit unsigned Content-Length or a body
delimited by the remote connection closing. [HTTP/1.0 message length](https://www.rfc-editor.org/rfc/rfc1945#section-7.2.2)
Use `fetch -s URL` to request the size with HTTP HEAD and print the
advertised byte count. [FreeBSD fetch(1)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+9.2-RELEASE+and+Ports&query=fetch&sektion=1)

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

On the disk-loaded server, `netstat -s` shows NE2000 frame totals,
ARP packets addressed to this host, and accepted IPv4 packets by
protocol. `netstat -i` shows the interface's 32-bit frame totals.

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
Use `head -c COUNT FILE` or `tail -c COUNT FILE` to print the first or
last COUNT bytes of a file. Byte counts and DOS file offsets can exceed
64 KiB. A pipeline ending in `head -c` keeps only the requested prefix
when it fits in one spool file.
The released CF workstation and server images include the original
FreeBSD `yes` command. Try `yes ready | head -n 3`.
Run `/spool/bin/tput cols` or `/spool/bin/tput lines` to get the live
terminal size in a script. `man tput` lists the supported terminal controls.
Use `getconf PATH`, `getconf PATH_MAX .`, or `getconf -a .` in build
scripts to query the default command path and the native ABI limits.
The native `awk` supports a literal pattern and a field-printing rule.
Try `awk -F: '{print NR, $1, NF}' /etc/passwd` from the CF shell.
`tsort` orders dependency pairs from a file or pipeline. For example,
`printf 'cc lib\nlib app\n' | tsort` prints `cc`, `lib`, and `app`
in build order. [FreeBSD tsort(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=tsort&sektion=1)
Use `od -An -tx1 FILE` for a hexadecimal byte dump or `od -An -tu1`
for decimal bytes from a pipe. Both formats omit address columns.
`wall MESSAGE` broadcasts up to 72 characters to
the console and every logged-in Telnet session. `w` reports live
sessions and their login and idle times. On disk-loaded CF builds it
shows the foreground command, or `idle` at the prompt.
Use `w USER` to select one account and `w -h` to
omit headings. `last` lists the twelve most recent login records.
On disk-loaded CF builds, `last USER ...` selects accounts.
Use `last -n NUMBER` to limit the number of matching rows.
On disk-loaded CF builds, these records survive reboot. An unfinished
session from an earlier boot is marked `previous boot`. Times are UTC.
Older records and records made without a working clock show seconds after
boot.
On the disk-loaded shell, `ps -p PID` selects one process, and
`ps aux` adds the account name and accumulated CPU time. Both `ps`
and `jobs` show the executable name of native programs, including
swapped-out workers.
`top` refreshes on VGA and Telnet until you press `q`. Use `top -b` for
a single snapshot. Pipes and output redirection also take one snapshot
by default. On the disk-loaded shell, `-d COUNT` sets the number of
snapshots and `-s SECONDS` sets the refresh interval. It shows process states, user
arena size and residency, accumulated CPU time, and executable names.
The memory line gives the resident user arenas, the total arena pool,
and the memory reported by the BIOS. CPU percentages come from the
last completed 100-tick sample. [FreeBSD 4.6 top(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+4.6-RELEASE&query=top&sektion=1)
On disk-loaded images, `uptime`, `w`, and `top` show 1-, 5-, and
15-minute load averages. The kernel samples runnable workers every
five seconds. Console and Telnet shells poll for input outside this
worker count. [FreeBSD load-average calculation](https://cgit.freebsd.org/src/tree/sys/kern/kern_synch.c?id=057f1760a8171825b260dad27502f74ed5f69faf)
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
selected order. Use `-lT` for seconds and the year on CF and DOS files,
`-lh` for rounded sizes in KiB, MiB, or GiB, or `-f` to show entries in
storage order, including dotfiles. Plain `-l` shows the year when the
modification time is at least 182 days from now. [FreeBSD 2.2.8 ls(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=ls&sektion=1)
Give `ls` several paths to list files together, followed by the contents of
each directory under its own heading. Quote paths with spaces in the list.
Use `ls -R` to list subdirectories in order, up to 16 levels deep.
The disk-loaded shell accepts quoted paths and escapes in `cat`,
`write`, and `append`. The two writing commands preserve leading
spaces in the text after the first separator.
Both `basename` and `dirname` accept quoted paths, including empty
strings. Quote any spaces in the optional `basename` suffix.
On disk-loaded shells, `cat` accepts `-n` to number all lines, `-b` to number
nonblank lines, and `-s` to squeeze runs of blank lines. It preserves input
line endings, including a last line without a newline.
The
text toolbox also includes `cut`, `rev`, `sed`, `sort`, `sum`, `tr`,
`uniq`, `tee`, and POSIX `cksum`. Use `uniq -c` to count adjacent
duplicates, `-d` to select repeated lines, or `-u` to select singletons.
`rev` reverses each line and accepts CF files and pipelines.
On disk-loaded shells, `uniq` streams CF files and spill-backed pipes,
counts groups with 32-bit totals, and accepts lines up to 1,536 bytes.
On disk-loaded shells, `sort -u` sorts and removes duplicate lines.
Use `sort -n` to compare leading decimal numbers exactly, including
fractions and values wider than a machine word. With `-nu`, lines with
the same numeric value count as duplicates. [FreeBSD 4.9 sort(1)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+4.9-RELEASE&query=sort&sektion=1)
Add `-r` for reverse order. The input can come from CF or a pipeline
and fit up to 96 lines in 6,384 bytes.
Use `look PREFIX [FILE]` to find matching lines in sorted text. Without a
file, it searches `/usr/share/dict/words` and ignores case and punctuation.
Use `-f` or `-d` to apply those rules to a supplied file.
[FreeBSD look(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.5-RELEASE&query=look&sektion=1)
On the disk-loaded shell, `command > /spool/log 2>&1` sends both standard
output and standard error to the file. Use `>>` to append both streams.
Put `2>/dev/null` at the end of a command to discard native standard
error, shell trace, and compiler syntax and preprocessor errors. Standard output
still follows its own destination.
Disk-loaded pipelines accept up to eight commands.
Large files supplied with `<` stream through `cat`, `cksum`, `cmp`, `cut`, `grep`,
`head`, `md5`, `more`, `sed`, `tail`, `tee`, `tr`, and `wc`. For example, `wc -c < /dos/BIG.BIN` can count a file larger
than 64 KiB without copying it into the shell's pipeline buffer.
Use `md5 FILE` for a file checksum or `md5 -q FILE` for the digest alone.
The disk-loaded shell's `tee` can copy piped or redirected input to a spool
file while passing it on to the next pipeline stage. Use `-a` to append.
`grep` defaults to literal patterns and accepts lines up to 3,072 bytes from disk,
or 6,384 bytes with the disk-loaded shell. On CF builds, use `grep -c` to
count selected lines and `grep -q` to stop at the first match with a status
and no output.
On the disk-loaded shell, `grep -E '^(foo|bar)-[0-9]+$' FILE` uses extended
patterns. It supports groups, alternatives, `*`, `+`, `?`, `^`, `$`, `.`,
ASCII bracket ranges and negation, and backslash escapes. Patterns can
use up to 64 matcher states, 12 bracket classes, and eight nested groups.
Counted repetitions, backreferences, and named character classes are
unsupported. [Extended regular expressions](https://man7.org/linux/man-pages/man7/regex.7.html)
Use `-F` for literal matching, `-x` to match a complete line, or
`-e PATTERN` to search for a pattern that begins with a dash. Quote
patterns and filenames that contain spaces.
When given several files, `grep` prefixes matches and counts with
their filenames. Use `-h` for plain output or `-l` to list matching files.
`sed` supports `s/old/new/[g]`. The disk-loaded shell also accepts patterns
in substitutions, `p` to print changed lines, and `y/from/to/` to translate
bytes. Use
`sed -n '2,5p'` to print lines 2 through 5 and `sed '2,5d'` to omit them.
Use `sed -n '$p'` for the last line. Regular expression addresses work
with both `p` and `d`. For example, `sed -n '/^root:/p' /etc/passwd`
prints matching account lines. Use `-E` for extended expression syntax.
`cut -c FIRST[-LAST]`
accepts column numbers through 65,535. Use `cut -d ':' -f 2-3` to select
fields separated by colons. Field mode uses tabs by default and accepts
`-s` to skip lines without a delimiter.
The released CF images ship a native `tr` that supports byte ranges,
octal escapes, ASCII character classes, deletion, and squeezing.
Use `tr -cd '[:print:]' < FILE` to keep printable ASCII bytes.
The AT CF and disk-loaded shell builds can compare large disk files with
`cmp`. The disk-loaded shell reports the first differing byte and line
or names the shorter file. Quote names containing spaces and use `-` for
standard input. Use `cmp -l` to list differing bytes in octal or `cmp -s`
for the exit status alone.
Use `hexdump -C FILE` or `hd FILE` on the released CF systems for
hexadecimal and ASCII. Use `-s OFFSET` to skip bytes and `-n COUNT`
to limit the bytes shown. Omit FILE to read standard input.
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
Use `i` or `a` to insert text and Escape to return to normal mode.
Use `yy` to copy a line, `dd` to cut it, and `p` or `P` to put it
below or above the cursor. Press `u` to undo. Use `:wq` to save and quit or `:q!` to discard
changes. Use `:w /spool/copy` to write a copy and keep editing. `:wq`
with a new pathname writes the copy and quits. `man 1 vi` lists the
supported motion and editing commands.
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
copied file appears after its data is written. A copy can hold up to 65,535 bytes.
Run `make test-bmp` to check the viewer, browser, mouse, and restored console in QEMU.
[VGA mode 13h register settings](https://wiki.osdev.org/VGA_Hardware#Sample_Register_Settings)
[PS/2 mouse packet format](https://wiki.osdev.org/PS/2_Mouse)

Native C programs on disk-loaded builds can use `vga()` from `<sys/vga.h>`
in the foreground on `ttyv0`. Compile and run the included example in the guest.

```sh
cc -o /spool/vgademo /usr/src/usr.bin/vgademo/vgademo.c
/spool/vgademo
```

See the [VGA programming reference](docs/rebuilding.md#program-the-vga-console)
for the display, keyboard, and mouse calls.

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
Use `export PATH=/dir:/other` to search directories for native commands.
The disk-loaded shell accepts relative paths and uses the current directory
for empty entries. `which` reports the selected command.
The disk-loaded shell also accepts `NAME=value`, `$NAME`, `${NAME}`,
`export NAME`, and `unset [-v] NAME ...`. The variable table is private to each
terminal session and holds 352 bytes of names, values, and record data.
Use `env` to display exported shell variables. `HOME`, `PWD`, and `TERM`
follow the login, current directory, and terminal. `PATH` can be assigned
using its current value, for example `PATH="$PATH:/spool/bin"`.
`${NAME:-word}` supplies a default for an unset or empty variable, and
`${NAME:+word}` supplies an alternate for a set, nonempty variable. Omit
the colon to test only whether the variable is set. Defaults can nest.
`${NAME:=word}` stores the default in the variable and expands to it.
`${NAME:?word}` requires a set, nonempty value. On failure the shell
expands the diagnostic word, writes it to stderr, and stops the current
script with status 2. Omit the colon to allow an empty value.
`${NAME#pattern}` and `${NAME%pattern}` remove the shortest matching
prefix or suffix. Double the operator for the longest match. For example,
`${FILE##*/}` keeps the filename and `${FILE%.*}` removes the extension.
Use `${#NAME}` for a value's length, `$$` for the shell PID, and `$!`
for the PID of the job it last started in the background.
Use `COUNT=$((COUNT + 1))` for signed 16-bit arithmetic. Expressions
accept decimal integers, variable names, parentheses, unary signs,
and `+ - * / %`. Empty values are zero. Unset names are zero unless `sh -u` is active.
The `read` command uses the characters in `IFS` to split input into fields.
Consecutive non-whitespace separators produce empty fields. Set `IFS=''`
to keep spaces and tabs, or `unset IFS` to restore default splitting.
Use `read -r` to keep literal backslashes.

```text
CC=${CC:-cc}
$CC -o hello hello.c
MESSAGE="hello from 286BSD"
echo "$MESSAGE"
[ "$CC" = cc ]
```

The disk-loaded `test` and `[` accept quoted and empty operands, `!`,
string comparisons, signed 16-bit integer comparisons, and file checks
such as `[ -x /bin/sh ]` and `[ -s /etc/passwd ]`. Use `-nt` and `-ot` to
compare recorded modification times on `/spool` and `/dos`. See `man 1 test`.
Use `-a` and `-o` for compound conditions. For example,
`[ -r config.h -a -s config.h ]` checks both properties.
In scripts, `if` and `elif` accept a condition followed by `; then`, or
`then` on its own line. A completed block returns the status of its
selected branch. The shell supports up to four nested blocks.
Disk scripts can feed literal here-documents to commands. For example,
`cat >conftest.c <<'EOF'` copies the following lines through the line
before `EOF`. The shell uses a CF spool slot for input over 1,024 bytes.
Run `sh FILE [ARG ...]` or execute a path whose first line is `#!/bin/sh`.
Scripts accept up to nine arguments and can read their path with `$0`,
arguments with `$1` through `$9`, and the argument count with `$#`.
`sh -c 'echo "$1"' build hello` runs a quoted command with `build` as
`$0` and `hello` as `$1`.
Use `"$@"` as a quoted word to pass those arguments to another command
with their spaces and empty words intact.
Use `shift [COUNT]` to consume arguments and `set -- [ARG ...]` to replace
them while keeping `$0`.
Use `while getopts ab: OPT; do` to parse short options from those arguments.
A colon after an option requires a value in `OPTARG`. `OPTIND` identifies
the next argument and can be reset to 1 before starting a new scan.
Use `read NAME [NAME ...]` to store a line from the terminal, a pipe, or
a redirected file. With several names, whitespace separates fields and
the last variable receives the rest of the line. Missing fields are empty.
`read -p PROMPT NAME` displays a prompt when reading the terminal.
`read -t SECONDS NAME` waits up to 327 seconds for the first terminal
byte and returns status 1 if the timer expires.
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
page. Press `n` to find the next matching line, including matches visible
on the current page. The search works across disk sectors without
loading the entire file.
With the source disk mounted, `man 1 ls` and related commands show
rendered reference pages from FreeBSD 2.2.8. Those pages describe the
original utilities and their full option sets.
On disk-loaded images, `man 1 nc`, `man 1 fetch`, and `man 1 syslogd`
describe the installed ports. `man 2 poll` and `man 2 getdirentries`
document the corresponding native calls. Use `apropos KEYWORD` or
`man -k KEYWORD` to search the installed pages by description or name.
Use `whatis NAME` or `man -f NAME` for an exact name match. Put multi-word
keywords in quotes.
On disk-loaded builds, `sh -x FILE` or `sh -x -c COMMAND` prints evaluated
commands to stderr before running them.
Quote names containing spaces when removing them with `rm` or `rmdir`.
Both commands accept several paths on disk-loaded systems. Use
`rm -f` to ignore missing files.
Use spaces around pipe and redirection operators. The pathname can follow
`>` directly on a here-document line. A stage holds up to
1,024 bytes in RAM. On the disk-loaded shell, larger stages can use an
available spool slot and hold up to 65,535 bytes. Native programs and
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
`int main(void)`, and `int main(int argc, char **argv)`. An `int`
declaration can name several variables and optionally initialize each one.
The disk-loaded compiler supports 16 scalar slots per function and 16
helpers with up to five parameters each. A prototype such as
`int step(int);` lets an earlier function call `step` before its
definition. Helpers can appear before or after `main`. Parameter names
are optional in prototypes. Other
builds support eight scalar slots and four helpers with two parameters
each. The disk-loaded compiler accepts `char *` parameters and locals
alongside integers. Assign
an array, array element address, string literal, argument, zero, or the
result of a helper declared to return `char *`. Use
`p[i]`, `*p`, `p++`, or `p--`, and pass these pointers to file and string
routines. `strchr` and `strrchr` return the first or last matching byte,
including the terminating NUL. A missing character returns a null pointer.
For example, `while (*p) putchar(*p++);` prints a string.
Use `int *` for locals, helper parameters, and helper return values that
point to 16-bit words. Index, dereference, or increment them, and use
`&p[i]` to pass a shifted pointer to another helper.
Local arrays support `a[i]++` and `a[i]--` with the same bounds checks
as reads and assignments.
Use `p[i]++` or `p[i]--` to update an element through a byte or word
pointer. The index is evaluated once and the expression returns the old value.
The compiler supports `__builtin_add_overflow`, `__builtin_sub_overflow`,
and `__builtin_mul_overflow` for signed `int`. Each stores the low word
through its third argument and returns 1 on overflow or 0 otherwise.
On a disk-loaded build, `execl(path, arg0, ..., 0)` starts a native
executable in the current process. Use `execv(path, argv)` to forward
all or part of its argument vector. `execvp(file, argv)` searches `PATH`
for a native executable. A custom vector holds up to eight arguments and
a null terminator. These calls preserve descriptors, file offsets, the
working directory, and pending standard input.
Native C can use `getenv(NAME)` to read a snapshot of exported shell
variables, the login's `HOME` and `PATH`, and the terminal's `TERM`. The
snapshot survives `fork()` and program replacement and stays with a
background job when the shell changes.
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
disk-loaded builds and 512 bytes on the other builds. On disk-loaded
builds, use constant expressions such as `char data[ROWS * COLS]` for
array lengths. The AT CF and
disk-loaded CF builds accept up to four arrays per function.
Disk-loaded C accepts mixed declarations such as `int a[2], *p=a, n=2;`.
Disk-loaded builds accept `void` helpers with bare `return;` or an
implicit return at the end of the body.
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
On disk-loaded builds, `short`, `short int`, `ssize_t`, and `pid_t`
use the same signed 16-bit representation as `int`.
File-scope `typedef` can give these types up to eight aliases.
An alias name is reserved throughout its translation unit. A quoted
header can supply these declarations, one per line.
Quote source and output paths with spaces when invoking `cc` or `as`.
On disk-loaded builds, adjacent literals form one string, including in
`sizeof`, literal `printf` formats, and string macro definitions.
The disk-loaded compiler accepts identifiers up to 15 characters.
Integer variables support `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `^=`, and `|=`.
Assignments and postfix increments of integer variables can also yield
values inside expressions, as in `while ((ch = getchar()) != EOF)`.
Native `printf` statements accept literal formats with `%d`, `%u`, `%s`,
`%c`, and `%%`, with up to eight arguments.
Comparisons and short-circuit `&&` and `||` can appear in integer
expressions and produce `0` or `1`.
In a pointer initializer, assignment, return, or argument, `?:` selects
between pointers with the same element width.
Right shifts of negative integers preserve the sign bit.
The known headers are `stdio.h`,
`stdlib.h`, `string.h`, `unistd.h`, and `sys/types.h`. Programs can take up to
seven arguments. On disk-loaded builds, `getopt(argc, argv, "a:b")` handles
grouped short options and required arguments. The compiler links the
parser and its option state into programs that use it.
The native `<ctype.h>` functions classify ASCII letters, digits and
whitespace, and convert letter case.
The disk-loaded compiler accepts `unsigned char` locals, arrays, and pointers.
Its `<string.h>` includes `strstr`, `strcpy`, `strncpy`, `strcat`, `strncat`,
`memchr`, `memcmp`, `memcpy`, `memmove`, and `memset`.
The disk-loaded shell accepts single and double quotes and
backslash escapes in native arguments, executable paths, and redirection
paths. Use `''` to pass an empty argument. The compiler accepts up to
eight `#define` constants. Use integer constants for expressions and
array bounds, or string constants where a character pointer is expected.
On that shell, a final unquoted `&` backgrounds a native command with
arguments. Use `jobs` and `wait PID` to check the job and its exit status.
On CF builds, `man cc`, `man sh`, and `man intro` load their entries
from the root filesystem on demand.

The runtime uses a project-specific flat executable format and a
fixed layout. The ROM tree exposes the actual startup bytes in `/lib/crt0.o`
and the runtime routines `puts`, `fputs`, `putchar`, `getchar`, `atoi`,
`strlen`, `strcmp`, and `sleep` in `/lib/libc.a`. The compiler binds those
routines directly. String routines accept literals and `argv[index]`.
`fputs` accepts `stdout`, and disk-loaded builds also accept `stderr`.
On disk-loaded builds, `getc(stdin)` and `fgetc(stdin)` read the same
standard input stream as `getchar()`.
The disk-loaded compiler can pass local arrays to `strlen`, `puts`, and `atoi`.
The disk-loaded compiler supports `logwrite(message)` to append a message
to the kernel log. It returns zero on success and accepts a NUL-terminated
message in a readable buffer of at least 72 bytes.
Native programs can look up their process, parent, user, and group IDs
with `getpid()`, `getppid()`, `getuid()`, and `getgid()`.
The disk-loaded server supports IPv4 datagram sockets through
`socket`, `bind`, `sendto`, `recvfrom`, and `close`. A listener can bind
the interface address, loopback, or all local addresses. Each socket can
hold one datagram of up to 516 bytes while its process runs or is swapped
out. Ethernet and loopback both handle a full TFTP data block and header.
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

Use `lseek32(fd, offset, whence)` on disk-loaded builds for positions
past 32,767 in spool and FAT16 files. Pass the signed displacement in an
`int[2]` array, low word first. The call returns zero and replaces
the array with the absolute position. See `man 2 lseek32`.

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
`ar t` and `ar p` stream library archives from CF.
On disk-loaded shells, `strings -fo -n 6 /dos/PROGRAM.EXE` extracts
printable runs with filenames and decimal byte offsets.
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

The disk-loaded compiler accepts up to five arguments per C helper.
Each argument can be an integer or a near character pointer.
It supports up to eight file-scope `int` variables, including `static int`,
with integer constant initializers and private storage for each process.
It accepts up to eight nested `#ifdef`, `#ifndef`, and `#if` conditions,
with `#elif`, `#else`, and `#endif`. `#if` and `#elif` accept `defined(NAME)`
and signed 16-bit expressions with C precedence, including arithmetic,
shifts, bitwise operations, comparisons, and short-circuit `&&` and `||`.
Use `#define` before C declarations for numbers, strings, and empty flags.
A backslash at the end of a line joins it to the following line, including
inside quoted literals and configuration headers.
Use `#undef NAME` to remove a definition and free its slot. The command
line accepts `-DNAME[=VALUE]` and `-UNAME` in order. An active `#error`
prints its message and stops compilation. A quoted include can read these
directives from a configuration header up to 1,023 bytes. The compiler
searches beside the source first, then in up to four directories named
with `-I DIR` or `-IDIR`. The compiler predefines `__286BSD__` and
`__i286__` to 1. The same definition and removal options apply to them.
The compiler stores ten live macros including these defaults, with names
up to 15 characters.

For a small program, put a rule such as `demo: demo.c` or `demo: demo.s`
in your `Makefile`. Tab-indented recipe lines run shell commands. Prefix
a command with `@` to suppress its echo. The disk-loaded shell prepares
a recipe's prerequisites from left to right, building those with their
own rules. A target with a recorded modification time is current when it is
strictly newer than all its dated prerequisites on `/spool` or `/dos`.
Equal or unavailable timestamps trigger
a build. Missing prerequisites and cycles stop the build.
Disk-loaded shells accept Makefiles up to 1,271 bytes and support pipes and
redirection in recipes when `make` runs directly. Each rule or recipe line
can use up to 159 bytes. Recipes expand `$(NAME)` and `${NAME}` from
`NAME = value` assignments, with `CC` set to `cc` by default. Use `$@` or
`${.TARGET}` for the target and `$<` or `${.IMPSRC}` for its first
prerequisite. `$>`, `${.ALLSRC}`, and `$+` list all prerequisites.
`$^` lists each prerequisite once in its original order. Use `$$` for a
literal dollar sign.
List rules after `.PHONY:` to run them regardless of file timestamps.
Use `.include "FILE"` to load a fragment relative to the including
Makefile. A command-line assignment such as `make CC=cc all` overrides
manifest and environment values. Put assignments before the target and
quote values containing spaces. The manifest, fragments and assignments
must fit in 1,271 bytes together.
A trailing backslash joins rule or assignment lines, and `#`
starts a comment on those lines unless escaped. Use `make -n` to preview
the commands that would run or `make -s` to run recipes without echoing
the commands. The 159-byte limit applies after expansion.
Use `make -C DIR` to find the manifest and run the build from DIR.
List several targets after `make` or group them in a rule with no recipe.
They build in order and stop on failure.
An implicit compile or assembly rule also expands variables in its
single source pathname.
[FreeBSD 2.2.7 make(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=make&sektion=1)

```makefile
CC = cc
demo: demo.c
	$(CC) -o $@ $<
```

## Build from inside 286BSD

The guest can compile native utilities with `make world` and reassemble a
bootable kernel with `make bootstrap`. Build commands and toolchain
requirements are in [Rebuilding 286BSD](docs/rebuilding.md).

### Run with root files and swap on the DOS CF card

For a separate 286BSD partition on a DOS card, see
[CF storage and swap](docs/cf-storage.md). It covers the read-only DOS
mount, spool directories, snapshots, and worker swap.

### Boot a standalone CF image

`make cf-boot` writes `build/cf-boot.img`, a whole-disk image for a dedicated
primary ATA master. The MBR uses BIOS CHS reads to load and
verify the kernel. The kernel then mounts the root files, swap, snapshots,
and `/spool` from the same disk. The standalone image has a single 286BSD
partition. Use `make cf-partition` when keeping DOS on the card.
Set `CF_NET=1` with either target to build the NE2000 server variant.
Set `CF_SPLIT_SHELL=1` to store the shell template and command overlays
in their own CF extent. The kernel verifies the template when it starts a
shell. If the template is missing or damaged, `ttyv0` offers a built-in
recovery console with reboot and halt commands. The compiler and
assembler, the editors and file browser, the pager, the text filters, and the
administration tools share one area. Each group is read and verified when invoked, and the shell
clears that area on return. A damaged group reports an error and leaves
the shell usable.
The assembler and shell language groups sit before the source index.
The build commands and compiler library have separate extents before the
shell template. All command overlays share a 15,360-byte window on the
server and AT images. The compiler also loads library support into its
read buffer while building a program.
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
with the embedded shell and 155 KiB with the disk-loaded shell.
The kernel checks the console swap geometry on the partition before
switching two auxiliary sessions. Older boot and swap images should be
used with their matching kernels.
Combining this variant with `CF_SPLIT_SHELL=1` lets console swap read the
verified shell template and write only sectors that differ from it. A
parked console also reloads unchanged sectors of its active command from
the verified overlay on CF. A failed template or overlay check while
parking falls back to saving the resident contents against a zeroed arena.
`swapctl` reports template reads, overlay reads, and swap writes separately.

The release archive includes 12.75 MiB workstation, server, and low-memory
images with 112 spool slots. All three load the shell template from CF.
`ls -l` shows UTC modification times for files written to `/spool` and
files imported with `cfspool`. The timestamp is stored with the directory
entry and follows the file on rename.
On disk-loaded images, `touch PATH ...` updates the modification time of
files and directories in `/spool` and creates empty files for missing paths.
Use `touch -c` to update only existing entries.
Use `touch -t [[CC]YY]MMDDhhmm[.SS]` to set an explicit UTC modification time.
The workstation and server images install native ports in `/spool/bin`
and add it to root's search path. Both include `arithmetic`, `caesar`,
`fortune`, `hangman`, `morse`, `number`, `zinfo`, and `zrun`. Try
`echo 'SOS 286' | morse -s | morse -r` from a console or Telnet session.
`caesar 13` rotates text by 13 positions. With no argument, `caesar`
guesses the rotation of an English passage using integer letter scores.
The DOS partition uses 56 writable slots.
Run `make release` with NASM, Node.js, QEMU, and `zip` to build the
versioned archive under `build/`. It compiles the ports in QEMU and
verifies the installations after reboot.
The release also includes the DOS and floppy protected-mode demos
assembled by the guest as `build/PMDEMO.COM` and `build/pmboot.img`.
`build/286AT144.IMG` boots the full AT kernel from a 1.44 MB floppy
using the system boot sector assembled inside 286BSD.
The guest source volume includes this README at `/usr/src/README.md`.
Disk source volumes hold up to 1,024 entries. CF builds can read additional
source files from reserved sectors on either side of the bootstrap data.
Source images using the original data area still mount.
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

`uname -a` uses the BSD field order. `uname -m` and `uname -p` report
`i286`, `uname -o` reports `286BSD`, and `uname -i` reports `GENERIC`.
`uname -r` prints the release number.
See [FreeBSD imports](docs/freebsd-imports.md) for source and build details.

This product includes software developed by the University of California,
Berkeley and its contributors.

## Backlog

See the [project backlog](docs/backlog.md).
