# 286BSD 5.40

This is a mostly vibecoded attempt to get something BSD-like running on a
real AT.  It's completely impractical, and based around a dumb idea I've had
for years for how to get sort of unix-like processes working on the 286's
very limited MMU. I got it to the point where you could telnet into it,
build code while a webserver very slowly served pages. It was mostly an
exercise to see if I could give an LLM my protected mode idea, a goal (get
something FreeBSD like running on a 286), a serial console (ctty com1 in
freedos) and remote control of a switchable PDU so it could power cycle the
machine if it crashed.

286BSD is a small BSD-style operating system for the Intel 80286. It
boots from a floppy or from a CF card or hard disk that runs FreeDOS.
The disk build has a shell, editors, network tools, games, and a native
C compiler and assembler.

## Try it in QEMU

With GNU Make, NASM, Node.js, and QEMU installed, run this from a fresh
checkout or an extracted release archive.

```sh
make run-server
```

The first run from source builds and populates `build/cf-server.img`.
Later runs keep its files. The release includes the populated image.
The console opens as `root`. Connect from another terminal with
`telnet 127.0.0.1 2323` and log in as `guest`. Use `PORT=2324` to change
the host Telnet port. Open `http://127.0.0.1:8080/` to see the sample site.

## Choose an installation

| Hardware | What to expect |
| --- | --- |
| 80286, 640 KiB conventional RAM, and a 1.2 or 1.44 MB floppy drive | A small AT shell, file tools, VGA and serial consoles, and snapshots for temporary and home files. |
| 80286 with an XTIDE CF card or a primary ATA disk | A shell and commands loaded from disk, writable project space, snapshots, swap, and the native development tools. |
| Disk system with extended memory | More room for processes and assembly. The server supports up to seven Telnet sessions when its high-memory arenas fit. |
| Disk system with an ISA NE2000 | The server adds Telnet, FTP, TFTP, and HTTP tools. The IBM AT demo used a card at I/O address `0x320`. |

Build the release archives on the host with `make release` or
`make release-xtide`. The first command produces the full archive with
floppy, QEMU, and DOS images. The XTIDE archive contains the DOS files
for a controller at `0x300`.

### Boot a floppy

Write `build/286AT120.IMG` to a 1.2 MB floppy or `build/286AT144.IMG` to
a 1.44 MB floppy as a raw image, then boot from that disk. Both images
start the AT kernel from a boot sector assembled inside 286BSD. The
base filesystem is read-only. On a writable disk, `sync` or `halt`
saves small files in `/tmp` and the account homes for the next boot.
Manual pages and sample sources load from the floppy when opened.
Run `make run-floppy` to try the 1.44 MB disk in QEMU.

[Floppy storage details](docs/cf-storage.md#writable-floppy-snapshots)

### Start from FreeDOS

Use a FAT16 CF card or hard disk that already boots FreeDOS. Copy the
pair you want to its root directory. Allow 15 MiB of free space for each
pair. Files in the XTIDE archive are at the top level. In the full archive
they are in `build/`.

| Use | Files | DOS command |
| --- | --- | --- |
| Workstation | `286DOS.COM` and `286BSD.IMG` | `286DOS` |
| NE2000 server | `286NET.COM` and `286NET.IMG` | `286NET` |

For a 9600-baud serial console, run `286NET /B:9600`. Reset to return
to DOS. Inside 286BSD, `/mnt/dos` shows the FAT16 files read-only and
`/usr` has writable project space in the companion image. If extended
memory appears as zero, try the FreeDOS boot entry that skips FDXMS286.

Use `make release-xtide XTIDE_NE2K_BASE=0x320` for an NE2000 at `0x320`
with an XTIDE controller. For a primary ATA controller, set `NE2K_BASE`
when running `make release`. The physical driver currently polls the
card. Packaged servers request an address with DHCP and set the clock
once when the network is ready. Use `ifconfig ne0` to see the address or
`dhclient` to request a new lease. Keep Telnet on a private LAN or QEMU
loopback.

With at least 1,920 KiB of extended RAM, add `DOS_SPLIT_SUBC=1` to
`make release-xtide` to include SubC and its rebuild sources.
Use `DOS_SPLIT_TOOLCHAIN=1` with the IA-16 cross-toolchain to add Ash
and the standalone compiler driver to the XTIDE release.

See the installation guide and the serial, VGA, and Telnet walkthrough.
[FreeDOS and CF instructions](docs/dos-cf.md)
[Keep writable files when updating a CF image](docs/dos-cf.md#preserve-files-when-updating-a-cf-image)
[Physical IBM AT demo](docs/at-demo.md)

## What to try

```sh
help
uname -a
meminfo -s
ls -1 /usr/bin
locate kernel.asm
fortune
quiz purpose command
reversi
patchbay
```

Try `pico notes.txt` or `vi notes.txt` to edit a file. Use `man sh` for
shell commands and `top` or `vmstat -s` to watch the machine. Run
`clock 5` on a populated disk image for a large terminal clock.
Boot the server in QEMU and run
`desk` in its VGA window for the desktop. On the populated disk image,
`zrun /usr/share/games/midnight.z3` starts the bundled text adventure.
Run `cube 32` to draw a rotating wireframe in the terminal.
Run `life -n 24` to watch a glider move across the terminal.

The guest home contains a README and a small C program. In a guest
session, run `cc -o hello hello.c` and then `./hello`. Bundled tools are
in `/usr/bin`. Use `/usr/local/bin` for programs you install. Create a
project directory under `/usr` to keep
larger files on CF. The server includes a sample website at `/usr/www`.
Open the server's IP address in a browser or run `fetch http://127.0.0.1/`
inside 286BSD to see it.

The optional Almquist shell image includes a standalone `/bin/sh` and
BSD text tools for scripts and pipelines. Run `ee notes.txt` for the
FreeBSD Easy Editor in an ANSI terminal.
[Build and run the Ash server image](ports/ash/README.md)
[Compile C from Ash](ports/subc/README.md#run-the-standalone-compiler-from-ash)

## Rebuild on the 286

On the CF server, mount the source volume and build the base system
with the native toolchain. Run these commands at the root console.

```sh
srcmount
cd /usr/src
make buildworld
make installworld
```

Finish the update with `286BOOT INSTALL` in FreeDOS. The next `286BOOT`
starts the rebuilt server, and `286BOOT STOCK` starts the original pair.
The rebuild uses the current disk controller and NE2000 address. See the
server guide to override them for another machine. For a smaller first
build, `make -f Makefile world` in `/usr/src` builds the sample programs
and kernel clock module. The optional raw CF image can install its
rebuild from 286BSD and start it at the next reboot.

Run `make test-subc-self` on the host to verify that SubC can rebuild
itself from C sources inside an 8 MiB QEMU guest.

[Rebuilding 286BSD](docs/rebuilding.md)
[Build and install the server](docs/server-rebuild.md)
[Optional SubC compiler for programs with structures](ports/subc/README.md)

## More documentation

- [Command and build reference](docs/command-tour.md)
- [Browser console](web-console/README.md)
- [Native userland](docs/native-userland.md)
- [Optional GCC IA-16 ports](docs/ia16.md)
- [Verification](docs/verification.md)
- [FreeBSD source imports](docs/freebsd-imports.md)
- [Backlog](docs/backlog.md)
