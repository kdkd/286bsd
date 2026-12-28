# CF storage and swap

`make cf-partition` builds `build/286ATCF-SPLIT.COM` and an 8.5 MiB
`build/cf-partition.img`. Set `DISK` to a new image path for subsequent
builds. Use an inactive primary MBR partition of type
`0xda`, at least 17,408 sectors long, separate from the DOS partition.
The default layout has 56 writable spool entries. The compact image
includes the build sources and command tour. The release archive and
full CF images include the rest of the project documentation.
Write the image at the start of that partition. Copy the loader to the
DOS partition as `286ATCF.COM` and run `286ATCF` from DOS. The loader
expects a CF card in True IDE mode as primary ATA master. Writing the
partition image to sector zero of the card would overwrite the DOS
partition table.

The kernel keeps the paths and shell commands in memory and reads
stock text files from CF when they are opened. The COM and partition
image must come from the same build to load the stock root files.
The split-shell root can span three 64 KiB banks on disk. The extra
banks sit before the writable spool and use the same sector cache.
Its in-memory catalog uses six bytes per file record. The source bank
and name offset share one word, followed by the file offset and length.
The split shell loads its IP parser and network command data on demand.
This leaves a 16 KiB command overlay window, including the native C compiler.
The pipeline overlay starts at partition sector 1400. The assembler's
storage overlay starts at partition sector 1402, followed
by the filters at sector 1405.
The split shell loads `ls` and the pager from partition sector 1437.
The language overlay starts at sector 1478, the assembler at 1510, and
the source index at 1539. The file commands start at sector 3786. The make
and checksum overlay starts at sector 3818, before the extra root banks.
Both the workstation and server use this layout. Split images with the smaller
spool use an 8.5 MiB partition and include the command tour and manuals.
The release archive also includes the full project documentation.
The space before the boot image at sector 128 is reserved for worker swap.
The console shell can still open saved homes and `/spool` when the
installed root files are from an earlier build. The partition
also provides the source overlay, snapshots, and swap. The disk-loaded
shell mounts the source catalog during startup. `mount` lists it at
`/usr/src` as read-only. `srcmount` can reload it.
The CF source index holds up to 2,048 records. The kernel reads it a
sector at a time using a 512-byte cache in conventional memory. Shell
commands and native programs search new indexes by pathname order.
Directory listings start at the indexed prefix and read its matching
records. Native directory streams use the same index to list the
packaged programs under `/usr/bin`.
Selected manuals for optional programs also use the source index.
They keep their usual paths under `/usr/share/man` and open with `man`.
The split CF build shares four data cache slots among source files,
root files, and writable storage.
FAT16 keeps a separate 512-byte sector of cluster links so that reading
file data does not evict them. In QEMU with 639 KiB of conventional RAM,
scanning a 161,007-byte DOS file took 424 ATA sector reads, down from
501. Both builds reported the same counts and zero ATA transfer errors.
`srcmount` clears cached reads before reloading the catalog. New CF
images pack adjacent source files into shared sectors and use free
sectors beyond the spool groups when needed.
The full split-shell partition occupies 14 MiB. It provides about 5 MiB
beyond the writable `/usr` groups for sources and optional programs.
A raw CF update image uses a further 2 MiB for its alternate boot slot.
Release images store native programs under `/usr/bin` in this
catalog. Bundled section 1 pages for optional tools use the same catalog
under `/usr/share/man/man1`. The kernel reads programs and pages on demand,
and both leave the writable spool slots available for local work. Put
local builds in writable `/usr/local/bin`, which is on the default search
path. `make install` creates the directory when needed. Use
`df -i /usr` to see the free slots, each reserving up to 64 KiB.
Split-shell CF builds use the sorted version 2 index produced by the
image builder. The embedded and floppy shells still read version 1
indexes. The kernel enables swap automatically when the partition has
the expected swap layout.

On split-shell CF builds, `mount` lists active filesystems and
`mount -a` reads `/etc/fstab`. Put a replacement table at `/root/fstab`
to configure the console's mount checks. The command understands
`cfroot` on `/`, `ramfs` on `/tmp` or `/home`, `usrfs` on `/usr`,
`msdosfs` on `/mnt/dos`, and `srcfs` on `/usr/src`. The `noauto`
option skips an entry. A failed entry returns an error unless its options
include `failok`.

