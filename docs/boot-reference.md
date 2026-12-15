# 286BSD boot and emulator reference

Use DOSBox-X for 80286 CPU tests and mtools to copy the loader to a
FreeDOS floppy. [Boot and memory layout](cf-storage.md#boot-and-memory-layout)

The CF workstation can assemble its own kernel and the server kernel.
[Native build instructions](rebuilding.md#assemble-the-at-kernel-from-source)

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
For example, `0 2 * * * /usr/local/bin/backup /usr/data` runs a backup at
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
