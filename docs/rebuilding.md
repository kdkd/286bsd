# Build from inside 286BSD

```text
cd /usr/src
cat Makefile
make -f Makefile world
/tmp/hello
/tmp/fact
echo $?
ls -l /usr/obj
cksum /usr/obj/286BSD.COM
uuencode /usr/obj/286BSD.COM 286BSD.COM
```

The guest reads its build manifest and compiles the five small C
programs into shared `/tmp`. `fact` exits with 120 after computing
5 factorial using a compiled loop. Make room for the five outputs if
another session has already filled `/tmp`.

The AT CF and disk-loaded C compilers accept named escapes such as `\n`,
up to three octal digits, and hexadecimal escapes such as `\xff` in
character and string literals. Numeric escapes must fit in one byte.

For the kernel stage, the guest assembler reads
`/usr/src/sys/i286/clock.s` and generates the bytes for the real
8259 PIC and 8254 PIT initialization routine. The guest linker
combines that routine with the current boot image's immutable core and saved loader prefix
and exposes a complete COM at `/usr/obj/286BSD.COM`. The stock result
is byte-for-byte identical to the input.

The guest can rebuild the kernel image with a modified clock module.

```text
cd /home/guest
sed s/11932/12000/ /usr/src/sys/i286/clock.s > clock.s
make kernel clock.s
file /usr/obj/286BSD.COM
cksum /usr/obj/286BSD.COM
uuencode /usr/obj/286BSD.COM 286BSD.COM
```

Save the output from `begin 644 286BSD.COM` through `end`, then run
`uudecode` on the host to recover the executable. The linked artifact
belongs to the building session. Use `make -f FILE buildkernel` to
select an alternative manifest with a `buildkernel: SOURCE` rule.

## Assemble the whole image in the guest

Build a source disk on the host and attach it as a secondary IDE master.

```sh
make source-disk DISK=build/my-source.img
make run DISK=build/my-source.img
```

```text
srcmount
ls /usr/src/sys/kern
ls /usr/src/freebsd-2.2.8
cc -o /tmp/origtrue /usr/src/freebsd-2.2.8/usr.bin/true/true.c
/tmp/origtrue
echo $?
cc -o /tmp/origyes /usr/src/freebsd-2.2.8/usr.bin/yes/yes.c
/tmp/origyes hello
# Ctrl-C returns to the shell
make bootstrap
cksum /usr/obj/FULL286.COM
```

The 8 MiB disk keeps swap and saved files alongside the packed source
tree. It exposes the canonical NASM kernel files, imported FreeBSD
source, and the whole-image build records. The host generates
the build records from NASM's assembly listing. The guest reads them,
lays out labels, resolves near calls and jumps, and emits a fresh COM
into an empty memory bank. Short jumps keep their assembled offsets.
`make bootstrap 12000` replaces the PIT divisor
before assembly. `make bootstrap clock.s` assembles a guest-edited
clock source and places the module into the newly assembled image.
`uuencode /usr/obj/FULL286.COM FULL286.COM` exports the result.
The host still preprocesses the other canonical NASM sources.

## Assemble the AT kernel from source

Boot the disk-loaded AT workstation from the release's `cf-boot.img`.
The CF source volume includes the matching shell assets and layout
checksums generated during the host build. Assemble the COM in 286BSD.

```text
srcmount
make -f /usr/src/sys/kern/Makefile.at native-kernel
```

For the DOS pair `286DOS.COM` and `286BSD.IMG`, or a CF image built
with `CF_VT_SWAP=1`, use the `native-kernel-vt` target. Both targets
write the COM to `/spool/kernel.com`.

With A20 enabled and enough extended memory, split-shell CF builds
reserve temporary assembler pages in RAM. `meminfo` reports the
reservation. Smaller configurations store the same pages on CF. In QEMU,
run `make run-cf DISK=build/cf-boot.img CF_RAM=4M` to use the workstation
RAM workspace. Use `CF_RAM=5M` for the server workspace.