The CF table requires writable `/usr` by default. Create project
directories alongside the shipped subdirectories, for example
`mkdir /usr/work`. System files in `/usr/bin`, `/usr/include`, and
`/usr/share` are read-only. Native rebuild scripts still use `/spool`
to access the same allocation.
The per-user `/home` filesystem stores up to 511 bytes per file in RAM
and saves snapshots to disk. Use a directory under `/usr` for downloads
and source files that need more space.

At boot, `/etc/rc` checks the table before enabling network services and
running local startup scripts. A required mount failure leaves a
single-user console. After repairing the filesystem or the table, run
`sh /etc/rc` to complete startup.

On split-shell CF builds, `tail -n +3 file` starts at the third line.
Use `tail -c +3 file` to start at the third byte. Both forms accept
regular files and standard input and continue through the end of input.

## Writable floppy snapshots

The release's 1.2 MB and 1.44 MB AT images keep a read-only base system.
The boot disk in drive A also has two snapshot slots for the shared
`/tmp` directory and the private account homes. Use `sync` to save
those files, `diskctl` to see the generation, or `halt` to save and stop.
Keep the boot disk in the drive during a save. Files can hold up to 511
bytes each, with twelve entries in `/tmp` and eight in each account home.

Both images automatically mount a read-only catalog in `/usr/src` and
read its files from the floppy as needed. Try `ls /usr/src`, `man yes`,
or `srcmount` to reload the catalog. The motor stops within two seconds
of the last disk access.

Compile the bundled text filter with
`cc -o /tmp/rot13 /usr/src/ports/rot13.c`. Run `echo 286BSD | /tmp/rot13`
to see `286OFQ`.

The kernel writes the new snapshot before committing its checksum.
At startup it can load the previous snapshot if the newer one is
damaged. A write-protected disk can restore saved files.

