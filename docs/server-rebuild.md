# Rebuild the complete server shell

Boot the CF server or CF workstation with directories enabled. `rebuild-shell.sh -n`
assembles the resident server shell, the compiler and its library, and
the other server overlays in `/usr/build`. It links the resident
shell to the command entry points emitted by the guest assembler.
Use `-n world` to also build the runtime, linked DOS loader, and DOS
repacker in the same invocation.

```sh
srcmount
cd /usr/src
make buildworld
```

During the long assembly steps, `buildworld` reports each layout and
output pass and every 2,048 source lines processed. An assembly pass can
take long enough on an AT for these reports to be several minutes apart.
The assembler caches four label sectors in the shell's idle C compiler
output buffer. It also keeps a bitmap of label hashes to skip reads
when a label is absent. Possible matches still use the full name.
These checks save work on both CF- and RAM-backed build extents.
Press Ctrl-C at the console to stop the build during an assembler pass,
during C compilation, or before the next make recipe. The shell returns
status 130. Interrupting `cc -o` preserves the previous executable.
Press Ctrl-T during an assembler pass to see the foreground command,
its process state, and CPU time while the build continues.

To rebuild the bundled tools and network services on the running server,
run `make ports` from `/usr/src`. The installer places the rebuilt
programs in `/spool/bin` on the writable `/usr` volume.

To build with edited includes, run `make -f /usr/src/BSDmakefile buildworld`
from the writable directory containing the edits.
The full build regenerates resident addresses used by the overlays and
kernel. The server image reserves 36 sectors for the resident shell, so
an edit can grow into that space without moving the overlays. Each overlay
must fit its recorded sectors. Keep the shell workspaces and worker ABI
in their installed locations.
After the first build, pass an overlay name, such as `-n language`, to
rebuild it and relink the shell. Run `rebuild-shell.sh -n kernel` to
build the runtime, loader, and repacker from the linked shell. If a
full build stops after writing `/usr/build/ready`, use the same
command to restart at the runtime build. The marker records the source
image's build ID. Rebuild the shell after upgrading the source image
before using an overlay-only or kernel-only build.

If a full build stops after `Saved the compiler checkpoint.`, run
`make BUILD_MODE=resume buildworld` from `/usr/src`. For a build from
another directory, add `-f /usr/src/BSDmakefile` and run it from that directory.
Keep the source image and local edits the same. This reuses the compiler
outputs, resident map, and completed overlay checkpoints. It checks
that a saved overlay still matches its symbol file before reusing it.
The build then assembles the remaining overlays, links the shell, and
rebuilds the runtime and loader. Start a full build when changing source files.

The build uses the disk controller and NE2000 address from the boot
report. It also keeps separate instruction and data support when the
FreeDOS boot report shows `I&D`. To target a different machine,
pass `NET_FLAGS`.
For example, select XTIDE and an NE2000 at `0x320` with this command.

```sh
make NET_FLAGS="-DCF_XTIDE=1 -DNE2K_BASE=0x320" buildworld
```

On a server booted from `286NET.IMG`, stage the finished build at the
root console.

```sh
make installworld
```

Copy the release's `286BOOT.BAT` and `SPOOLGET.COM` to the DOS drive's
root directory, then reboot to FreeDOS and run these commands.

```dos
C:\286BOOT INSTALL
C:\286BOOT /B:9600
```

The installer creates `NEWNET.COM` and `NEWNET.IMG` in an empty slot.
Once both files are saved, `286BOOT` selects them on subsequent boots.
`286BOOT STOCK /B:9600` starts the previous pair. Free space for one
complete image is required. Save the previous update files under unused
names before installing another pair into the `NEWNET` slot.

You can also use `SPOOLGET` directly to select image and output names.
It copies the rebuilt shell, overlays, kernel, and worker runtime to
a new image. When you build on the server, pass its image as both inputs.

```dos
SPOOLGET /N C:\286NET.IMG C:\286NET.IMG C:\NEWNET.IMG C:\NEWNET.COM
```

To run the repacker built by `-n world`, export it to an unused DOS
file with `SPOOLGET C:\286NET.IMG spoolget.com C:\NEWGET.COM`. Use
`NEWGET` as the command name in the repack step.

Use the rebuilt repacker when updating a split FreeDOS server. A loader
that exceeds the standalone boot area is saved as the new `.COM`, and
the repacker marks the companion `.IMG` for that loader. Copy and boot
the generated files as a pair.

For a workstation build, use the workstation image as the first input.

```dos
SPOOLGET /N C:\286BSD.IMG C:\286NET.IMG C:\NEWNET.IMG C:\NEWNET.COM
```

Test the rebuilt server with `C:\NEWNET.COM /B:9600 /I:NEWNET.IMG`.
Once the rebuilt pair is saved, run `rebuild-shell.sh -n clean` in
286BSD to reclaim the generated files under `/usr/build`. The
command keeps shared tools in `/spool`. Use `-n world` for the next
complete build.

When you are ready to install it as the default, save the previous
`286NET.COM` and `286NET.IMG` under unused backup names and rename the new
pair to `286NET.COM` and `286NET.IMG`. The server loader checks the root
catalog, worker runtime, and libc before starting the shell. Keep the
loader and image from the same build together.

The host packer can produce the same image for comparison or testing.

```sh
node tools/cfspool.mjs pack-net build/286BSD.IMG build/286NET.IMG build/NEWNET.IMG
```

Run `make test-native-server-selfhost FREEDOS_IMG=build/freedos-test.img`
to build and repack the server from the server itself in QEMU.

## Install from a raw CF boot

Build and boot a fresh raw update image on a primary ATA controller.
The commands below use a QEMU image with 8 MiB so the assembler can
keep temporary tables in RAM.

```sh
make cf-update
make run-server DISK=build/cf-update.img CF_RAM=8M
```

The image has two system slots. It starts in slot A, with `/usr`,
`/tmp`, and home directories on the same volume. Run the following at
the root console.

```sh
srcmount
cd /usr/src
make buildworld
make installworld
reboot
```

`installworld` checks the linked kernel, resident shell, command
overlays, and worker runtime before writing slot B. It writes the boot
header last. The next boot starts B and keeps the same user files and
source tree. `dmesg` reports the running slot.

Hold either Shift key while the BIOS starts the disk to boot slot A.
Start A before installing another build. The boot sector also starts A
if the B kernel header or checksum fails. The raw installer expects
the same root catalog and disk layout used by the running image.