Export it with `uuencode /spool/kernel.com NATIVE.COM`, decode it on the
host, and copy `NATIVE.COM` to the CF card beside the matching
`286BSD.IMG`. From DOS, run `NATIVE.COM /B:9600` to use the serial console.
The assembled loader can differ from NASM's output. It uses the
disk-loaded shell from the companion image. Use `SPOOLGET.COM` under
FreeDOS to copy a rebuilt loader out of a DOS CF image.
[Export a guest-built file](dos-cf.md#export-a-guest-built-file-from-freedos).
Use the linked kernel targets below to repack the full CF image with
rebuilt shell and runtime code.

From the CF server or AT workstation, build the NE2000 server kernel with
`make -f /usr/src/sys/kern/Makefile.at native-kernel-net`.
Export `/spool/286net.com` and run it from FreeDOS beside the matching
`286NET.IMG`. This native build targets an NE2000 at `0x300`
and standard ATA at `0x1f0`. The workstation image includes the server
shell assets required for the build. The native loader reads the stock
worker runtime from the matching server image. This keeps the loader
and its working data within the kernel segment's 64 KiB limit.
For an XTIDE revision 1 layout at `0x300` and an NE2000 at `0x320`,
use `native-kernel-xtide` instead. That target writes
`/spool/xtide.com` for use with the matching XTIDE server image.
The native XTIDE COM has been assembled in the guest. The full native
server build described below also booted on the physical IBM AT.
[IBM AT test](at-demo.md#full-native-server-rebuild)
Use `make test-native-xtide FREEDOS_IMG=build/freedos-test.img` to repeat
the native assembly and check the resulting loader.

Run `make test-native-kernel FREEDOS_IMG=build/freedos-test.img` to
assemble the COM in QEMU, then boot FreeDOS again with the result.
Set `BSD286_BOOT_DOSBOX=dosbox-x` to also boot it with a 286 CPU model.
`make test-native-server FREEDOS_IMG=build/freedos-test.img` runs the
server build and verifies that it serves HTTP over the emulated NE2000.

Use `Makefile.net` to also rebuild the server's worker runtime and libc.
Run it from your working directory to include edits to `runtime.inc`.

```sh
make -f /usr/src/sys/kern/Makefile.net native-kernel
```

Select XTIDE at `0x300` and an NE2000 at `0x320` with `NET_FLAGS`.

```sh
make -f /usr/src/sys/kern/Makefile.net NET_FLAGS="-DCF_XTIDE=1 -DNE2K_BASE=0x320" native-kernel
```

Both builds write `/spool/286net.com` and `/spool/286net.rt`. Reboot to
FreeDOS and export both files to the root of the DOS drive beside the
matching `286NET.IMG`. The rebuilt loader reads the root catalog from
that image and the worker runtime from `286NET.RT`. The commands below
assume you built on the server. For a workstation build, use
`C:\286BSD.IMG` as the source image.

```dos
SPOOLGET C:\286NET.IMG 286net.com C:\NEWNET.COM
SPOOLGET C:\286NET.IMG 286net.rt C:\286NET.RT
C:\NEWNET.COM /B:9600
```

Use `native-kernel-admin` when you also want to rebuild server commands
such as `uname`, `ifconfig`, or `traceroute`. Put the edited assembly
includes in your working directory. The build checks the overlay's size
and command entry points against the installed server shell.

```sh
make -f /usr/src/sys/kern/Makefile.net native-kernel-admin
```

Pass the same `NET_FLAGS` when targeting XTIDE. In FreeDOS, export the
updated loader and runtime as above. Export the overlay before running
the rebuilt loader.

```dos
SPOOLGET C:\286NET.IMG 286net.ovl C:\286NET.OVL
```

The loader uses the matching `286NET.IMG`. It reads `286NET.OVL` from the
DOS drive when a command in the administration overlay runs and checks
its checksum before executing it. If the file is missing or damaged,
those commands fail and the rest of the shell remains available.
The XTIDE build assembled a 65,159-byte loader within DOS's COM size
limit. Use the full server rebuild below for the raw CF boot slots.

## Rebuild the complete server shell

[Build and install the server](server-rebuild.md).

## Rebuild the native worker library

The split-shell CF kernel reads `/lib/libworker.o` at startup, checks its
checksum, and maps it as shared read-only user code. Native programs
use this copy for the allocator, file streams, and formatted output.
This saves executable space in programs that use `malloc`, `fopen`,
`printf`, `strdup`, or other routines in this library. `strdup` and
`strndup` return writable, terminated strings that you can release
with `free`. Existing v7 and v8
executables still use the routines embedded at build time. The older
worker entry points in `/lib/libc.a` remain available to existing programs.

Native C supports the BSD routines `bcmp`, `bcopy`, `bzero`, `index`,
and `rindex` from `<strings.h>`. `bcopy` takes the source first and
handles overlapping ranges in both directions.
[FreeBSD 2.2.8 library manual index](https://man.freebsd.org/cgi/man.cgi?apropos=1&manpath=FreeBSD+2.2.8-RELEASE&query=st)

The compiler accepts literal formats with up to eight conversion
arguments. The format supports 16-bit integer, character and string
conversions, flags, widths, and precisions. `snprintf` returns the full
length when the buffer fills. See `man 3 snprintf` for the conversion rules.

To rebuild and check the shared library in the CF guest, run the
following commands.

```sh
srcmount
as -O -I /usr/src/sys/kern -b -o /spool/libworker.o /usr/src/sys/kern/worker-library.asm
cmp /spool/libworker.o /lib/libworker.o
```

## Rebuild the workstation shell

On the disk-loaded AT, `make -f /usr/src/sys/kern/Makefile.at native-runtime`
writes `/spool/runtime.bin`. It contains the process startup image,
worker extensions, and libc archive. The native assembler reproduces
these bytes from the same assembly sources used by the host toolchain.
The `native-pack-runtime` target builds the runtime and encodes it as
`/spool/runtime.pak` using the CF boot packet format.
The linked kernel targets assemble the runtime into the boot store and
compress it with the native packer. The runtime store includes the
installed clock source. The loader unpacks the installed root catalog
into its own segment. To try a runtime change, put an edited
`runtime.inc` in the same working directory as your other local sources.
The build checks that the existing native entry points and data offsets
match the installed image so installed programs can still run.

On the disk-loaded workstation, rebuild the resident shell and all 11
overlays in one run. The build emits the overlay entry points into
`/spool/resident-link.inc` and uses them to link `/spool/shell.bin`.
The raw overlays and their symbol tables also go to `/spool`.

```text
srcmount
sh /usr/src/sys/kern/rebuild-shell.sh
```

To edit sources, create a working directory under `/spool` and run the
build from there. The DOS workstation image supports spool directories.
For a standalone CF build, use `CF_DIRS=1` or `CF_WIDE=1`.
The native assembler reads matching files in the working directory first
and finds the other includes in `/usr/src/sys/kern`. The following edits
the command list printed by `help`.

```sh
mkdir /spool/work
cd /spool/work
cp /usr/src/sys/kern/shell-basic.inc shell-basic.inc
vi shell-basic.inc
sh /usr/src/sys/kern/rebuild-shell.sh language
```

After the first full build, give the script one overlay name to rebuild
that overlay and relink the resident shell using the saved symbol files.
The names are `cc`, `make`, `as`, `files`, `editor`, `filters`,
`admin`, `language`, and `pager`. Run a full build for changes to shared
includes or the assembler storage overlay.

After the shell rebuild, run
`make -f /usr/src/sys/kern/Makefile.sh native-linked-kernel` to calculate
the checksums and assemble `/spool/linked-kernel.com` in the guest.
Run make from the same directory to use local edits to `kernel.asm` and
its includes. For a kernel-only edit, reuse the existing shell payloads.
Use `native-linked-kernel-vt` for the DOS workstation profile with
console swap. The kernel retains the source image's layout.
The resident shell must keep its recorded size, and each overlay must
fit its allotted sectors.

The DOS workstation can [package the result on its own CF card](dos-cf.md#rebuild-the-workstation-from-its-cf-card).
The host command below also supports a partitioned CF disk image.

Halt the guest before packaging the result on the host. Use the
workstation image that contains the build outputs in its spool.

```sh
node tools/cfspool.mjs pack build/cf-boot.img build/rebuilt.img
make run-cf DISK=build/rebuilt.img
```

The packer writes a new image after checking the kernel's expected shell
layout and checksums. Start with a wide workstation image if the linked
kernel needs to grow. Some smaller images use the spare boot sectors for
source files.

For the DOS workstation profile, package the raw `286BSD.IMG` file
and extract the matching loader.

```sh
mkdir -p build/rebuilt-dos
node tools/cfspool.mjs pack build/286BSD.IMG build/rebuilt-dos/286BSD.IMG
node tools/cfspool.mjs get build/286BSD.IMG linked-kernel.com build/rebuilt-dos/286DOS.COM
```

`make bootstrap` continues to assemble the seed kernel from the
lowered records on the source volume. Use `native-linked-kernel` or its
DOS variant to rebuild the kernel with the new shell. To run
`make test-dos-cf` on a repacked pair, set `BSD286_DOS_BOOTSTRAP_KERNEL`
to the original seed loader and `DOS_RELEASE_DIR` to the repacked files.

The `native-resident` target assembles the resident shell from the same
sources as the host build and writes `/spool/shell.bin`. The workstation
image supplies the packed root pathname source and the installed address
map for standalone builds. The one-command build replaces the overlay
entries in the final link with guest-generated addresses. It still uses
the installed workspace, runtime, and asset addresses.

The `native-make-overlay`, `native-as`, and `native-as-storage` targets
rebuild the make overlay, the main assembler overlay, and its disk symbol
and branch relaxation overlay. They write `/spool/make.ovl`,
`/spool/as.ovl`, and `/spool/as-storage.ovl`.

The `native-cc` and `native-cc-library` targets assemble the C compiler
and its library overlay into `/spool/cc.ovl` and `/spool/cc-lib.ovl`.
On the CF workstation, `make -f /usr/src/sys/kern/Makefile.cc native-link-cc`
builds both overlays using definitions emitted by the guest assembler.
The first compiler pass lays out its code using the library's base
address for cross-overlay branches. The library build reads the symbols
from that pass, and the final compiler build uses the resulting library
addresses along with the resident shell and worker runtime symbols.
The resident shell build still uses its seed map from the workstation
image. The symbol-bearing intermediates end in a 16-bit table offset
and a magic word. `symdefs` writes their definitions to
`/spool/cc-link.inc` and `/spool/cc-library-link.inc`.

On CF, `cp` and `mv` accept `-f` for replacing a destination. Use `--`
before a source name that starts with a dash.
The `native-files` target assembles the file commands, including `cp`,
`touch`, `wc`, and `ar`, into `/spool/files.ovl`.
The `native-editor` target assembles the editors and file browser into
`/spool/editor.ovl`.
Use `make -f /usr/src/sys/kern/Makefile.sh native-filters` to rebuild
`/spool/filters.ovl`, which contains commands such as `grep`, `sed`,
`sort`, `strings`, and `man`.
The same makefile's `native-admin` target builds `/spool/admin.ovl`,
which contains `top`, `find`, `md5`, and system administration tools.
From the workstation, `native-admin-net` builds `/spool/admin-net.ovl`
for the server image, including its network clients and service commands.
The `native-language` and `native-pager` targets rebuild shell parsing
and script execution, and the overlay for `less`, `ls`, and process
reports. They write `/spool/language.ovl` and `/spool/pager.ovl`.
The CF test compares the rebuilt shell and overlays byte for byte,
installs them on a test disk, and uses them to assemble the worker
runtime, compile and run `expand`, and copy, timestamp, and edit its
output after reboot.

## Assemble using the DOS CF card

When no secondary IDE disk is available, build a DOS companion with
`make source-file`. Put `286SRC.NSK` in the current DOS directory before
launching `286BSD.COM`. For `286AT.COM`, use `make source-file-at` and
copy the generated `AT286SRC.NSK` as `286SRC.NSK`.

The standalone DOS loader reads the companion before entering protected mode. It
requires extended memory plus an additional 64 KiB of conventional
memory for input. After boot, `dmesg` reports whether it was preloaded.
Run `make bootstrap` and export the COM with `uuencode` from VGA or
serial. The companion carries the lowered build records. It stores common
call targets once and can reuse bytes already generated by the assembler.
The assembler still resolves symbols in its second pass. It also accepts
version 2 through version 4 companions.

Use `make source-tree` to build `286TREE.NSK` and place it beside
`286SRC.NSK` in DOS. The source tree uses up to two additional 64 KiB
blocks of conventional memory. After boot, `srcmount` exposes the ports,
many of the imported manuals, and selected original FreeBSD sources, including
`true.c`, `false.c`, `yes.c`, and `sync.c`.
`make source-tree-compact` builds `286MINI.NSK` for a single block with
the ports and fewer reference files. Rename it to `286TREE.NSK` in DOS.
Both layouts pack file data within sectors to fit their memory budgets.
The secondary IDE source disk carries the complete NASM source and all imports.
Kernel sources and port Makefiles retain their checkout bytes, including Unix line endings.
The CF source tree includes the native build inputs. The full release ZIP
and repository also include the Node.js tools for host-side builds and tests.
Packed CF source trees can use the complete sectors between the
bootstrap records and the first disk-loaded command overlay.
The workstation and server use the same limits for that area.
The kernel checks the bootstrap header before reading it.
Images with an embedded shell can also use the unused shell template region.
Disk-loaded shells can use complete sectors after the boot kernel. The
kernel checks the boot header before reading a source file in that area.

## Assemble native programs and boot sectors

`as -o demo demo.s` builds a worker executable. On disk-loaded builds it
reads source files a block at a time and accepts 3,072 bytes of code,
`db` or `dw` lists, and a 2,048-byte symbol table. Each symbol uses
three bytes plus the length of its name. It supports byte and word
registers in `mov`, `add`, `sub`,
`cmp`, and `xor`, along with `loop` and `int`. Register operands can be
paired with memory addresses such as `[0x1000]`, `[bp-2]`, and
`[bx+si+16]`. The register selects byte or word access.
Use `[es:bx+si]` or `[cs:table]` to override the default segment.
Write `mov byte [si], 1` or `add word [bp-2], 42` for an immediate
with a memory destination. The word form emits a full 16-bit immediate.
For word arithmetic, use an explicit byte immediate, such as
`cmp cx, byte 63` or `sub word [bp-2], byte -1`, for a sign-extended
operand from -128 through 127.
Immediate operands, absolute memory operands, and `db` and `dw` data
can refer to labels with a numeric displacement, such as `[table+2]`.
Indexed addresses also accept labels in either order, as in
`[cs:table+bx-2]` and `[bx+si+table]`. Indexed label references use a
word displacement in both passes, including references to later labels.
Displacements accept products and parenthesized expressions, as in
`[es:di+0x20*8]` and `[bx+(1<<7)]`.
Integer expressions accept single or double quotes around up to two
bytes. The first byte goes in the low byte, so `'/B'` equals `0x422f`.
Use `org` before emitting code or data to specify the base address for
absolute label references. The default origin is zero. Declare numeric
constants with `NAME equ EXPRESSION`. Expressions accept the arithmetic
and bitwise operators used by `%assign`, plus previously defined absolute
symbols. Use a previously defined constant in
`org`, or use a constant anywhere an absolute label is accepted.
On disk-loaded shells, word constants accept NASM's `0x`, `0o` or
`0q`, `0b`, and `0d` prefixes, with either case.
Labels may share a line with an instruction. Before `db`, `dw`, `dd`,
`dq`, `resb`, `resw`, `resd`, or `resq`, the colon is optional. A label such as `.loop`
belongs to the last nonlocal label, so routines can reuse local names.
Use `routine.loop` to refer to it from another routine. Qualified symbol
names fit in 47 characters, including the period.
Names beginning with `..@` are visible from any scope and leave the
current local label scope in effect.
`db` also accepts quoted bytes. Use `SIZE equ $ - LABEL` to get the length
of data starting at a label. `dd` and `dq` store 32-bit and 64-bit decimal
or hexadecimal literals in little-endian order. They also accept 16-bit
labels and constants. Build and run the supplied example.

```text
srcmount
as -o /spool/asmhello /usr/src/ports/hello.s
/spool/asmhello
```

Use `as -b -o FILE SOURCE` to write up to 65,535 bytes of raw machine code
to a spool file. Raw spool builds normally use a 4,608-byte symbol table.
If output and symbols together exceed 5,120 bytes, the assembler
uses a spare spool extent until assembly succeeds. A failed assembly
preserves any existing destination. `times N dd VALUE` repeats a data value.
Use `db`, `dw`, `dd`, or `dq` for the width. The count accepts 16-bit arithmetic,
numeric definitions, and constants already defined with `equ`.
`times N - ($ - $$) db 0` pads the output to byte position `N`.
The boot-sector example uses this form to place its signature at bytes
510 and 511.
Use `resb`, `resw`, `resd`, or `resq` with an absolute count to reserve byte,
word, doubleword, or quadword storage. Flat output fills it with zeros.
Use `absolute ADDRESS` after the last emitted instruction or byte to
declare storage at a fixed address or an existing label. Reservations in
this area advance the address without adding bytes to the output file.
Use `equ` with `$` and known labels to calculate offsets and sizes.
Use `align N` to pad to a power-of-two boundary with NOP bytes, or
`align N, db VALUE` to choose a fill byte. `alignb N` pads with zeros.
The origin must already be aligned to `N`. The DOS demo uses this to
align its descriptor table.
`/usr/src/ports/pmboot.s` is a second boot sector. It sets up a descriptor
table, enters 286 protected mode, and writes to VGA text memory and COM1
at 115200 baud, 8N1. `make test-native-boot-286` assembles it on the guest and
checks its serial output in DOSBox-X with the 286 CPU selected.
Set `BSD286_CF_TRACE=1` to print the QEMU serial transcript during this test.
The native assembler accepts `sgdt`, `sidt`, `lgdt`, and `lidt` with
memory operands. Use `sldt`, `str`, `lldt`, `ltr`, `smsw`, `lmsw`,
`verr`, and `verw` with a word register or memory operand.
`lar` and `lsl` take a word register destination and a word register or
memory source. Use `mov` between a segment register and a word register
or memory operand. Use `call` and `jmp` with a word register or a
bracketed pointer for near indirect transfers. For a far transfer, use
`call far [si]` or `jmp far [si]` to read an offset and segment from
memory, or supply both words directly as in `jmp 0x1234:0x5678`.
Use `not`, `neg`, `mul`, `imul`, `div`, and `idiv` with a single byte or
word register or a sized memory operand such as `mul word [bp - 2]`.
The same operand sizes apply to `inc` and `dec`.
Use `imul ax, 7` to multiply a word register by a signed immediate, or
`imul dx, [bp - 2], byte -3` to multiply a separate source. The assembler
emits a word immediate unless you request `byte`.
String instructions accept repeat prefixes, such as `rep movsb` and
`repne scasb`, and segment overrides, such as `ss rep movsw` and
`es lodsb`. The assembler also accepts `cbw`, `cwd`, `pusha`, `popa`,
`pushf`, `popf`, `cld`, `std`, and `iret`. The decimal adjust
instructions `aam` and `aad` default to base 10 and accept a byte operand.
Use `in` and `out` with `al` or `ax` and a port in `dx` or an
immediate port number from 0 through 255.
Use `lea` with a word register and a bracketed address. `test` accepts
registers, memory, and immediate masks, with a size on memory when paired
with an immediate, as in `test byte [si], 128`.
Use `lds`, `les`, and `bound` with a word register and a bracketed
address. Stack frame instructions include `enter SIZE, LEVEL` and `leave`.
Both `ret` and `retf` accept an optional word count of bytes to discard
from the caller's stack. The assembler also accepts `int3`, `into`,
`xlat` and `xlatb`, and the decimal adjustments `daa`, `das`, `aaa`,
and `aas`.
Use `push` and `pop` with word registers, segment registers, or
bracketed memory. `push` also accepts immediate values and labels.
It emits a word immediate by default or a signed byte immediate with
`push byte`. Use `xchg` with two same-size registers or a register and
a memory operand. [NASM instruction reference](https://www.nasm.us/doc/nasmaf.html)
Use `bits 16` and `cpu 286` to declare the instruction mode. Conditional
jumps, `loop`, `loope` (`loopz`), `loopne` (`loopnz`), `jcxz`, and
`jmp short LABEL` require a target from 128 bytes before to 127 bytes
after the next instruction.
Use `incbin "FILE"` to insert bytes from a disk or RAM file and
`%include "FILE"` to assemble source from a separate file. Both search
the current directory first. Pass up to four `-I DIR` or `-IDIR` options
to search additional directories in order. An assembly can insert up to
eight binary ranges within the overall output limit. Use
`incbin "FILE", OFFSET, LENGTH` for a range. Omit `LENGTH` to include
everything from the offset to end of file. Both arguments accept
16-bit expressions resolved on the first pass. A range ends at EOF
when the requested length exceeds the remaining bytes.
[NASM INCBIN](https://www.nasm.us/doc/nasm03.html#section-3.2.3)
The assembler follows up to eight levels of nested includes and reuses a
frame when each included file ends. It streams source files from RAM,
the spool, the source volume, and the DOS partition. DOS source files
and included files can exceed 64 KiB. An `incbin` range can cross that
boundary, subject to the 16-bit offset and the output limit.

Use `%define NAME` for a flag or `%define NAME NUMBER` for a 16-bit
integer constant, including a number with a leading sign.
`%define NAME (EXPRESSION)` stores a parenthesized
numeric expression and resolves its definitions at each use.
`%define NAME IDENTIFIER` replaces an identifier in active assembly text,
including label definitions and macro calls. Use `%define NAME "TEXT"`
to substitute a quoted string in a data directive. Identifiers inside
quoted text keep their bytes.
Use `%define NAME(argument) REPLACEMENT` for a single-argument textual
macro in instructions and data. For example, `%define U(x) (x-base)`
lets `dw U(label)` refer to a label relative to `base`. Parenthesized
expressions can include forward labels and are resolved on the second
pass. Immediate, branch and word data operands can use arithmetic
without enclosing parentheses. In those expressions, `$` denotes the
address at the start of the line and `$$` denotes the origin.
Expansion rescans its replacement and keeps quoted text literal.
The disk-loaded assembler accepts lines up to 111 bytes, including
after macro expansion. Recursion and longer expansions report an error.
Text definitions share two banks totaling 768 bytes. Each value takes
the bytes in its text plus a terminator. The source line limit
determines each value's maximum length. Text names share the name
table with numeric definitions, which work in
data and immediate operands. Use `%strlen NAME "TEXT"` to store the
length of a quoted string or a definition that expands to one. A
multiline macro can store the result in a `%%` local name.
Use `%defstr NAME TEXT` to make a quoted string from tokens, with
expansion of aliases and single-argument macros. A standalone numeric
macro becomes signed decimal. The text can use up to 45 bytes and must
leave either single or double quotes available to delimit the string.
[NASM string definitions](https://www.nasm.us/doc/nasm05.html#section-5.3.9)
`%ifdef NAME` and `%ifndef NAME` select source, with optional
`%elifdef NAME`, `%elifndef NAME`, or `%else` branches and a closing
`%endif`. Definitions and conditions are shared with included source.
The assembler allows sixteen levels of conditional nesting. Macro names
can use up to 31 characters. The table packs shared definition names
into 1,296 bytes, using four bytes plus the name length per definition.

On the disk-loaded AT workstation, use `as -L -b -o FILE SOURCE` for
larger sources. The assembler stores preprocessor flags, numeric values,
and labels in unnamed CF extents. The label table can use up to 96 KiB
of disk space. Raw builds hold 1,280 bytes of macro text. The multiline
macro table fits 39 names of 31 bytes or at least 60 short names.
Output beyond 512 bytes uses a separate extent. The assembler releases
its workspace when the command finishes
and preserves the previous output if assembly fails. In `-L` mode,
conditional branches and CX-dependent branches use fixed-width 286
sequences with a near jump. Add `short` before the target to require an
8-bit displacement.

Use `as -O -b -o /spool/FILE SOURCE` on the disk-loaded AT to shrink
conditional branches, CX-dependent branches, and unqualified direct
jumps. The assembler lays out the program
with short branches, then widens branches that need the extra range.
It repeats the layout until the addresses settle and writes the result
to CF. Explicit `short` operands still require an 8-bit displacement.
The first 4,960 candidates can shrink. Later branches use the long form.
This mode also uses sign-extended byte immediates for word arithmetic
and `imul` when the value fits and the expression contains only constants.
Add `-p` to show layout and output passes and report every 2,048 source
lines the assembler processes.
The assembler reuses the loaded read-only source chunk when `%rep`
rewinds within it. A 4,750-iteration test on QEMU reduced system calls
from about 9,780 to 280 while producing the same bytes as NASM.

Use `%if` and `%elif` with `$` and previously defined labels to
check layout during assembly. For example, `%if $-table != 32`
checks whether 32 bytes have been emitted since `table`.

Pass `-DNAME` to define a flag or `-DNAME=NUMBER` to supply a value from
the build recipe. Up to fifteen definitions can come from the command line.
Leading `-D` flags can be used with either
`-o` or `-b -o`. Use `%assign NAME EXPRESSION` to evaluate and store a
numeric definition, for example `%assign SLOT SLOT+1`. Use `%undef NAME`
or `-UNAME` to remove a definition. Command-line definitions and removals
are applied in order. An active `%error MESSAGE` prints the message and
stops assembly. Expressions use 16-bit literals and definitions
with `+ - * / % << >> & ^ |`, unary `+ - ~ !`, and parentheses. Division,
remainder, and right shift use unsigned values. Parentheses and unary
operators can nest twelve levels. `%if` and `%elif` can compare expressions
with `=`, `==`, `!=`, `<>`, `<`, `<=`, `>`, or `>=` as unsigned
values. Use `&&`, `^^`, and `||` to combine tests. Logical operators
evaluate both operands and return 0 or 1. [NASM expression syntax](https://www.nasm.us/doc/nasm03.html#section-3.5)
Use `%rep COUNT` and `%endrep` to repeat a source block. The assembler
evaluates the count at entry, then rewinds the source for each iteration.
Repeat blocks can nest four levels deep. A count of zero skips the body.
Repeats within one chunk of a read-only source reuse the loaded bytes.

Use `%macro NAME COUNT` and `%endmacro` to define a block with up to
nine arguments. Invoke it by writing `NAME` followed by any
comma-separated arguments. Use `%1` through `%9` in the body and `%0` for
the count. Braces in `%{1}_end` separate a parameter number from adjacent
text. Use `%1 %+ _end` to join tokens across whitespace. Quoted text
preserves commas and percent signs. Use `%macro NAME MIN-MAX DEFAULT`
to accept a range and supply one optional default of up to 15 bytes.
At the minimum arity, the default becomes the next argument and counts
toward `%0`. An omitted optional argument expands to empty text. The
assembler supports eight definitions, including macros read from included
source.
Calls and includes share eight reader frames. The disk-loaded AT allows
up to seven nested macro calls. Use
`%%label` for a label local to each invocation. Macro-local names can
contain up to eight characters after the percent signs. Use
`%unmacro NAME COUNT` or `%unmacro NAME MIN-MAX` to remove a definition
and reuse its slot.

```text
srcmount
make -f /usr/src/ports/Makefile.cf bootsectors
uuencode /spool/pmboot.bin PMBOOT.BIN
```

`/usr/src/ports/pmdos.s` builds a 286 protected-mode demo that starts
from DOS. The program derives its descriptor bases from the segment DOS
loaded it into, then writes to VGA text memory and COM1 at 115200 baud,
8N1. It holds the display until you reboot. The assembler supports
`shl`, `shr`, `sar`, `rol`, `ror`, `rcl`, and `rcr` with byte or
word registers and an immediate count or `cl`.

```text
srcmount
make -f /usr/src/ports/Makefile.cf dosdemo
uuencode /spool/pmdemo.com PMDEMO.COM
```

Decode the output, copy `PMDEMO.COM` to a DOS disk, and run `PMDEMO`.
For white text on a red background, assemble with
`as -DPM_ATTR=0x4f -b -o /spool/pmred.com /usr/src/ports/pmdos.s`.
The release includes the guest-built `build/PMDEMO.COM` and a bootable
1.44 MB floppy image at `build/pmboot.img`.
`make test-native-boot-286` also saves the verified guest-built executable
as `build/PMDEMO.COM` on the host.

To rebuild the system floppy's boot sector, mount the source volume.
Assemble `boot-test.asm` from `/usr/src/sys/kern` with `-DFLOPPY_STORE=1`,
`-DFLOPPY_END=N`, and `-b`. Set `N` to one plus the kernel COM size
rounded up to 512-byte sectors. Add `-DFLOPPY_1200=1` for 15-sector
tracks. The release places the guest-built sector before the matching
floppy kernel. `make floppy-images` builds both images on the host.

The standalone CF boot sector also builds from canonical source inside
286BSD. Mount the source volume and export the assembled sector.

```text
srcmount
make -f /usr/src/ports/Makefile.cf cfloader
uuencode /spool/cfmbr.bin CFMBR.BIN
```

The release includes the guest-built `build/CFMBR.BIN`. It contains the
boot code and signature. The image builder adds the partition table.

The clock module keeps its 96-byte limit. Its assembler resolves labels
for `call`, `jmp`, `jz`, and `jnz`. Builds with an embedded shell accept
up to eight labels.
A program can use 16-bit register stack operations and simple arithmetic.
A two-line source containing `mov ax, 37` and `ret` returns status 37
when run.

## Cross-compile with GCC IA-16

The [GCC IA-16 guide](ia16.md) covers cross-builds, the startup object,
and the compact and extended executable formats.

## Program network clients and servers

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
to open a TCP connection to an IPv4 address. Connections to `127.0.0.1`
or the machine's own interface address stay inside the kernel. Loopback
also works without an NE2000. Put `index.html` in `/spool/www`, then run
`fetch http://127.0.0.1/` to read it from the guest shell. The server
reserves four slots for native TCP alongside its Telnet, FTP, and HTTP
services. Use `read`, `write`, and `close` on the descriptor. Reads can
return short counts and return zero after the peer closes its sending side
and the receive queue is empty. A blocked reader sleeps until data,
EOF, or a reset arrives. Writes can return short counts when the
send queue fills. Closing queues FIN after pending output.
`shutdown(fd, SHUT_WR)` queues FIN and keeps reads available.
`SHUT_RD` discards pending input and makes subsequent reads return EOF.
`SHUT_RDWR` applies both operations.

To receive TCP connections, bind a stream socket to a port with
`bind(fd, addr, 16)`, then call `listen(fd, 1)` and
`accept(fd, peer, peer_len)`. Bind to `127.0.0.1` to accept connections
only from the local machine. A wildcard listener also accepts connections
to the interface address. The peer address and length can be zero
when the program only needs the new descriptor. Multiple listening
descriptors can stay open on separate ports. Each queues one connection
for acceptance at a time. Pending, accepted, and outbound connections
share those four slots. Closing a listener frees its pending
slot and keeps accepted connections usable.
[OpenBSD accept(2)](https://man.openbsd.org/accept.2)

On split-shell CF builds, call `poll(records, count, timeout_ms)` to wait
for activity on terminals, files, or pipes. The server also supports sockets.
Each of up to 32 records holds three 16-bit words for the descriptor,
requested events, and reported events. Pass an `int` array with the native
compiler. A zero timeout checks immediately, and -1 waits indefinitely.
Positive timeouts use the 10 ms kernel tick. The event flags are in
`<poll.h>`. [OpenBSD poll(2)](https://man.openbsd.org/poll.2)

## Program the VGA console

Native C programs can call `vga()` from `<sys/vga.h>` in the foreground
on `ttyv0` on disk-loaded builds.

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

## Build and install ports

The disk-loaded shell expands unquoted `*`, `?`, and bracket patterns in
the final component of a pathname argument. For example, `ls *.c` lists
matching C files and `cc -o probe probe?.c` can select one source. Matches
are sorted by name. Start the pattern with `.` to include hidden names.
Use `ls [[:digit:]]*.c` for filenames that begin with an ASCII digit.
Quote or escape individual characters to keep them literal, as in
`ls "source files"/*.c`. Unmatched words keep their original spelling,
and the resulting command must fit within 159 bytes. Use `sh -f` or
`set -o noglob` in a script to disable pathname expansion.

Run `make -f Makefile -V CC -V CFLAGS` to inspect the values that make
loaded from a manifest, its includes, the environment, and command-line
assignments. Make prints one line per query and exits. References
such as `$(CC)` stay literal with `-V`. Use `-v` to expand them. The last
`-V` or `-v` sets the format for all queries. Pass `-e` to give exported
variables precedence over Makefile assignments. The default machine
and architecture are both `i286`. `.CURDIR` and `.OBJDIR` report
make's working directory, including when set with `-C`.
Use `.undef NAME` to discard earlier Makefile assignments to a name.
Command-line overrides and the inherited environment still apply.
Use `.include "${CONFIG_FILE}"` to expand an include path from earlier
assignments. Quoted paths can contain spaces and relative paths start
in the directory containing the current Makefile.
Use variables in a rule name such as `$(PROG): $(OBJS)` and in `.PHONY`
lists. A rule name must expand to one target. Make expands the name
using assignments above the rule and any command-line overrides.
In recipes and prerequisites, `${NAME:Udefault}` supplies a default for
an undefined variable, and `${NAME:Dtext}` supplies text only when the
variable is defined. Each reference supports one modifier. Its value
can contain another reference, such as `${CC:U${FALLBACK_CC}}`.
[FreeBSD make(1)](https://man.freebsd.org/cgi/man.cgi?query=make&sektion=1)

Path modifiers operate on the words in the expanded value. Use
`${FILES:H}` for the directory parts, `${FILES:T}` for the last path
components, `${FILES:R}` to remove each suffix, and `${FILES:E}` to
keep only suffixes. These follow the FreeBSD 2.2.6 word rules.
Use `${FILES:M*.c}` to select matching words or `${FILES:N*.c}` to
select the rest. Patterns accept `*`, `?`, bracket sets and ranges,
C-locale named classes such as `[[:alpha:]]`, and backslash escapes.
Use `${SOURCES:.c=.o}` to substitute a literal suffix in every matching
word. A missing replacement removes the suffix.
Use `${SOURCES:S/.c$/.o/}` for literal search and replacement within
each word. Anchor a match with `^` or `$`, add `g` after the last
delimiter to replace all matches, and use `&` for the matched text.
You can choose a different delimiter and escape special characters.
Patterns and replacements are literal text.
[FreeBSD 2.2.6 make(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.6-RELEASE&query=make&sektion=1)

`make -f /usr/src/ports/Makefile.cf /spool/bin/m4` builds the native
macro processor. It provides the BSD quote syntax, `define`, `ifdef`,
`ifelse`, and `dnl`. Use `$0` for the macro name, `$1` through `$4` for
positional arguments, and `$#` for the argument count. Run `man m4` for examples
and input limits.
[M4 conditionals](https://ftp.gnu.org/old-gnu/Manuals/m4-1.4/html_chapter/m4_5.html)

Use `install -d DIR ...` to create an installation tree and
`install -c SOURCE ... DIRECTORY` to copy programs or data into it.
`install -c SOURCE DEST` can replace a single file. The destination
name is updated after the copy completes, and installed files use the
filesystem's standard access rules. Add `-v` to print each path.
Use `install -C` to compare the contents before replacing a file.
An identical file keeps its modification time.
On writable CF files, `install -m 644` disables execution and
`install -m 755` enables it. With `-C`, the requested mode also applies
to an identical destination. Use `install -d -m 755` for directories.
[FreeBSD 2.1.5 install(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.1.5-RELEASE&query=install&sektion=1)
Use `touch -r REFERENCE PATH ...` to copy a stored modification
time onto spool files or directories. The reference can be a dated
file on `/mnt/dos`. Add `-c` to skip absent destinations.
Use `touch -t [[CC]YY]MMDDhhmm[.SS] PATH ...` to set a UTC modification
time between 1980 and 2107. Without a year, it uses the RTC year. Use
`00` through `68` for 2000 through 2068 or `80` through `99` for 1980
through 1999. The disk stores modification times in two-second increments.

Use `.ifdef NAME`, `.ifndef NAME`, or `.if defined(NAME)` in a native
Makefile. Use `.if empty(NAME)` to test whether a variable expands to
an empty string. Both absent and explicitly empty variables pass.
Use `.if empty(SRCS:M*.c)` to test the result of a make modifier.
Use `.if exists(PATH)` to test for a file or directory. Quoted paths can
contain spaces, and relative paths start in make's working directory.
Use `.if "${MODE}" == "debug"` or `.elif "${MODE}" != "release"`
to compare expanded strings. Unquoted signed 32-bit decimal and
hexadecimal operands also support `<`, `<=`, `>`, and `>=`.
Separate operands and operators with spaces.
Use `!` before a test to invert it. Chain alternatives with
`.elif`, `.elifdef`, or `.elifndef`, add an optional `.else`, and close
with `.endif`. Conditions see preceding assignments, exported variables,
and command-line assignments, including empty values.
Skipped branches leave their include files unopened and comparison
operands unexpanded. An included Makefile
closes its own conditional blocks. [FreeBSD 2.2.6 make(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.6-RELEASE&query=make&sektion=1)

`eval WORD ...` joins and evaluates the words in the current shell.
Put any pipelines and file redirections inside the evaluated text.
On the disk-loaded shell, each evaluation has a 159-byte limit and up to
four evaluations can nest, subject to available script frame space.

Shell scripts can set options by name with `set -o errexit`,
`set -o nounset`, or `set -o xtrace`. Use `set +o NAME` to turn an
option off. Without a name, `set -o` shows the state and `set +o` prints
the commands needed to restore it. Expand `$-` for the active letters.
Use `set -a`, `set -o allexport`, or `sh -a` to export variables when
they are assigned. `set +a` ends automatic export for new assignments.
Use `set -o pipefail` or `sh -o pipefail` to return the rightmost
nonzero status from a pipeline. If every stage succeeds, the result is
zero. [FreeBSD sh(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD&query=sh&sektion=1)

The workstation and server include `calendar` for personal reminders.
Write a month/day date, a tab, and the event in a file named `calendar`,
or name a file with `calendar -f FILE`. It includes today and tomorrow
by default, or Friday through Monday at the end of the workweek.
[FreeBSD 2.2.7 calendar(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=calendar&sektion=1)

Use `date -u '+%F %T %Z'` to print the hardware clock in UTC. The format
also supports weekday and month names, the UTC offset, and seconds since
the Unix epoch. All fields in one invocation use the same clock sample.
[FreeBSD 2.2.6 date(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.6-RELEASE&query=date&sektion=1)

The CF server includes `whois`. Run `whois org` to query IANA, or use
`whois -h HOST -p PORT QUERY` for another service. It shares the
connection and output routines with `finger` and is built from
`/usr/src/ports/extra/finger.c` with `-DWHOIS_CLIENT=1`. [RFC 3912](https://www.rfc-editor.org/rfc/rfc3912.html)

The native C compiler accepts parenthesized integer expressions in
object-like macros, such as `#define PAGES ((SIZE + 511) / 512)`.
Alongside `__286BSD__` and `__i286__`, it holds 14 macros with short
names or eight with 15-character names.
It resolves the referenced definitions when the macro is used. The
expression can appear in a preprocessor condition, array bound, or
ordinary C expression. File-scope integer initializers and `case` labels
also accept constant expressions. The file-scope table fits 24 globals
with one-character names, or eight with 15-character names. Arrays,
initializers, and `case` labels
can use `sizeof` on the same types, arrays, and literals as ordinary code.
Use `sizeof *p` for a local pointer or array element, or `sizeof a[0]`
with a constant-expression subscript. The operand generates no code.
Use `signed`, `signed int`, or `signed short` for signed word declarations.
`auto` and `register` local declarations use the normal stack layout.
`register` is also accepted on parameters.
Local `char` and `unsigned char` scalars store one byte. Reads promote
that byte to a nonnegative `int`, and `sizeof` returns one for either type.
Use `&name` for the address of an automatic byte or word scalar or a
word parameter. A scalar compound assignment such as `total += n`
returns the stored value, including when it occurs inside an expression.
Scalar and element updates also accept `<<=` and `>>=`. Statements can
update an array or a pointed-to byte or word with `*p -= n`,
`buf[i] |= mask`, or `words[i] *= n`. The address is evaluated once.
A function such as `read(fd, &ch, 1)` can update the
same stack slot the caller reads through `ch` or a pointer.
The compiler reports source and generated-code capacity failures
separately. A generated-code failure includes the current source line.
Run `cc --version` or `cc -v` to identify the native compiler.
Use `cc -E -DNAME=VALUE -I /spool main.c > main.i` to save preprocessed
source on the disk-loaded system. Integer, string, and parenthesized
expression macros expand in source tokens. The output includes integer
typedefs from local headers and retains system include directives.
Compile the result with `cc main.i`.
The disk-loaded compiler streams CF sources up to 32,767 bytes. When a
source exceeds its 6,383-byte workspace, it retries with leading
indentation and CRLF pairs compacted within input blocks. Indentation
after backslash-newline splices is preserved.
It emits `ENTER` for stack frames and immediate `IMUL` for constant right
operands. Word arithmetic, bitwise operations, and comparisons can read
right operands directly from local or global storage. Calls can push local
words directly. Constant negation and complement are folded, as is arithmetic
with zero or one when the result is known. Folding preserves side effects.
Comparisons with zero use `TEST`.
Local integer and character arrays accept brace initializers. Elements
take their values when the declaration runs, and unused elements are zero.
Local character arrays also accept quoted strings, including adjacent
literals. A string that exactly fills the array leaves off its final NUL.
Prefix and postfix increments and decrements on array elements evaluate
the index once. A prefix update returns the stored value, including
wraparound for unsigned byte elements.
Compare a byte pointer with an array name to check whether it points to
the first element of that array.
Omit the bound in `int values[] = {1, 2}` or `char msg[] = "hello"` to
let the compiler count the elements. An inferred string size includes its NUL.
File-scope `char` and `unsigned char` variables store byte values.
Initializers and assignments keep the low eight bits, and updates wrap
through zero. `sizeof` returns one byte, and programs can take their addresses.
File-scope enums supply signed word constants for expressions, array bounds,
initializers, and cases. Declare `enum Mode { Quiet, Verbose };` and use
`enum Mode` as a word type. Typedefs accept named or anonymous enum types.
Explicit enumerator values can refer to earlier constants. The first implicit
value is zero, and each subsequent value is one higher than the preceding one.

The split-shell CF compiler accepts comma-separated assignments and
increments in a `for` loop's initializer and update clauses. A semicolon
can serve as an empty loop body.

On disk-loaded builds, `puts()` can be used in an expression. It returns
zero after writing its text and line ending, or -1 if the write fails.

On CF releases, `split -b 24k /mnt/dos/LARGE.BIN /spool/part-` divides a DOS
file into pieces named `/spool/part-aa`, `/spool/part-ab`, and so on.
Byte-sized pieces can use the full 65,535-byte CF file limit.
`split -l 100 FILE PREFIX` divides text by line count. Run `man 1 split`
for the output limits and standard-input syntax.

Use `printf '%s\000' 'one file' 'two files' | xargs -0 -n1 printf '[%s]\n'`
to pass filenames containing spaces to a native command. `man 1 xargs`
describes batching and quoting.
Use `find /spool -type f -name '*.txt' -print0 | xargs -0 printf '%s\n'`
to pass matching paths without splitting them at spaces.
Use `NEXT=$(expr "$NEXT" + 1)` to update an integer from a build script.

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

Both installers also work on a fresh writable CF image with spool
subdirectories. On a populated disk with limited file slots, rebuild the
workstation utilities with `sh /usr/src/ports/install-workstation.sh -w`,
the games with `make -f /usr/src/ports/games/Makefile.cf`, and the server
utilities with `sh /usr/src/ports/install-server.sh -n`. Copy each group's
output to another volume and remove the writable copies to reuse the
slots for the next group.
Use `export PATH=/spool/bin` to run locally rebuilt tools by name.
Use `cal` to print the month from the hardware clock, or `cal -y` for
the current year. `cal YEAR` prints all twelve months in columns, and
`cal MONTH YEAR` shows one month. It accepts years 1 through 9999 and
uses the British calendar cutover in September 1752.
[FreeBSD 2.2.6 cal(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.6-RELEASE&query=cal&sektion=1)

`dd` copies binary data with `if=FILE`, `of=FILE`, `bs=BYTES`,
`count=BLOCKS`, and `skip=BLOCKS` to skip input before copying. Use
`seek=BLOCKS` to position the output and `conv=notrunc` to keep
bytes outside the written region. Omit a filename or use `-` for
the corresponding standard stream.
On the embedded CF shell, compile `/usr/src/ports/extra/dd.c` for
`if`, `of`, `bs`, and `count` with blocks up to 512 bytes. The disk-loaded
build uses `dd-cf.c`, which supports blocks up to 16 KiB, a `k` suffix for
block sizes, `skip`, `seek`, `conv=notrunc`, and `conv=sync`.
Blocks larger than 512 bytes require additional worker heap memory.
On the disk-loaded shell, build `comm`, `pax`, `stat`, `tar`, or `untar` with
`make -f /usr/src/ports/extra/Makefile.cf /spool/bin/comm`, substituting the
target pathname. All five are installed on the workstation and server
release images. `comm` compares two sorted text files, using `-1`,
`-2`, and `-3` to suppress columns and `-i` to ignore ASCII case. One input
can be `-` for standard input. It accepts lines up to 255 bytes.
[FreeBSD comm(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+6.2-RELEASE&query=comm&sektion=1)
The workstation and server images include `paste` to join matching lines
from up to four named files. Use `paste -d , LEFT RIGHT` for comma-separated
columns, or `paste -s -d , FILE` to join the lines within one file.
Build it with `make -f /usr/src/ports/Makefile.cf /spool/bin/paste`.
[FreeBSD 2.2.7 paste(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=paste&sektion=1)
The CF release images include `what` for reading SCCS identification
strings from binaries and source files. Use `what -s FILE` for the
first match or `what -q FILE` for the strings alone.
[FreeBSD what(1)](https://man.freebsd.org/cgi/man.cgi?query=what&sektion=1)
`stat FILE` reports the type and full 32-bit length. Use `stat -f %z FILE`
to print only the length in bytes.
Use `patch -o NEW OLD DELTA` to apply a normal or unified diff and check
its context against the old file. `patch -o OLD OLD < DELTA` updates
the original in place after all hunks succeed. The output retains the
old file's execute bit. To stream the result, leave out `-o` or pass
`-o -` and check the exit status before using the result.
`tar -tf ARCHIVE` lists a V7 or USTAR archive. `tar -xOf ARCHIVE MEMBER`
copies one member to standard output. Use `tar -cf - PATH ...` to create
an archive or `tar -xf ARCHIVE` to extract it. See `man tar`.
`ar t ARCHIVE` lists library members from CF, including archives on `/mnt/dos`.
`ar p ARCHIVE MEMBER > FILE` copies one member's exact bytes. Omit MEMBER
to copy every member in archive order. From a directory under `/spool`,
run `ar x ARCHIVE [MEMBER]` to extract new files and preserve existing ones.
The reader accepts short names,
BSD extended names, and GNU archives with name tables up to 5572 bytes.
On packaged CF images, `ar qc lib.a first.o second.o` creates an archive
and `ar q lib.a more.o` appends a member. The writer stages the archive
beside its destination before replacing it. It preserves member order
and does not generate a symbol index.
[FreeBSD 2.2.6 ar(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.6-RELEASE&query=ar&sektion=1)

Use `pax -w FILE [FILE ...] > /spool/backup.tar` to write a USTAR archive
of regular files up to 65,535 bytes each and recursively include directory
operands. The archive uses relative member names and records fixed
ownership, mode, and times. Paths can be up to 63 bytes and traversal
can descend up to 18 levels below each operand.
Run `untar ARCHIVE` from a writable destination directory to restore
regular files and directories. It creates needed parents, preserves
existing files, and requires relative member names within the destination.
Use `untar - < ARCHIVE` to read through standard input.
On CF, `jot -r 10 1 6 123` generates ten repeatable die rolls.
See `man jot` for sequences and formats. The floppy port counts upward.
`unexpand` converts leading blanks using eight-column tab stops. In the
CF ports, `unexpand -a` also compresses blanks within lines and accepts
files, redirected input, or a pipe.
Use `uudecode -o /spool/data.bin /mnt/dos/DATA.UUE` to recover a binary
from text on the DOS card. The decoder accepts the guest's `uuencode`
output and can write bytes to a pipeline with `-p`.
The CF workstation includes `expand -t TABLIST [FILE ...]`. Use one
number for recurring stops, or a list such as `expand -t 4,12,20` for
specific columns. After the last explicit stop, each tab becomes a
space. Input may come from files, redirection, or a pipe.
The CF port of `colrm` reads fixed-size blocks and accepts columns beyond
32,767, including tabs and backspaces that cross that boundary.
The separate `/usr/src/ports/echo.c` port can be compiled as `bsd-echo`.
It includes the historical `-n` option and the final `\c` suffix.
The CF ports build `fmt` for paragraph wrapping and `catn` for line
numbering. Both can read standard input. `fmt` also accepts files and
optional goal and maximum widths. `catn -b` skips empty lines, and
`catn -n` counts every line.
The FreeBSD `file2c.c` port emits a comma-separated list of input bytes,
with optional opening and closing lines supplied as arguments. As with
other native text filters, CRLF input is delivered as LF.
The packaged `printf` is built from `/usr/src/ports/extra/printf.c`.
Use `printf '[%*.*s]\n' 8 4 286BSD` to set the field width and precision
from arguments. `man 1 printf` lists the conversions and byte escapes.

Build the arithmetic game with `make -f /usr/src/ports/games/Makefile.cf`
after creating `/spool/bin`. Both packaged CF images install it. Run
`arithmetic` on the console or in a Telnet session. The
`-o` and `-r` options follow the BSD game conventions.
[BSD arithmetic(6)](https://man.openbsd.org/arithmetic.6)

The games Makefile also builds `number`. Run `number -l 286` to spell
out a decimal value. It accepts signed decimal fractions, reads standard
input when invoked without operands, and groups values up to 33 digits
without storing them in a machine integer.
[FreeBSD 2.1.5 number(6)](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+2.1.5-RELEASE&query=number&sektion=6)

`factor` accepts decimal integers through 4294967295 from its arguments
or standard input. A zero ends the run. The native build stores each
integer in four base-256 digits and performs trial division using 16-bit
arithmetic. Try `factor 4294967295` or `time factor 4294967291`.

The same Makefile builds `zinfo`. Run `zinfo /mnt/dos/STORY.Z3`
to inspect a version 3 Z-machine story and verify its checksum directly
from the CF card. Both packaged CF images install it.
[Z-machine header format](https://www.inform-fiction.org/zmachine/standards/z1point1/sect11.html)
[Z-machine checksum](https://www.inform-fiction.org/zmachine/standards/z1point1/sect15.html#verify)

`zrun` executes the text and control instructions used by the bundled
`midnight.z3` demonstration, including forward and backward branches
on a zero test. The demonstration reads a packed address from a global,
uses the evaluation stack, and runs word arithmetic and `store` in memory.
The variable encoding of `je` can compare its first operand with up to
three other operands.
On a packaged image, run
`zrun /usr/share/games/midnight.z3`. The archive also includes
`build/MIDNIGHT.Z3` for copying to a DOS disk.
[Z-machine text encoding](https://www.inform-fiction.org/zmachine/standards/z1point1/sect03.html)
[Z-machine branch encoding](https://www.inform-fiction.org/zmachine/standards/z1point1/sect04.html)
[Z-machine globals and evaluation stack](https://www.inform-fiction.org/zmachine/standards/z1point1/sect06.html)
[Z-machine instructions](https://inform-fiction.org/zmachine/standards/z1point1/sect15.html#print_char)
[Z-machine equality branch](https://inform-fiction.org/zmachine/standards/z1point1/sect15.html#je)

### Build the extended Z-machine interpreter

The optional `zrun-ia16` interpreter uses extended RAM for routine frames
and writable story memory. It streams the rest of each version 3 story
from CF. It supports text input and dictionary lookup along with routine
calls, object manipulation, and story memory access.
[Z-machine dictionary format](https://www.inform-fiction.org/zmachine/standards/z1point1/sect13.html)

`RESTART` in Zork I restores the opening story state and clears the
inventory. The interpreter also supports seeded random rolls and can
verify checksummed story data through its declared file length.
[Z-machine opcodes](https://www.inform-fiction.org/zmachine/standards/z1point1/sect15.html)

From the matching 286BSD checkout, use GCC IA-16 and the large-text layout.

```sh
make build/shell-cf-split.bin
node tools/ia16.mjs layout build/shell-cf-split.bin build/zrun-ia16 \
    --large-text --heap-bss
nasm -I src/ -I build/zrun-ia16/ -f elf32 -o build/zrun-ia16/crt.o \
    build/zrun-ia16/crt.asm
ia16-elf-gcc -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
    -Os -ffreestanding -ffunction-sections -fdata-sections \
    -I rootfs/usr/include -c ports/games/zrun-ia16.c -o build/zrun-ia16/zrun.o
ia16-elf-ld --gc-sections -T build/zrun-ia16/286bsd.ld \
    -o build/zrun-ia16/zrun.elf build/zrun-ia16/crt.o build/zrun-ia16/zrun.o
node tools/ia16.mjs pack build/shell-cf-split.bin \
    build/zrun-ia16/zrun.elf build/ZRUN.BIN
```

Copy `ZRUN.BIN` and a version 3 story to the DOS CF card. For example,
the archived Zork I executable is 86,838 bytes and runs directly from
`/mnt/dos`, where files can exceed the 65,535-byte spool limit. The opening
commands `LOOK`, `OPEN MAILBOX`, `TAKE LEAFLET`, `READ LEAFLET`,
`INVENTORY`, and `NORTH` ran on QEMU and DOSBox-X's 80286 model with 6 MiB
of configured RAM.
[Archived Zork I executable](https://github.com/historicalsource/zork1/tree/master/COMPILED)
[Zork I license](https://github.com/historicalsource/zork1/blob/master/LICENSE)

The IA-16 interpreter keeps two 512-byte story sectors in its low
workspace. In QEMU, the same 17-move run to the Troll Room used about
8,800 system calls and 3,853 ATA reads, down from about 23,700 and 5,278
with the 128-byte buffer. Both runs scored 35. The two-sector build also
reached the Troll Room and restored a saved inventory on the DOSBox-X
80286 model.

```sh
/mnt/dos/ZRUN.BIN /mnt/dos/ZORK1.Z3
```

Use `-t` with a fresh path to record the story text and submitted
commands. In Zork I, `UNSCRIPT` pauses the recording and `SCRIPT`
resumes it in the same file. The transcript preserves the case you type.
Version 3 stories can also capture output in up to 16 nested memory
tables. Each completed table holds a byte count followed by ZSCII.
[Z-machine output streams](https://www.inform-fiction.org/zmachine/standards/z1point1/sect07.html)

```sh
/mnt/dos/ZRUN.BIN -t /usr/zork-session.txt /mnt/dos/ZORK1.Z3
more /usr/zork-session.txt
```

At the story prompt, type `SAVE` and enter a writable path such as
`/spool/zork1.qzl`. Use `RESTORE` and the same path in this session or
after rebooting. The interpreter reads both Quetzal memory formats and
uses compression when it makes the save smaller. A Zork I save with
the leaflet in the inventory took 438 bytes on QEMU and DOSBox-X's
80286 model, down from 11,424 bytes with the uncompressed format.
[Quetzal format](https://inform-fiction.org/zmachine/standards/quetzal/)