Run `make floppy-images` to build the images or `make test-floppy-store`
to exercise both geometries in QEMU. The test uses 639 KiB of
conventional memory and zero extended memory. The driver uses the AT's
floppy controller, IRQ 6, and DMA channel 2 in protected mode. Both
geometries also read a manual page and saved and restored a file in
DOSBox-X with the 80286 CPU and AT floppy controller enabled.
[Intel 82077AA floppy controller datasheet](https://mark-ogden.uk/files/intel/publications/290166-007%2082077AA%20CHMOS%20Single-Chip%20Floppy%20Disk%20Controller-May94.pdf)

## Experimental VGA sector cache

Build and boot the workstation with the optional VGA cache.

```sh
make cf-vga-cache
make run-cf DISK=build/cf-vga-cache.img
```

The kernel tests an unused color-text plane and uses 32 or 64 KiB as a
second-level cache for read-only CF root and source sectors. It also
checks for a Tseng ET4000 and tests whether its 64 KiB banks alias. Two
independent banks provide 128 KiB of cache and four provide 256 KiB. If
all 16 bank and plane combinations on an ET4000 pass the independence
check, `dmesg` reports 1 MiB of video RAM and the cache uses 832 KiB.
The CPU accesses one 64 KiB bank at a time through the VGA aperture.
The cache leaves bank zero of three planes available for text cells and
character fonts. The probe restores the bytes, register values, and bank
selector it checks. The larger cache uses 640 additional bytes of
conventional RAM for tags.
[Tseng ET4000 data book](https://www.bitsavers.org/components/tsengLabs/Tseng_Labs_ET4000_Graphics_Controller_1990.pdf)

`diskctl cache` shows the VGA hit counter and usable capacity. Read a
stock file such as `/usr/share/man/whatis` twice to see the counter change.
At the console, use `diskctl vga off` and `diskctl vga on` to compare
the same workload. Use `diskctl vga 256` to cap a four-bank card at
256 KiB for comparison. `diskctl vga on` restores the detected capacity.
Changing the setting clears the VGA cache entries.
Entering VGA graphics or remounting the source volume discards the cached
entries. The ordinary CF cache serves requests while graphics is active
or if the VGA probe fails. `/tmp` and `/spool` keep their usual storage.

Run `make test-vga-cache` to verify the cache and graphics transitions
in QEMU with and without an ISA VGA adapter. To include the Tseng tests
on an emulated 286, run `make test-vga-cache BSD286_TEST_VGA_DOSBOX=dosbox-x`.
On the DOSBox-X 286 with a 1 MiB ET4000, a second checksum pass over
351,678 bytes across ten source files used 766 ATA sector reads with
256 KiB and 399 with 832 KiB. Both modes returned the same checksums.
The physical 6 MHz IBM AT detected all 1 MiB on its Diamond SpeedSTAR
Plus and used 832 KiB for cache. On the same ten-file workload, a
repeated pass used 985 ATA sector reads and 23.47 seconds with 256 KiB.
With 832 KiB it used 618 reads and 22.78 seconds. Both passes returned
the same checksums and the XTIDE driver reported zero transfer errors.

For a DOS-launched XTIDE workstation, `make dos-cf-xtide-vga-cache`
builds the matching loader and disk image in `build/xtide-vga`.

## Extended RAM sector cache

Build the optional workstation image and run it with 6 MiB in QEMU.

```sh
make cf-ram-cache
make run-cf DISK=build/cf-ram-cache.img CF_RAM=6M
```

The cache reserves 256 KiB by default above the process, assembler, and
executable staging arenas. Choose 64, 128, 256, 512, or 1024 KiB with
`RAM_KIB`, for example `make cf-ram-cache RAM_KIB=1024`. The kernel
enables the cache when the BIOS reports enough extended RAM. It caches
read-only root and source sectors through kernel-only 286 segments.
Caches of 256 KiB and up need one byte of tags per 512-byte sector.
`dmesg` reports activation, `meminfo` reports the reservation, and
`diskctl cache` reports hits and capacity. The same image boots with
1 MiB and reads its files from disk.

Compare consecutive reads of `/usr/src/sys/kern/kernel.asm` with
`diskctl ram off` and `diskctl ram on`. These commands clear the cache.
Use `diskctl io` to measure ATA sectors read between checksums.
On a 6 MiB QEMU guest, a second pass over ten source files totaling
403,792 bytes used 4,067 ATA sector reads with the cache off, 1,430
with 256 KiB, and 828 with 1 MiB. The checksums matched in all cases.
`make test-ram-cache RAM_KIB=1024` checks the low-memory boot, cache
hits, and the contents of writable files at the larger capacity.

For FreeDOS on an XTIDE workstation, run `make dos-cf-xtide-ram-cache`.
Use the same `RAM_KIB` setting to select the capacity.
Copy the matching `286DOS.COM` and `286BSD.IMG` from `build/xtide-ram`
to the card and launch `286DOS.COM` from DOS.

## Check an EMS configuration from DOS

Build `make build/EMSINFO.COM`, copy the program to the DOS disk, and
run it with the board's EMS manager loaded. It reports the manager
version, free and total 16 KiB pages, and the page frame segment when
available. The probe leaves allocations and mappings alone. Its exit
status is 0 for a report, 1 when the manager is absent, and 2 when a
required query fails.

DOSBox-X with the 80286 CPU model and 8 MiB reported LIM EMS 4.0,
444 free pages, and a page frame at `E000:0000`. With EMS disabled,
the same probe reported that the manager was absent.

[LIM EMS 4.0 specification](https://github.com/OpenRakis/Spice86/wiki/LIM-4.0-Specs-%28EMS%29)

### Experimental Lo-tech EMS cache

Run `make dos-cf-xtide-ems-cache` for a workstation loader and image in
`build/xtide-ems`. The default Lo-tech settings are I/O port `0x260` and
page frame `0xe0000`. Match the board's jumpers with `EMS_PORT` and
`EMS_FRAME` when building for another setup. For example, use
`make dos-cf-xtide-ems-cache EMS_PORT=0x268 EMS_FRAME=0xd0000 DISK=build/ems-alt.img`
for a board configured at `0x268` and `D000:0000`. Reserve the full
64 KiB frame away from the VGA and XTIDE ROMs. The XTIDE controller uses
port `0x300`.
[Lo-tech board settings](https://www.lo-tech.co.uk/wiki/2MB-EMS-Board)

The default kernel checks 16 independent EMS pages and uses the first
16 KiB window to cache 256 KiB of read-only root and source sectors.
Use `EMS_KIB=1024` for a 1 MiB cache, or choose a power of two from
16 to 1024 KiB. On a 2 MiB board, `EMS_KIB=1920` uses 120 pages for
cache and leaves eight pages for worker swap. From 256 KiB upward,
the cache keeps two bytes of tags in conventional RAM per KiB of EMS
capacity. Smaller caches use four bytes per KiB. The kernel enables
the cache only if all the requested pages pass the independence check.
`dmesg` reports the board after the check succeeds. Use `diskctl cache`
to see hits and bank switches, and `diskctl ram off` or `diskctl ram on`
to compare the same workload. The kernel continues to use the CF disk
when the probe fails. Running processes use their normal arenas.

Linear extended memory remains the first choice for more active processes.
EMS gives a low-memory machine somewhere to keep cached sectors or idle
workers. The kernel switches the window when it copies those bytes. A
worker's active code and data still have to fit in its protected-mode
segments.

When the kernel also verifies eight additional EMS pages, it gives each
worker slot a page for its stopped or sleeping image. `swapctl` reports
`swap: EMS` and counts page-outs and page-ins. `ps` shows the swapped
state as `W`. The BIOS RAM totals still describe linear memory. Virtual
consoles retain their CF swap backing.

In 86Box 6.0, an IBM AT with a 6 MHz 286, 512 KiB conventional RAM, zero
extended RAM, and the emulated Lo-tech card repeated a checksum of
`/usr/src/sys/kern/kernel.asm`. With EMS disabled it read 661 XTIDE
sectors in 3.19 seconds. With EMS enabled it read 194 sectors in 2.20
seconds, with six bank switches. Both runs returned the same checksum.
[86Box Lo-tech emulation](https://github.com/86Box/86Box/pull/4502)

An emulated worker also survived a stop, swap, and resume cycle on the
same configuration. It kept a local variable, a modified static value,
and its open input file's position. `swapctl` counted one transfer in
each direction and zero CF swap sectors. The same fixture with the EMS
board removed transferred five CF sectors in each direction.
The alternate settings at `0x268` and `D000:0000` also restored the
worker with zero CF swap transfers. With the EMS card removed and the
XTIDE ROM at `D000:0000`, the same loader used CF for both transfers.

The 1,920 KiB option also ran on the emulated 512 KiB AT. A repeated
checksum used 196 XTIDE reads and 2.39 seconds with the cache enabled,
compared with 703 reads and 3.48 seconds with it disabled. A worker
swapped out and back through the reserved pages with zero CF swap
sectors and returned its expected status.

On the same emulated AT, a repeated checksum of ten source files
covering 340,672 bytes took 18.92 seconds with the cache disabled,
14.30 seconds with 256 KiB, and 13.05 seconds with 1 MiB. The runs read
3,024, 819, and 288 CF sectors respectively. All ten checksums matched.
A single 59 KiB source file took about 2.2 seconds with either cache size.
On a later build, the 1 MiB cache used 2 KiB for tags, half the previous
allocation. Both tag layouts read 307 CF sectors for the same ten-file
run. With 256 KiB of cache, the tag allocation fell from 1 KiB to 512 bytes.

With 640 KiB conventional and 6,016 KiB extended RAM, the emulated AT
also accepted the Lo-tech card. The same ten checksums took 18.84 seconds
and 3,024 CF sector reads with the cache disabled. With the 1 MiB EMS
cache they took 13.04 seconds and 288 reads. The extended RAM still held
the process arenas. [86Box IBM AT memory configuration](https://86box.readthedocs.io/en/latest/hardware/machinespecific.html#ibm-at)

On that configuration, a stopped worker took 0.04 seconds to swap out
to EMS and 0.01 seconds to resume, with no CF swap transfers. It kept
its local and static values and the position of an open file.

## Server source index in extended RAM

The optional server cache loads each source index sector when a lookup
first uses it. Repeated source-tree walks and file lookups can reuse
these sectors. In a FreeDOS boot with 8 MiB in QEMU, a repeated source
tree walk took 26 ATA reads with the cache and 133 with the stock
loader. A repeated file checksum took 16 reads with the cache and 22
with the stock loader. File data also loads on demand.

```sh
make dos-cf-source-cache
make test-source-cache FREEDOS_IMG=/path/to/x86BOOT.img
make test-source-catalog FREEDOS_IMG=/path/to/x86BOOT.img
```

With working A20 and at least 3,712 KiB of extended RAM, the optional
source index cache uses a 64 KiB bank above the shell overlay cache.
It covers the first 1,024 records. Later records use the conventional
memory cache.
`top -b` counts the bank as kernel memory. `srcmount` discards the
cached sectors. The standard one-sector lookup works with less RAM or
when a cache fill fails. `make test-source-cache` checks both memory
configurations.

For ATA, copy `286NET.COM` and `286NET.IMG` from `build/dos-src-cache`
to the FreeDOS drive. For XTIDE, run `make dos-cf-xtide-source-cache`
and copy the pair from `build/xtide-src-cache`. Launch `286NET.COM`
from FreeDOS. The cache-enabled COM fits the DOS loader limit. The
companion image carries the stock kernel in its 127-sector CF boot
area and as the target for `make bootstrap`.

A loader-only native build can use `-DCF_SRC_CACHE` with the target
controller and network flags. Use the standard server flags for
`buildworld` and `installworld`.

## Server shell overlays in extended RAM

The current server reserves 192 KiB for shell overlays when A20 works
and the BIOS reports at least 3,648 KiB of extended memory. The kernel
loads each overlay from CF on first use, verifies its checksum, and
keeps the verified bytes for later commands and other shell sessions.
`top -b` includes the reservation in kernel memory. A low-memory server
reads each needed overlay from CF.

With 8 MiB in QEMU, a repeated `cksum /usr/src/ports/extra/httpd.c` and
its surrounding `diskctl io` calls took 23 ATA reads, down from 136.
The same source-tree walk took 116 reads, down from 330. The file
checksum and number of files found matched in both runs.
The physical IBM AT used 23 reads for the same repeated checksum and
counter checks, down from 135 on the previous CF build.

Packing the same overlays into two banks lowered QEMU's kernel memory
total by 64 KiB with 8 MiB installed. At 3,456 KiB of extended memory,
a repeated sequence using the compiler, assembler, and file commands
took 30 ATA reads with the packed cache and 714 with the original
layout, whose cache could not fit. The two-bank build on the IBM AT
reported 2,495 KiB of kernel memory and still took 23 ATA reads for
each of two source checksums, with zero transfer errors.

## Boot and memory layout

The kernel schedules shells and workers in protected mode. The
standalone DOS build gives shells 63 KiB. Workers use 4 KiB in that
build, 6 KiB in the embedded AT CF build, and 7.5 KiB in disk-loaded
builds. Each process has a private local descriptor table. The
disk-loaded server supplies one VGA/COM1 console and three Telnet
slots in conventional memory, or seven Telnet slots when all eight shell
arenas fit in extended memory. The sessions share eight worker slots,
which return to the pool at logout. At boot the loader probes BIOS extended
memory and checks the A20 gate. With sufficient extended memory it moves
process arenas and TCP buffers above 1 MiB. It can also run in conventional
memory. `meminfo` reports the detected memory and arena placement. The
physical address range ends at 16 MiB. The loader uses the documented
286 instruction set.

The disk-loaded kernel assigns 16 KiB variable banks from the extended
memory left after the compact worker arenas. At 2 MiB in QEMU, the
server gives these banks to the console and the first three Telnet
slots. Later shells use their smaller conventional variable tables.
At that memory size, the console can run the unmodified Autoconf 2.13
sample through configure, make, and execution.

When extended memory fits all larger banks after the CF work areas and
caches, each shell gets a 60 KiB bank. Live variables and functions can
use up to 20 KiB. The live table and packed subshell snapshots share
40 KiB, so small snapshots leave room for larger assignments. The last
20 KiB holds the previous state while `getopts` updates the table. The
smaller banks have 4096-byte live tables.

The build assembles the shell separately and packs it with its root file
catalog into the COM or the CF template. When a console or Telnet session
starts, the kernel loads the shell into its arena. The CF build fetches
stock file contents from disk as needed. The disk-loaded shell shares
stock file names with the kernel and packs common prefixes for the
remaining command and directory paths. The kernel unpacks the
worker startup and libc archive into a shared store at boot. The
disk-loaded workstation and server put the root catalog in a separate
segment, leaving room in the 64 KiB runtime store. Each shell
reads its copy of a small file into scratch space when it opens the file.
The disk-loaded shell streams larger stock files through that same space.
Native file descriptors also read stock files in bounded chunks. Stock
files share sectors so small files consume only their own bytes.

## DOS files and CF spool

Disk-loaded kernels mount the primary ATA disk's FAT16 partition
read-only at `/mnt/dos` on startup, including when booting directly from a
separate 286BSD partition. The local console command `mount_msdos`
can retry the mount. The disk-loaded shell displays ASCII
VFAT long names and accepts either case through the long name or 8.3
alias. An invalid or non-ASCII long name falls back to its short alias.
The total path limit is 63 bytes. The embedded shell uses 8.3 names.
Use `ls`, `cd`, `cat`, `head`, `more`, and
`cksum`, `wc`, `grep` or open a file from a native program. These reads follow fragmented FAT
chains and handle files larger than 64 KiB. Copies into a RAM directory are
limited to 511 bytes. The CF test exercises the mount with 1 MiB of emulated RAM.
With the disk-loaded shell, `find /mnt/dos -type f -name '*.TXT'` walks FAT16
directories and matches the displayed names. Use `-type d` for
directories or `-type c` for character devices. The shell accepts quoted
paths and name patterns. In `case` and `find -name`, use `[abc]` for
a set, `[a-z]` for a range, or `[!a-z]` to invert a set or range.
Use `find PATH -mindepth 1 -maxdepth 1` to list immediate children.
The starting path has depth zero, and FAT directory walks stop
descending at the requested maximum depth.

When `find` walks `/usr/src`, it uses a bitmap of stock path hashes to
skip most duplicate checks. It still checks possible matches against
the full path. On DOSBox-X's 80286 model, finding `kernel.asm` took
0.28 seconds, down from 2.07 seconds. The full source listing and its
checksum matched between builds. The same lookup on the 6 MHz IBM AT
took 4.97 seconds, down from 38.80 seconds with the previous CF build.

Extra root banks take sectors from the end of the source area, before
the spool. Optional programs and data such as `banner` and its font
load on demand from the same CF volume that provides `/usr/src`.
The partition image provides a shared `/spool` with 56
disk-backed slots.
Each file can hold up to 65,535 bytes. Native programs can
create, read, overwrite, append, seek, and truncate its files. The shell
can list and remove them. `cat`, `head`, `more`, `cksum`, `wc`, and `grep` stream
their contents. `cksum` accepts several files and continues after a
failed read. Quote paths containing spaces when passing several files.
The disk-loaded server shares four data-cache sectors across its CF root,
writable volumes, and source tree. Native reads, shell streams, FTP,
and HTTP use the cache. On an IBM AT with XTIDE, repeated checksums of
the same 7,423-byte source file used 136 ATA sector reads, down from 180
before the source tree shared the cache.
`diskctl cache` reports hits and misses, with counters that wrap at
65,536. `diskctl io` reports how many 512-byte sectors the driver has
transferred to and from the disk since boot, along with failed ATA
requests. Use it before and after a copy or compile to see how much
actual disk traffic the workload generated.
`diskctl partitions` reads the primary drive's MBR and lists each slot,
its boot flag, partition type code, starting sector, and length in
512-byte sectors. Use this with the drive size in `dmesg` when checking
how much of a CF card is partitioned.
On the AT and disk-loaded shell builds, `cp /mnt/dos/REPORT.TXT /spool/report`
streams the copy directly to CF and `tail` scans spool files backward
from the end. The disk-loaded shell can also take the tail of stock root
and mounted source files, FAT files, and disk-backed pipelines. The guest C
example can copy a DOS file to a new
spool file.

```text
cc -o /tmp/fdcp /usr/src/usr.bin/fdcp/fdcp.c
/tmp/fdcp /mnt/dos/REPORT.TXT /spool/report
```

On the AT and disk-loaded shell builds, `cc -o /spool/prog source.c` saves a program directly
to CF. Run it by pathname, including after reboot. Executables on CF can
hold up to 3,328 bytes of C code with the disk-loaded shell or 2,048 bytes
with the embedded AT shell. Both support up to 512 bytes of literals.
On the disk-loaded shell, `as -b -o /spool/program.com source.s`
streams raw output up to 65,535 bytes into a spool file.
The assembler accepts `-D` flags, numeric `%define` constants, and
conditional source with `%ifdef`, `%ifndef`, `%if`, `%elif`, `%else`,
and `%endif`.
The disk-loaded compiler accepts up to 6,383 bytes after stripping indentation.
Earlier native binaries still run. The loader and binary inspection commands read larger
executables into the compiler's existing workspace. Ordinary buffered
commands accept spool files up to 1528 bytes.
`write` and `append` work with spool paths on all CF builds. On the AT and
disk-loaded shell builds, `>` and `>>` stream to spool files up to the file
size limit. The `ed` and `edit` editors reuse the compiler workspace to
open and save spool files. Their limit is 5,951 bytes with the disk-loaded
shell and 2,815 bytes with the embedded AT shell.
`sh /spool/script.sh` reads a script incrementally, with up to 159 bytes
per command line. The disk-loaded shell also streams scripts from `/mnt/dos`
and the mounted `/usr/src` source volume. On the AT and disk-loaded shell
builds, scripts support
`if COMMAND`, `then`, `else`, and `fi` on separate lines, with up to four nested
conditionals. `$?` reports the previous command's exit status inside a script.
On the disk-loaded shell, use `time cc -o hello hello.c` to time a
compile or `time dmesg | wc -l` to time a pipeline. The shell reports
elapsed time in hundredths of a second on stderr.

File data is written directly to CF. Each group of seven files commits name
and length updates to its own pair of checksummed directory sectors.
`mv` renames spool files in place. The disk-loaded kernel can replace a file
in another directory group using a three-sector redo journal. Boot the
matching kernel to recover an interrupted replacement before editing the
image offline. Embedded shells require both files
to share a directory group for replacement.
`df` reports occupied and available file slots on `/spool`.
Use a fresh image with the matching kernel for the 64 KiB extent layout.
A 5,120-sector partition supports one group of seven files.

Build a new image with `CF_DIRS=1` to enable subdirectories in `/spool`.
Directories use one slot each. The shell supports `mkdir`, `cd`, `ls`,
`find`, `rmdir` for empty directories, and `mv` of a directory to a new name.
Use `cfspool` with a relative path such as `notes/today.txt` to transfer
a file in a subdirectory.
The default source-bearing image uses a 7.75 MiB partition, or an 8.75 MiB
whole disk with `make cf-boot`.
The release's host sources carry the IA-16 Z-machine port for rebuilding
outside the compact embedded-shell image.
Build with `CF_WIDE=1` for 112 slots with subdirectories. Wide disk-loaded
images use an 11.75 MiB partition, or a 12.75 MiB whole disk with
`make cf-boot`. Wide embedded builds use a 9.125 MiB partition. The
space after the spool groups holds mounted source files.

With the guest stopped, `cfspool` can list, import, and export files in a
raw partition or whole-disk image. Import uses a new spool name and export
creates a new host file.

```sh
node tools/cfspool.mjs put build/cf-boot.img hello.c hello.c
node tools/cfspool.mjs ls build/cf-boot.img
node tools/cfspool.mjs get build/cf-boot.img 'result file.txt' './result file.txt'
```

Run `node tools/cfspool.mjs check build/286NET.IMG` before copying an
image to CF. The read-only check verifies the embedded kernel checksum
and validates the writable directory records and their parent paths.
From 286BSD, run `fsck_cf -n /mnt/dos/286NET.IMG` on an inactive wide
image to check the embedded kernel, both directory banks in each group,
and the parent paths selected from the newest valid banks.

The CF build also restores the latest valid snapshot of `/tmp`, `/root`,
and `/home` at boot. In conventional memory it needs about 26 KiB to
stage a snapshot. The standalone CF loader reserves space below the
kernel as a fallback if there is no room above the live arenas.
Every 30 seconds it saves pending changes. `sync` flushes them immediately,
and `diskctl off` flushes them before disabling snapshots. `mount` and
`diskctl` show the current backing. If every snapshot is corrupt, the
shell starts with a RAM-only `/tmp` and home directories.
`halt` and `reboot` flush the mounted snapshots before stopping or resetting.
On boot the root console runs `/root/rc` once if the restored home contains
that file. Save it with `sync` to use it on the next boot.

The embedded AT and network CF builds reserve 278 KiB and 253 KiB for
process arenas. Disk-loaded CF builds reserve 285 KiB, or 158 KiB with
console swap. All CF builds have four worker banks shared by eight worker
slots. Swap writes only sectors
that differ from the shared worker startup image, including any changed
code, data, and stack. Reloading starts with the startup image and restores
the changed sectors in a single ATA transfer.

A worker started from `/spool` or the read-only CF catalog can reload clean
code sectors from its executable during swap-in. The disk-loaded shell
build can omit up to seven sectors, and the embedded AT build can omit up
to four for spool executables. The kernel compares the resident bytes
before omitting a sector and verifies the executable checksum before
resume. Both sources use the same 4 KiB staging cache. The kernel pins a
spool file against writes while the worker uses it, even if its original
name is removed.

In QEMU with 1 MiB, the test program used 11 swap sectors when launched
from the shell's memory and four when launched from the CF catalog by
pathname or `execl`. `swapctl` counts transfers to and from the swap extent.
