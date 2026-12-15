# 286BSD command and build reference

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

The first run from a checkout builds `build/cf-server.img` with the
workstation and server tools. Later runs use the same disk. The release
archive already contains the populated image.

At the `at286%` prompt, try these commands.

```sh
uname -a
meminfo -s
ls -1 /usr/local/bin
df -i /spool
look CON
zrun /spool/midnight.z3
```

Run `desk` in the QEMU VGA window to use the desktop. For a remote shell,
run `telnet 127.0.0.1 2323` in another host terminal and log in as `guest`.
The login shell finds bundled tools in `/usr/local/bin`. Locally built
tools in `/spool/bin` take precedence. Set `PORT=2324` on the
`make run-server` command to choose a different Telnet port.

Use `make release` to build a ZIP with the server, workstation, DOS, and
floppy images. Use `make release-xtide` for the FreeDOS server bundle on
an XTIDE-equipped AT. See [the DOS CF guide](dos-cf.md) for setup.
The [IBM AT demo](at-demo.md) walks through a live serial, VGA, and
Telnet session on the physical machine.

## Build and boot

NASM and Node.js build the system image. GNU Make drives the build.
QEMU and DOSBox-X run the demos, and mtools adds the loader to a FreeDOS
floppy image. See the [boot and memory layout](cf-storage.md#boot-and-memory-layout)
for process sizes and how the kernel loads files from CF.
The disk-loaded AT workstation can assemble both its own kernel and
the network server kernel from source inside 286BSD. See the [native build instructions](rebuilding.md#assemble-the-at-kernel-from-source).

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
The last command in a substitution can run `sh FILE` or `sh -c COMMAND`.
Disk scripts can keep a quoted value across lines and continue a list of
semicolon-separated assignments on the same logical line.
Use command lists with `;`, `&&`, and `||` in scripts and `sh -c`, including
when the shell itself is a pipeline stage or writes to a redirected file.
Use `command -v` or `-V` to find tools. `command -p` uses the system path.
Use `which -a NAME` to list all matching executables in PATH, or
`which -s NAME ...` to check silently whether any name resolves.
Use `mkdir -p DIR ...` to create missing parent directories on CF or in RAM.
On disk-loaded shells, quote paths with spaces when using `cd`, `mkdir`,
`cp`, or `mv`. Use `-i` to confirm each overwrite or `-n` to skip
existing destination files.
Use `realpath` for the absolute path of an existing file or directory,
such as `realpath ../etc/./hosts` from `/root`. With no argument it
prints the working directory. [FreeBSD realpath(1)](https://man.freebsd.org/cgi/man.cgi?query=realpath&sektion=1)

Use `ctags -f - hello.c` to list C definitions and their line numbers.
Run `ctags hello.c` in a writable directory to save the index to `tags`.
Then run `vi -t main` to open the file at its `main` function.

Use `mtree -c -p /usr/project > /usr/project.mtree` to record file types
and sizes. Add `-d` to list directories only. Copy the specification and
tree to a host with BSD `mtree` to check a transfer.
[FreeBSD 2.2.5 mtree(8)](https://man.freebsd.org/cgi/man.cgi?query=mtree&sektion=8&manpath=FreeBSD+2.2.5-RELEASE)

Anonymous passive FTP serves `/pub` and shared `/tmp`. Uploads to
`/tmp` are limited to 511 bytes and commit when the data connection
closes cleanly. The published COM is the running image. The port forwarded for passive data
defaults to 2120 on both sides. The built-in TFTP listener publishes `286BSD.COM`
in octet mode on host ports 6969 for requests and 1069 for transfers.
The TFTP client uses the configured route. RAM destinations hold up to
511 bytes. Pass `-` to send the file to standard output. On the disk-loaded
shell server, the client can stream multi-block transfers through stdout
or directly to `/spool`, with a 65,535-byte limit per spool file. A spool
download starts writing after the first valid block and saves any received
prefix if the transfer fails.
The packaged server includes `tftpput HOST LOCAL REMOTE` for
octet-mode uploads to a TFTP server that accepts writes.
Use `tftpd DIRECTORY &` to serve regular files by basename over UDP port
6969. At the root console, `inetd tftp off` frees port 69 for
`tftpd DIRECTORY 69 &`. See `man 8 tftpd`. [TFTP, RFC 1350](https://www.rfc-editor.org/rfc/rfc1350.html)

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

The packaged server serves a sample home page from `/usr/www/index.html`.
Edit that file from the root console to replace it. The server accepts
GET and HEAD for regular files directly in `/usr/www`. Use
letters, digits, periods, hyphens, and underscores in published names.

```sh
make run-cf CF_NET=1 DISK=build/cf-server.img HTTP_PORT=8080
```

From the host, request `http://127.0.0.1:8080/`. On an unpopulated
image, create `/usr/www` and copy the page from `/usr/src/examples/www`
after running `srcmount`.

[Enable the CGI status page](dos-cf.md#cgi-status-page).

Run `inetd` to see which built-in services accept new requests. From the
root console, use commands such as `inetd telnet off` or `inetd http on`.
The same controls are available for FTP and TFTP. Existing connections
and transfers can finish. Add the commands to `/root/rc` to apply them
at boot.

The packaged server includes `dig` for A, AAAA, CNAME, MX, NS, PTR,
and TXT records. Try `dig @10.0.2.3 +short example.org MX` in QEMU.
On a physical network, use the address of its DNS resolver or set
`DNS_SERVER` in the environment. [DNS messages, RFC 1035](https://www.rfc-editor.org/rfc/rfc1035.html#section-4)

For an outbound session from the disk-loaded server, run `telnet HOST` or
`telnet HOST PORT`. The client resolves IPv4 names and can report its
terminal type and initial window size to the server. Press Ctrl-] for
the `telnet>` prompt, then type `quit` or press Return to resume.
[Telnet protocol](https://www.rfc-editor.org/rfc/rfc854.html),
[terminal type](https://www.rfc-editor.org/rfc/rfc1091),
[window size](https://www.rfc-editor.org/rfc/rfc1073)

Run `finger USER@HOST` on the server image to query a remote Finger service.
Use `finger @HOST` to list remote users, `-l` to request more detail, or
append `:PORT` to the host to select a different TCP port.

Start `fingerd /usr/finger 7979 &` to publish the bundled profiles.
Try `finger -l guest@127.0.0.1:7979` from another terminal on 286BSD.
Edit `/usr/finger/index` for the empty query and add a file named after
each profile you want to publish. The standard port is 79.
[Finger protocol, RFC 1288](https://www.rfc-editor.org/rfc/rfc1288.html)
[Finger protocol, RFC 1288](https://www.rfc-editor.org/rfc/rfc1288.html)

Run `gopher HOST` to browse a Gopher root menu. Pass a selector from the
menu to retrieve that item, and quote selectors that contain spaces.
Use `-p PORT` for an alternate port and `-b` when saving a binary item.
[Gopher protocol, RFC 1436](https://www.rfc-editor.org/rfc/rfc1436.html)

Start the sample Gopher site on a packaged server and read it over
loopback.

```sh
gopherd /usr/gopher &
gopher -p 7070 127.0.0.1
gopher -p 7070 127.0.0.1 welcome.txt
```

On an unpopulated image, use `srcmount` and copy the files from
`/usr/src/examples/gopher` into `/usr/gopher`. Edit `gophermap` to add
items and use the server's reachable address for remote guests.
`gopherd` serves regular files by basename from the named directory.

Run `traceroute HOST` on the server to trace IPv4 hops using ICMP echo probes.
Use `-m HOPS` to change the 30-hop limit or `-q PROBES` to send one to three
probes per hop. A `*` marks a timeout and `!` marks an unreachable reply.
See `man 8 traceroute`. [ICMP messages, RFC 792](https://www.rfc-editor.org/rfc/rfc792.html)

The packaged server starts `syslogd` from `/etc/rc.local` to receive UDP
syslog on port 514. View entries with `tail -f /var/log/messages`.
Use `syslogd -o /usr/network.log` in a site startup script to keep a longer
disk log. It rotates at 16 KiB and retains the previous file as `network.log.0`.
The daemon prefixes the sender's IPv4 address,
replaces nonprintable bytes, and saves up to 72 characters per record in the
same persistent eight-entry log as `logger`.

Use `crontab -e` on the server's root console to schedule native jobs.
For example, `0 2 * * * /spool/bin/backup /spool/data` runs a backup at
02:00 UTC. Run `crontab -l` to list the schedule or `crontab FILE` to
check and install a table from a file. The default `/etc/rc.local`
starts cron at boot when `/root/crontab` exists.
Use `cron -n /root/crontab` to run the jobs due in the current UTC minute.
The daemon reopens the file each minute and runs jobs sequentially.
See `man 1 cron` for the accepted fields and arguments, and
`man 1 crontab` for editing and validation.

Use `fetch -o /spool/demo.c http://192.0.2.1:8000/demo.c`
to download a file over HTTP. The host may be a numeric IPv4 address or
a name that resolves to an IPv4 address. The client preserves the host and port
in the HTTP `Host` header. It writes the
body of a 200 response to standard output and reports transfer errors on
standard error. It accepts a 32-bit unsigned Content-Length, chunked
transfer encoding, or a body delimited by the remote connection closing.
Named downloads replace the destination after the complete body arrives.
[HTTP/1.1 message framing](https://www.rfc-editor.org/rfc/rfc9112.html#section-6.3)
Use `fetch -s URL` to request the size with HTTP HEAD and print the
advertised byte count. [FreeBSD fetch(1)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+9.2-RELEASE+and+Ports&query=fetch&sektion=1)

Use `fetch -r -o FILE URL` to finish a partial file from the same unchanged
HTTP resource. The server must supply a single byte range through the
end of the file, with a known total of at most 65,535 bytes. A complete
200 response replaces the file from byte zero. A short or incorrect
range leaves the existing prefix intact. [HTTP byte ranges](https://www.rfc-editor.org/rfc/rfc9110.html#section-14)

Read an HTML page at the terminal with `fetch http://127.0.0.1/ | htmltext | fmt`.
Use `htmltext /usr/www/index.html` to read the same page directly from disk.
See `man htmltext` for the supported tags and character entities.

Use `fetch -o /spool/demo.c ftp://192.0.2.1/pub/demo.c` for an anonymous
binary FTP download. Use `fetch -s` to query the byte count with FTP SIZE.
FTP URL paths support percent escapes such as `%20` for a space.
Both protocols preserve an existing output file if a download fails.
[FTP URL syntax](https://www.rfc-editor.org/rfc/rfc1738.html#section-3.2), [FTP SIZE](https://www.rfc-editor.org/rfc/rfc3659.html#section-4)

The `ftp` client performs anonymous passive transfers in binary mode.
It accepts an IPv4 address or a DNS name and checks the server's final
transfer reply. The `ftpget HOST PORT REMOTE-PATH` form still downloads
to standard output. [RFC 959](https://www.rfc-editor.org/rfc/rfc959.html)

```text
ftp get 192.0.2.1 21 /pub/demo.c > /spool/demo.c
ftp put 192.0.2.1 21 /incoming/demo.c < /spool/demo.c
```

Run `nc 192.0.2.1 7000` to exchange bytes with a TCP peer.
Run `irc irc.example.net alice '#retro'` to chat on an IRC server.
Use `/join #channel`, `/msg nick text`, or `/quit` at the client.
[IRC protocol](https://www.rfc-editor.org/rfc/rfc1459)

Use `column -t -s : /etc/passwd` to align delimited fields.
`column -c 40` arranges a list to fit a 40-column display.
[FreeBSD 2.2.8 column(1)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+2.2.8-RELEASE&query=column&sektion=1)
Use `rs -T` to transpose a table or `jot -r -c 16 a z 123 | rs -g0 0 8`
to arrange sixteen letters in two rows.
[FreeBSD rs(1)](https://man.freebsd.org/cgi/man.cgi?query=rs&sektion=1)
Use `nl /etc/hosts` to number nonempty lines or
`nl -ba -nrz -w3 notes` to number every line with leading zeroes.
[FreeBSD nl(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+9.2-RELEASE+and+Ports&query=nl&sektion=1)
Use `whereis pom` to find an installed native binary, its manual, and the
source it was built from. `whereis -ms lam` searches only manuals and
source paths. Use `which` for shell builtins.
Use `strings -t x FILE` to find printable text in a binary and show its
hexadecimal byte offsets. `strings -n 8` reads text runs of at least eight
characters. [FreeBSD 3.4 strings(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+3.4-RELEASE&query=strings&sektion=1)

Use `ident FILE` to extract RCS keyword strings from source files and
binaries. [FreeBSD 2.2.8 ident(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=ident&sektion=1)

Use `locate kernel.asm` to search the packaged pathname index, or
`locate '*/man1/*.1'` for a wildcard search. Run `locate.updatedb` on a
writable CF system to include newly created files under `/usr` in the
default index. Mount `/usr/src` first to include source files. Build a
separate index with `find /usr/src -type f | locate.code > /usr/src.locate` and
search it with `locate -d /usr/src.locate kernel.asm`.

Redirect input and output to transfer files. On an interactive terminal,
Ctrl-D ends input and lets the peer finish sending its reply.
`nc -l 7000` accepts one incoming connection.

Run `timeserver 3737 &` on 286BSD to serve the hardware clock over TCP.
Use `rdate HOST 3737` from another system to read it. Omit the port to
use TCP port 37. [RFC 868 Time Protocol](https://www.rfc-editor.org/rfc/rfc868)
Run `timeserver -d 1313 &` for a one-line UTC reply usable with
`nc HOST 1313`. With `-d`, the default is TCP port 13.
[RFC 867 Daytime Protocol](https://www.rfc-editor.org/rfc/rfc867)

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
route -n get default
ping -c 3 example.net
host example.net 192.0.2.53
tftp files.example.net get demo.c - | cc -o demo -
```

`host` performs a DNS A lookup over UDP. The configured resolver defaults
to QEMU's `10.0.2.3`. The disk-loaded server follows up to four CNAME
records within the original three-second lookup deadline. It can use the
address in the same answer or query the canonical name separately.
Embedded shells report direct A records. TCP fallback is unsupported.
Commands such as `ping`, `traceroute`, and `tftp` accept either
an IPv4 address or a hostname. Names use the configured resolver.
[RFC 1034 CNAME processing](https://datatracker.ietf.org/doc/html/rfc1034#section-3.6.2)
On split-shell CF images, `ping -c 3 HOST` reports request and reply
counts and packet loss after the final probe. [FreeBSD 2.2.7 ping(8)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+2.2.7-RELEASE&query=ping&sektion=8)

### Launch from FreeDOS

For an AT with a DOS CF card, copy `build/286DOS.COM` and
`build/286BSD.IMG` from the release to `C:\` and run `286DOS` from DOS.
The image supplies the disk-loaded shell, writable `/spool`, snapshots,
and swap. The card's FAT16 files appear read-only under `/mnt/dos` on boot.
With an ISA NE2000 at I/O port `0x300`, copy `286NET.COM` and `286NET.IMG`
to the same DOS volume and run `286NET` to boot the server build.
See [the DOS CF guide](dos-cf.md) for building and using these files.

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
AT's 3Com card depends on the precise card model and I/O address.
The console's `reboot` command saves mounted snapshots and requests a
reset through the keyboard controller.

On split-shell CF workstation images, the active VGA console rings the
PC speaker for about a tenth of a second when a program writes BEL.
The primary console also sends the BEL byte to its serial mirror.
[IBM PC AT Technical Reference](https://ftpmirror.your.org/pub/misc/bitsavers/pdf/ibm/pc/at/6183355_PC_AT_Technical_Reference_Mar86.pdf#page=37)

`tools/at-probe.mjs` collects the boot and memory reports over COM1.
With a source companion preloaded, it can also assemble and export
the COM over the same connection. Repeat `--command` to run shell
commands. `--put` uploads an ASCII file to a new path in `/root`, `/tmp`,
or the AT CF build's `/spool`. It verifies the resulting bytes after normalizing
line endings to CRLF. `--get GUEST --out LOCAL` retrieves the exact
bytes of a guest file, including large files on `/spool` and `/mnt/dos`.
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
protocol. `netstat -i` shows 32-bit packet counts for `lo0` and `ne0`.
Use `netstat -an` for connections and listeners, and `netstat -r` for routes.
Flags may be grouped or written separately, as in `netstat -n -r`.
On disk-loaded CF builds, `iostat -w 1 -c 5` shows ATA or XTIDE
sector rates over five samples. Use `-I` to see sector totals per sample.
Try `from -f /usr/src/examples/mail/notes.mbox` to list the senders in the
example mailbox. Add `-s postmaster` to select one sender.
Use `leave +0005` to set a terminal reminder five minutes from now.
`leave +0000` sounds an immediate reminder and leaves a sleeping worker
visible in `ps`. Use `kill` with the displayed process ID to cancel it.
[FreeBSD leave(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.1.6.1-RELEASE&query=leave&sektion=1)

The system tree includes `/etc` and `/usr/include`, a read-only
boot filesystem, private volatile session homes, and a shared
kernel-backed `/tmp`. Each account's private home is shared across its
logins and survives a disconnect. `dmesg` replays the same boot messages printed
on the console. `logger` adds user-tagged records to the shared
eight-entry log. On disk-loaded builds, `logger -f FILE` logs one record
per line. A pipeline or input redirection can supply those lines as well.
Use `logger -t backup snapshot complete` to prefix a record with `backup:`.
Add `-s` to echo each message on standard error while logging it.
The tag and message share a 72-character limit. `/var/log/messages` displays them with
uptime timestamps. Disk-loaded CF builds save the log during the idle
sync, with `sync`, and during a clean halt or reboot. The kernel can
recover the previous log snapshot if the newer copy is damaged.
On disk-loaded CF builds, run `tail -f /var/log/messages` to watch new
entries from another terminal. `tail -f FILE` also follows appends to a
file in `/spool` and starts at the beginning when the name is replaced.
Use `tail -F FILE` to wait for a writable CF pathname to appear.
Use `-n 0` for new entries only. Press Ctrl-C or `q` to stop.
Use `head -c COUNT FILE` or `tail -c COUNT FILE` to print the first or
last COUNT bytes of a file. Byte counts and DOS file offsets can exceed
64 KiB. A pipeline ending in `head -c` keeps only the requested prefix
when it fits in one spool file.
The released CF workstation and server images include the original
FreeBSD `yes` command. Try `yes ready | head -n 3`.
Run `tput cols` or `tput lines` to get the live
terminal size in a script. `man tput` lists the supported terminal controls.
Use `getconf PATH`, `getconf PATH_MAX .`, or `getconf -a .` in build
scripts to query the default command path and the native ABI limits.
The native `awk` supports a literal pattern and a field-printing rule.
Try `awk -F: '{print NR, $1, NF}' /etc/passwd` from the CF shell.
Use `changequote([,])` in `m4` to use the square-bracket quoting
convention found in Autoconf macros. [Autoconf M4 quoting](https://sourceware.org/autobook/autobook/autobook_114.html)
`tsort` orders dependency pairs from a file or pipeline. For example,
`printf 'cc lib\nlib app\n' | tsort` prints `cc`, `lib`, and `app`
in build order. [FreeBSD tsort(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=tsort&sektion=1)
Use `od -An -tx1 FILE` for a hexadecimal byte dump or `od -An -tu1`
for decimal bytes from a pipe. Both formats omit address columns.
`wall MESSAGE` broadcasts up to 72 characters to
the console and every logged-in Telnet session. At the CF root console,
`shutdown -h now` warns users and halts. `shutdown -r +1` warns users
and reboots after one minute. Ctrl-C cancels a countdown.
`w` reports live
sessions and their login and idle times. On disk-loaded CF builds it
shows the foreground command, or `idle` at the prompt.
Use `w USER` to select one account and `w -h` to omit headings.
On disk-loaded systems, `w` shows the UTC login time and seconds since
the last terminal input. `last` lists the twelve most recent login records.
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
Press `q` to exit `top`. Use `top -b` for one snapshot. Pipes and redirects
also take one snapshot by default. On CF builds, `-d COUNT` sets the snapshot
count and `-s SECONDS` sets the interval. The process list shows arena size,
residency, CPU time, and command names. The memory summary shows resident
processes, free worker banks, kernel memory, reservations, and unmanaged
memory. CPU percentages use the last 100 clock interrupts.
[FreeBSD 4.6 top(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+4.6-RELEASE&query=top&sektion=1)
On disk-loaded images, `uptime`, `w`, and `top` show the UTC clock time,
elapsed days, hours and minutes, login count, and 1-, 5-, and 15-minute
load averages. The kernel samples runnable workers every
five seconds. Console and Telnet shells poll for input outside this
worker count. [FreeBSD 2.2.8 w(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=w&sektion=1)
[FreeBSD load-average calculation](https://cgit.freebsd.org/src/tree/sys/kern/kern_synch.c?id=057f1760a8171825b260dad27502f74ed5f69faf)
`date` reads the AT clock. On the disk-loaded shell, use `date '+%F %R'`
for an ISO date and time through the minute. Formats accept `%Y`, `%y`, `%m`,
`%d`, `%H`, `%M`, `%S`, `%F`, `%R`, `%T`, and `%%`.
Run `clock` for a large UTC clock on an ANSI terminal. Press Ctrl-C to
exit, or supply a duration such as `clock 5`. When redirected or run
with `TERM=dumb`, it prints plain time stamps.

The shell supports pipelines of up to eight commands on split-shell CF
images and four on floppy images. It supports `<`, `>`, and `>>`, small scripts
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
Use `ls -G` to color directories and executables on a terminal. `ls -q`
shows a question mark for each nonprinting filename byte.
On disk-loaded shells, `find -name PATTERN` matches the basename and
`find -path PATTERN` matches the whole absolute pathname. Use `-iname`
and `-ipath` to ignore ASCII case. Quote patterns when giving them to
`find`. Use `-size +128` for files larger
than 128 rounded 512-byte blocks, or `-size 512c` for exactly 512 bytes.
Prefix the count with `-` to match smaller files.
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
`rev` reverses lines from files and pipelines. See `man rev`.
On disk-loaded shells, `uniq` streams CF files and spill-backed pipes,
counts groups with 32-bit totals, and accepts lines up to 1,536 bytes.
On disk-loaded shells, `sort -u` sorts and removes duplicate lines.
Use `sort -n` to compare leading decimal numbers exactly, including
fractions and values wider than a machine word. With `-nu`, lines with
the same numeric value count as duplicates. [FreeBSD 4.9 sort(1)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+4.9-RELEASE&query=sort&sektion=1)
Add `-r` for reverse order. The input can come from CF or a pipeline
and fit up to 96 lines in 6,384 bytes. Use `sort -c` to check the
order of a larger file or pipeline. It reads lines up to 1,536 bytes
and exits 1 when it finds disorder. Use `sort -cu` to reject duplicate
keys as well. [FreeBSD sort manual](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+15.0-RELEASE&query=sort&sektion=1)
Use `look PREFIX [FILE]` to find matching lines in sorted text. Without a
file, it searches `/usr/share/dict/words` and ignores case and punctuation.
Use `-f` or `-d` to apply those rules to a supplied file.
[FreeBSD look(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.5-RELEASE&query=look&sektion=1)
The packaged `join FILE1 FILE2` combines sorted files on a
common field. Use `-1` and `-2` to choose the key fields and `-t` to
set the field separator. See `man join`.
On the disk-loaded shell, `command 2> /spool/errors` writes diagnostics
to a file and `2>> /spool/errors` appends. Use
`command > /spool/output 2> /spool/errors` to keep the two streams separate.
`command > /spool/log 2>&1` sends both standard
output and standard error to the file. Use `>>` to append both streams.
A native program can use `< /dev/zero` for zero-filled input or
`< /dev/tty` to read from the terminal.
Put `2>/dev/null` at the end of a command to discard native standard
error, shell trace, and compiler syntax and preprocessor errors. Standard output
still follows its own destination.
Use a trailing `>&2` or `1>&2` to send a command's standard output to
standard error. This works for builtins and native programs, including
commands inside a group with `2>/dev/null`.
Use `(COMMANDS) >/dev/null` to discard a group's standard output. Add
`2>&1` to send its standard error to the same device.
Disk scripts can spread standalone brace groups and subshells over
several lines, including groups chained with `&&` or `||`.
Put `{` and `} >&5` on separate lines to send a standalone brace group's
output to descriptor 5. The body can include here-documents.
Variable assignments in the group remain visible after it finishes.
A standalone quoted assignment can span several lines and keep a value
of up to 719 bytes. The native environment has its own export limit.
Disk shell functions can hold up to 2,047 bytes of source when their
variable table has room.
In a command substitution, `(COMMANDS) 2>/dev/null` still captures the
group's standard output.
Use `exec 5>/spool/log` to open descriptor 5 for the shell and its
programs. Then `echo ready >&5` writes to that open file. Use
`exec 5</spool/input` to open a file for reading or `exec 5<>/spool/data`
to open it for reading and writing. Descriptors 3 through 9 also accept
`>>` to append. Use `exec 5>&-` to close descriptor 5.
Use `exec 6>&1` to save terminal output. Simple commands and standalone
groups can send diagnostics to the open file with `2>&5`.
Use `exec 7<&0` to save the current input, including a pipe or redirect.
Use `read -u 5 NAME` to consume the next line from an open input descriptor.
Disk-loaded pipelines accept up to eight commands.
Two native executables can stream through a kernel pipe. Use absolute paths,
relative paths such as `tools/reader`, or names found in `PATH`.
The first command can read the terminal, a named file, or an open descriptor.
For example,
`/usr/local/bin/dd < /mnt/dos/LARGE.BIN | /usr/local/bin/split -b40k - /usr/piece-`
can handle more data than a single writable CF file holds.
Use `fetch http://server/file | split -b40k - /usr/piece-` to do the
same with an HTTP download.
The last native command can send its output to a file with > or >>.
The pipe character can touch adjacent command words, as in `echo ready|wc -w`.
File redirects accept a pathname directly after the operator. A standalone
`> FILE` creates or truncates the file. Use `>> FILE` to preserve its contents.
Input and output pathnames expand shell parameters and honor quoting.
Large files supplied with `<` stream through `cat`, `cksum`, `cmp`, `cut`, `grep`,
`head`, `md5`, `more`, `sed`, `sum`, `tail`, `tee`, `tr`, and `wc`. For example, `wc -c < /mnt/dos/BIG.BIN` can count a file larger
than 64 KiB without copying it into the shell's pipeline buffer.
On CF builds, `wc -L` reports the byte count of the longest newline-terminated
line. With several files, the total shows the largest length across those
files. `wc -m` counts characters using the single-byte C locale.
[FreeBSD wc(1)](https://man.freebsd.org/cgi/man.cgi?query=wc&sektion=1)
Use `cksum FILE ...` for POSIX CRCs, `cksum -o 3` for reflected CRC-32,
or `sum FILE ...` for historical BSD checksums and block counts.
Use `md5 FILE` for a file checksum or `md5 -q FILE` for the digest alone.
Packaged CF images also include `sha256`. Use `sha256 -r FILE ...` to
print each digest followed by its file name, or `sha256 -c DIGEST FILE`
to check a file against a known digest. `time md5 -t` and
`time sha256 -t` measure
the time to hash 64 KiB of generated data in memory.
[FreeBSD md5(1)](https://man.freebsd.org/cgi/man.cgi?query=md5&sektion=1)
The disk-loaded shell's `tee` can copy piped or redirected input to a spool
file while passing it on to the next pipeline stage. Use `-a` to append.
`grep` accepts lines up to 3,072 bytes from disk, or 6,384 bytes with
the disk-loaded shell. On CF builds, use `grep -c` to
count selected lines and `grep -q` to stop at the first match with a status
and no output.
The disk-loaded shell defaults to basic regular expressions, also
available with `-G`. Use `grep '^foo-[0-9]*$' FILE` for a basic pattern
or `grep -E '^(foo|bar)-[0-9]+$' FILE` for an extended pattern.
On packaged CF images, `egrep` selects extended expressions and `fgrep`
selects literal matching.
The matcher supports groups, alternatives, `*`, `+`, `?`, `^`, `$`, `.`,
counted repetitions, ASCII bracket ranges, negation, named character
classes, and backslash escapes. Patterns can use up to 64 matcher states,
12 bracket classes, and eight nested groups. See `man grep` for limits.
Use `-F` for literal matching, `-x` to match a complete line, or
`-e PATTERN` to search for a pattern that begins with a dash. Quote
patterns and filenames that contain spaces.
When given several files, `grep` prefixes matches and counts with
their filenames. Use `-h` for plain output, `-l` to list matching files,
or `-m COUNT` to limit the matches selected from each file.
On packaged CF images, `rgrep PATTERN PATH` searches files below a
directory and prints each match with its pathname and line number.
`sed` supports `s/old/new/[g]`. The disk-loaded shell also accepts patterns
in substitutions, `\1` through `\9` in replacements, `p` to print changed
lines, and `y/from/to/` to translate bytes. Use
`sed -n '2,5p'` to print lines 2 through 5 and `sed '2,5d'` to omit them.
Use `sed -n '$p'` for the last line. Regular expression addresses work
with both `p` and `d`. For example, `sed -n '/^root:/p' /etc/passwd`
prints matching account lines. Use `-E` for extended expression syntax.
Use `cut -c 1,4-6,10-` to select columns, or `-b` to select bytes the
same way. Use `cut -d ':' -f 1,3-4` to select fields separated by colons.
The disk-loaded shell accepts up to 12 comma-separated ranges, with
positions through 65,535. Field mode uses tabs by default and accepts
`-s` to skip lines without a delimiter.
The released CF images ship a native `tr` that supports byte ranges,
octal escapes, ASCII character classes, deletion, and squeezing.
Use `tr -cd '[:print:]' < FILE` to keep printable ASCII bytes.
Use `vis -cw FILE` to show control bytes and whitespace as escapes and
`unvis` to recover the original bytes, including embedded NULs.
The AT CF and disk-loaded shell builds can compare large disk files with
`cmp`. The disk-loaded shell reports the first differing byte and line
or names the shorter file. Quote names containing spaces and use `-` for
standard input. Use `cmp -l` to list differing bytes in octal or `cmp -s`
for the exit status alone. Give one or two offsets after the filenames
to start comparing at those positions. The offsets accept decimal, octal
with a leading zero, or hexadecimal with `0x`. [FreeBSD 2.2.1 cmp(1)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+2.2.1-RELEASE&query=cmp&sektion=1)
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
Each terminal keeps up to sixteen commands in 512 bytes of history.
On disk-loaded shells, type part of a previous command and press Ctrl-R
to find it. Press Ctrl-R again for an older match or Down to return toward
the command you were typing.
On disk-loaded shell builds, press Ctrl-F in `edit` to find literal text,
then Ctrl-N to find the next occurrence. Search wraps at the end of the
file. Press Ctrl-G and enter a line number to jump to it. Escape cancels
either prompt. Page Up and Page Down move by one screen of text.
Ctrl-K cuts the current line and Ctrl-U pastes it above the current line.
Each cut replaces the saved line.
Press Ctrl-O and enter a new `/spool` pathname to save a copy and continue
editing it. This also works with text opened from mounted source or FAT16
files. Ctrl-O preserves existing destinations. Ctrl-Z reverses the most
recent edit. Press it again to redo that edit.
Run `pico FILE` on the packaged CF images for Pico-style shortcuts.
Ctrl-O saves, Ctrl-W finds text, and Ctrl-X exits. On a CF build from
source, `edit -p FILE` selects the same shortcuts.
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
Use Ctrl-C to copy a file from `/spool`, `/mnt/dos`, or another readable volume.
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

See the [VGA programming reference](rebuilding.md#program-the-vga-console)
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
`export NAME[=VALUE] ...`, and `unset [-v] NAME ...`. The variable table is private to each
terminal session. It holds 1,268 bytes of names, values, and record data
in conventional memory. With enough extended memory for the private
segments, each terminal gets a 4 KiB variable table.
Up to 352 bytes of that table can be exported to native programs.
Put several standalone assignments on one line, such as `CC=cc CFLAGS=`,
to set them together.
Use `export "$entry"` when a variable holds a complete `NAME=value` pair.
Use `env` to display exported shell variables. `HOME`, `PWD`, and `TERM`
follow the login, current directory, and terminal. `PATH` can be assigned
using its current value, for example `PATH="$PATH:/spool/bin"`.
Use `printenv PATH` to read one exported value or `printenv` to list the
environment passed to native programs.
[FreeBSD 2.2.8 printenv(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=printenv&sektion=1)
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
On disk-loaded shells, `$LINENO` gives the starting line of the current
script command, including across loop iterations and sourced files.
`. FILE ARG ...` gives the sourced file up to nine positional arguments
and restores the caller's arguments afterward. Shell variables remain
shared. With no arguments, the sourced file continues to use the
caller's positional arguments.
`eval "$TEXT"` can run several lines in the current shell. The expanded
command can occupy up to 1 KiB. Bodies over 512 bytes use a temporary CF
extent that the shell releases when evaluation ends.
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
such as `[ -x /bin/sh ]` and `[ -s /etc/passwd ]`. Use `[ -x /etc ]` to
check whether a directory is searchable. Use `-nt` and `-ot` to
compare recorded modification times on `/spool` and `/mnt/dos`. See `man 1 test`.
Use `-a` and `-o` for compound conditions. For example,
`[ -r config.h -a -s config.h ]` checks both properties.
In scripts, `if` and `elif` accept a condition followed by `; then`, or
`then` at the start of the next line. A line beginning with `then` or
`else` can continue with a command. Disk scripts also accept
`if CONDITION; then COMMAND; else COMMAND; fi` on one line.
A completed block returns the status of its selected branch.
Disk scripts support up to eight nested control blocks.
In disk scripts, an unquoted `#` at a word boundary introduces a comment.
Here-document data and literal input to `write` and `append` retain hashes.
`case`, `if`, `for`, `while`, and `until` all count toward that limit.
Active inner loops save their outer loop state in temporary RAM frames.
In a `case` pattern, quotes and escapes protect spaces, wildcards, and
the `|` and `)` delimiters. The disk-loaded shell expands parameters in
case patterns. Unquoted values retain wildcard matching and can contain
spaces within the same pattern. A `case` subject can also take up to
511 bytes from a command substitution after trailing newlines are removed.
A backslash at the end of a command line joins it to the next line.
Quoted strings can span physical lines. The shell keeps the newline in
the argument except at an escaped line ending in double quotes.
Disk scripts can feed here-documents to commands. For example,
`cat >conftest.c <<'EOF'` copies the following lines through the line
before `EOF` as literal text. An unquoted delimiter enables parameter
and arithmetic expansion and joins backslash-continued lines. Use
`<<-` to strip leading tabs. The shell uses a CF spool slot for input
over 512 bytes. A script can use its own pipes and here-documents when
its output is redirected with `sh FILE > LOG`.
Run `sh FILE [ARG ...]` or execute a path whose first line is `#!/bin/sh`.
Use `chmod +x FILE` and place its directory in PATH to run it by name.
Scripts accept up to 15 arguments. Use `$0` for the script name, `$1`
through `$9` for the first nine arguments, and `${10}` through `${15}`
for the rest. `$#` gives the argument count.
`sh -c 'echo "$1"' build hello` runs a quoted command with `build` as
`$0` and `hello` as `$1`.
Use `"$@"` as a quoted word to pass those arguments to another command
with their spaces and empty words intact.
Set `PS1='at286# '` at a disk-loaded shell prompt or in your `.profile`
to choose the literal prompt text for that session. Run `unset PS1` to
restore the default prompt.
Use `shift [COUNT]` to consume arguments. Use `set ARG ...` or
`set -- [ARG ...]` to replace them while keeping `$0`.
In a disk script, `for ARG; do` iterates over the positional arguments,
including empty arguments.
In `for ITEM in WORDS; do`, the expanded word list can fill a normal
159-byte command line. The shell keeps longer lists in a temporary RAM
descriptor and releases it when the loop or script ends.
Use `while getopts ab: OPT; do` to parse short options from those arguments.
The installed `getopt` utility also normalizes short option lists for
scripts that expect the historical BSD command. See `man getopt`.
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
of a file. Use `less -N +42 FILE` to show line numbers starting at line 42.
Press `g` or Home to return to the beginning. Press `/`, enter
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
`rmdir -p a/b` removes `b` and then tries to remove `a` when it is empty.
[FreeBSD rmdir(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+1.1.5.1-RELEASE&query=rmdir&sektion=1)
Use spaces around pipe and redirection operators. The pathname can follow
`>` directly on a here-document line. A stage holds up to
1,024 bytes in RAM on the floppy shell or 512 bytes on the split CF
shell. On the disk-loaded shell, larger stages can use an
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
On disk-loaded CF images, `sleep .25` waits for a quarter second.
`stop PID`, `kill PID`, and `wait PID` work from the prompt. `wait`
collects the child's status and releases its slot. Job control is
session-local and operates on individual children. Pipelines run
sequentially through the buffer.

### Compile and share a native program

Run `cc hello.c` and `./a.out` from `/root` on the disk-loaded console.
See [Native userland](native-userland.md) for examples of compiling,
inspecting, and sharing programs and the available compiler and runtime features.

## Build from inside 286BSD

The guest can compile native utilities with `make world` and reassemble a
bootable kernel with `make bootstrap`. Use `man as` for native assembler
options, including the `-p` progress report for long CF builds.
Build commands and toolchain requirements are in [Rebuilding 286BSD](rebuilding.md).

### Run with root files and swap on the DOS CF card

For a separate 286BSD partition on a DOS card, see
[CF storage and swap](cf-storage.md). It covers the read-only DOS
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
The file and build commands follow the source data. The compiler
library has its own extent. All command overlays share a 16 KiB
window on the server and AT images. The compiler also loads library support into its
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
with the embedded shell and 158 KiB with the disk-loaded shell.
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
Use `chmod +x FILE` and `chmod -x FILE` to set or clear execute permission
on a regular file in `/spool`. `ls -l` and `test -x` report the stored
setting, and it follows the file on rename.
The workstation and server images store native ports in the read-only
`/usr/local/bin` catalog, leaving writable spool slots for local files.
Both include `arithmetic`, `banner`, `caesar`, `factor`, `fish`, `fortune`,
`hangman`, `morse`, `number`, `pom`, `ppt`, `reversi`, `zinfo`, and `zrun`. Try
`echo 'SOS 286' | morse -s | morse -r` from a console or Telnet session.
In `fish`, ask the computer for a rank in your hand. Type `quit` to leave.
Run `pom` to estimate the Moon's phase from the hardware clock. It uses
integer arithmetic and the mean lunar cycle, with the new moon of
January 6, 2000 as its reference.
[NASA phase catalog](https://eclipse.gsfc.nasa.gov/phase/phasecat.html)
[NASA 2000 phase dates](https://eclipse.gsfc.nasa.gov/phase/phases1901.html)
In `reversi`, enter a coordinate like `d3`, or type `?` for legal moves.
Run `reversi -2` for two players sharing a terminal.
`ppt '286BSD on paper tape'` prints a roll of punched tape, and adding
`| ppt -d` decodes it. [OpenBSD ppt(6)](https://man.openbsd.org/ppt.6)
Build the optional GCC IA-16 interpreter to play version 3 story files
directly from the DOS CF card.
[Extended Z-machine build](rebuilding.md#build-the-extended-z-machine-interpreter)
Use `banner -w 40 286BSD | more` to page through a sign drawn with the
Berkeley font.
`caesar 13` rotates text by 13 positions. With no argument, `caesar`
guesses the rotation of an English passage using integer letter scores.
Both CF images include `compress` and `zcat` for BSD `.Z` archives with
10- to 13-bit codes. Use 4 MiB of RAM for 13-bit codes. Create an archive with
`tar -cf /spool/project.tar project`. When extracting onto writable CF storage,
`tar -xf` restores executable permissions on regular files. Run QEMU with
`CF_RAM=2M` or more for `tar -cf - project | compress > project.tar.Z` and
`zcat project.tar.Z | tar -tf -`.
Use `find project -print | cpio -o > project.cpio` to write a newc
archive. Run `cpio -it < project.cpio` to list it or `cpio -id < project.cpio`
to extract it into the current directory. The CF build exchanges this
format with other systems and preserves executable files.
[NetBSD cpio(5)](https://man.netbsd.org/NetBSD-10.2/cpio.5#New_ASCII_Format)
Use `base64 archive > archive.b64` to turn a binary file into copyable
text. Run `base64 -d archive.b64 > archive.copy` to recover the bytes.
Use `-w 0` for one unbroken stream.
[RFC 4648](https://www.rfc-editor.org/rfc/rfc4648.html)
After `srcmount`, use `make -f /usr/src/ports/extra/Makefile.integrity integrity`
to rebuild `base64` and `sha256` into `/spool/bin`. The makefile also accepts
each binary's output path as a target.
For a small text project, `shar project project/main.c > project.shar`
generates a shell archive. Run `sh project.shar` in the destination
directory to extract it.
The optional `gunzip` decoder reads `.gz` and `.tar.gz` files. Choose a
CF-backed history window for conventional-memory systems or a RAM-backed
window for machines with extended memory. [GCC IA-16 build instructions](ia16.md#decompress-gzip-archives)
Use `gzip -k notes.txt` to create `notes.txt.gz` and keep `notes.txt`.
Use `gzip -c notes.txt > notes.txt.gz` or
`tar -cf - project | gzip -c > project.tar.gz` to create gzip files.
The native encoder keeps a 256-byte window and runs in conventional RAM.
[DEFLATE](https://www.rfc-editor.org/rfc/rfc1951.html) [gzip format](https://www.rfc-editor.org/rfc/rfc1952.html)
An optional `unzip` build lists typical DOS ZIP archives, verifies their
members, and writes a selected member to standard output. It reads ZIP
files directly from `/mnt/dos`. [GCC IA-16 build instructions](ia16.md#read-zip-archives)
The optional `aes-speed` build times OpenSSL's portable AES code on the
286 and on a modern host. [Benchmark build instructions](ia16.md#benchmark-openssl-aes)
The DOS partition uses 56 writable slots.
Run `make release` with NASM, Node.js, QEMU, and `zip` to build the
versioned archive under `build/`. It compiles the ports in QEMU and
verifies the installations after reboot.
The release also includes the DOS and floppy protected-mode demos
assembled by the guest as `build/PMDEMO.COM` and `build/pmboot.img`.
`build/286AT120.IMG` and `build/286AT144.IMG` boot the AT kernel from
1.2 MB and 1.44 MB floppies using boot sectors assembled inside 286BSD.
The floppy images save small files under `/tmp` and the account homes
when you run `sync` or halt. The base system remains read-only.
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

The emulator commands and coverage are in [the verification guide](verification.md).

## FreeBSD source

`uname -a` uses the BSD field order. `uname -m` and `uname -p` report
`i286`, `uname -o` reports `286BSD`, and `uname -i` reports `GENERIC`.
`uname -r` prints the release number.
See [FreeBSD imports](freebsd-imports.md) for source and build details.

This product includes software developed by the University of California,
Berkeley and its contributors.

## Backlog

See the [project backlog](backlog.md).
