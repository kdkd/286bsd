# 286BSD backlog

## Release and installation

- The README covers hardware requirements, image selection,
  installation, included programs, and a first session. The command
  reference retains the build details. Update the README alongside
  changes to floppy storage, the writable disk layout, and NE2000 IRQ
  support.
- Publish the floppy and FreeDOS boot options in the same GitHub release.
  The full local archive includes 1.2 MB and 1.44 MB floppy images with
  a read-only base and writable snapshots for `/tmp` and account homes.
  Verify those images on physical floppy hardware when a drive is available.
  Support optional extended or VGA memory for `/tmp`.
  The FreeDOS launcher and companion files for CF or hard disks provide
  the larger tool set.
- Keep enough of the root filesystem in the loader to boot and recover.
  Move optional commands and most writable data to an on-disk `/usr`.
  Mount it from `/etc/fstab`, add its commands to the guest's default
  PATH, and enter single-user mode if a required mount fails. Keep
  `/bin` and `/sbin` sufficient for boot and recovery. Retire `/spool`
  as the normal location for user files and installed tools.
  Split-shell CF builds mount writable files under `/usr` and check
  that the volume is available before enabling network services.
  Bundled executables load on demand from `/usr/bin`. The native
  `bsd.prog.mk` rules install custom programs into writable
  `/usr/local/bin` and their pages into `/usr/man`. Some distribution
  build scripts still use `/spool` to stage the same writable files.
- The DOS partition mounts at `/mnt/dos`. Add mount points for more disks
  and floppies as drivers are available. Leave cd9660 for later hardware
  testing.
- The CF server rebuilds its base system with `buildworld` and stages
  the result with `installworld`. `286BOOT INSTALL` completes the update
  from FreeDOS and preserves the previous pair. The rebuilt pair booted
  in QEMU and served HTTP. The optional raw CF image installs into a
  second boot slot while preserving the original system and writable
  files. Make `/usr/src` optional independently of bundled commands.
  [Build and install the server](server-rebuild.md)
- Check the native workstation kernel size during `test-dos-spoolpack`.
  The test with a 1,206-record source catalog stopped while assembling
  the workstation kernel, before it reached the repacker.

## Console, server, and workstation polish

1. Expand `dmesg` with more hardware detected at boot, including
   hardware for which a driver is still pending. The split-shell CF
   build reports the serial port, BIOS equipment counts for floppy,
   serial and parallel devices, the BIOS x87 flag, and the primary ATA
   or XTIDE controller and disk. When it uses extended RAM for process
   arenas, it reports how the loader opened the A20 gate.
2. Make `w` show when a session is idle at the shell prompt. Show the
   foreground command while it runs. The split-shell CF build also shows
   UTC login time and the Telnet peer's numeric address.
3. Mirror the system console on VGA and the serial terminal, with input
   accepted from both the keyboard and the serial port. Mixed input and
   mirrored output work in QEMU. Verify mixed input on the physical AT.
4. Add a CGI-style interface to the HTTP server and an example that
   reports detected hardware and available and used resources. The
   optional native `httpd` runs `atinfo` for `/cgi-bin/status`, returning
   the boot hardware report, live memory totals and current `/spool` usage.
5. Bring `df` headings and columns closer to modern BSD output and show
   the root filesystem and `/mnt/dos` when mounted. Implemented in the
   split-shell CF build.
6. Run `rc.local` once at boot on split-shell CF builds. The server
   requests a DHCP lease on `ne0`, then runs `ntpdate` when installed.
   QEMU verified the startup order and the site opt-out. The IBM AT
   obtained a DHCP lease and set its clock from the NTP pool at boot.
7. The CF image documents the initial QEMU address, DHCP behavior, and
   how to override the settings in `/root/rc.conf`.
8. Align the columns in `ls -l` so filenames start at a consistent
   position across the listing. Implemented in the split-shell CF build.
9. Make a bare `export` list the exported environment variables.
   Implemented for the floppy and CF shells.
10. Make `help` list useful commands as promised by the login message.
    Both shells list useful commands. The CF help and home README files
    now point to games, the compiler, and a sample project.
11. Add timed demos of tasks that are trivial on a modern machine.
    The disk-loaded shell can time a compile or pipeline with `time`.
    `time sha256 -t` measures a 64 KiB hash workload without disk I/O.
    `npxbench` compares x87 and software square roots. The hardware and
    software runs produced the same checksum on an IBM AT with an
    80287-compatible coprocessor. The optional OpenSSL AES benchmark
    runs on the AT and modern hosts. Full `openssl speed` and an SSH
    client remain ports to investigate.
    [AES benchmark measurements](at-demo.md#measurements-on-the-ibm-at)
12. Extend the familiar CLI tools. The optional Ash images include
    FreeBSD's Easy Editor (`ee`). Investigate nano or Pico, JOE, and
    rsync. The HTTP `fetch` client follows 301, 302, 303, 307 and 308
    redirects, including relative paths, queries, and authorities. It
    handles HTTP/1.1 chunked downloads and preserves named files after
    an incomplete transfer. Both paths ran on the IBM AT.
    In QEMU it also skips informational responses, accepts an empty
    204 response, and reports the status code for HTTP errors.
    [HTTP Location](https://www.rfc-editor.org/rfc/rfc9110.html#section-10.2.2)
    [HTTP message body length](https://www.rfc-editor.org/rfc/rfc9112.html#section-6.3)
13. Show a compact Fastfetch-style summary at login, with the host,
    kernel, CPU, memory, disk, shell, and terminal information available
    on the 286. The disk-loaded shell shows the summary on serial, VGA,
    and Telnet logins. Run `meminfo -s` to see it again.
14. Give a new login ready-to-run examples, games, sample sources, and
    a small website to edit and serve. The packaged server includes an
    editable page at `/usr/www/index.html`. The IBM AT served the page
    over its NE2000 and a guest built the home-directory C example.
15. Measure polling costs on NE2000 and evaluate interrupt-driven receive
    on the IBM AT. In a six-second QEMU test including startup, an IRQ
    prototype cut NIC ring reads from 593 to 10. The first physical IRQ
    10 run hit a kernel trap. A second run served three concurrent Telnet
    clients and completed its serial checks, then became unreachable.
    With IRQs masked, checking NIC status first cut idle receive-ring
    reads from 589 to 76 in QEMU. Both builds completed the same 12
    HTTP requests. An immediate receive prototype with polling fallback
    cut median ICMP round-trip time from 4.77 ms to 0.18 ms in QEMU.
    The IBM AT answered 120 pings, served HTTP, and handled six rounds
    of three concurrent Telnet sessions before the network and serial
    console stopped responding. Keep polling as the default and capture
    the serial console continuously during the next IRQ trial.
    A later QEMU prototype deferred ring access to the PIT. It reduced
    idle NIC status reads from 664 to 152 across boot and a five-second
    idle interval. Both drivers took about 1.2 seconds to serve the same 24
    HTTP requests. The prototype served all 24 requests with a mismatched
    IRQ in 5.66 seconds using timer fallback.
    In a 6 MHz IBM AT in 86Box, the polling build and the deferred prototype
    each downloaded four 24 KiB files with matching checksums. With the
    NE2000 at `0x320`, transfers averaged 4.06 seconds with polling, 4.49
    with IRQ 10, and 7.42 with the misconfigured IRQ 11. The IRQ 10 run
    counted 205 receive interrupts during the transfers. The fallback run
    counted zero. The physical AT continues to use polling.
16. The packaged `guesthttpd` runs programs and `m4` scripts from
    `/home/guest/public_html/cgi-bin` under the guest account. A small
    native launcher adds optional Lua 1.0 scripts at the same path.
    QEMU verified request parameters, HEAD responses, and recovery after
    a script exceeded its instruction budget. The IBM AT compiled the
    launcher over Telnet and served the page over Ethernet.
    [Guest CGI](dos-cf.md#guest-cgi-programs)
17. The [browser console](../web-console/README.md) relays a guest session
    over HTTP and includes a deployment example for HTTPS. Guest login,
    command input, and reconnect work in Chromium against QEMU. A local
    Chromium session reached the physical AT and read its 80287 boot
    message. Verify the public HTTPS deployment when it is set up.
18. Make Ctrl-C interrupt the entire foreground command. The CF shell
    now checks for Ctrl-C while reading scripts, during assembler passes,
    while preprocessing and compiling C, and before each make recipe.
    In QEMU, the VGA keyboard and serial
    console interrupted `make buildworld` and returned status 130.
    Ctrl-C also stopped an assembler pass over Telnet while a second
    guest stayed connected.
    Foreground Ctrl-C cancels the native worker and its attached child
    processes. The split FreeDOS server test covers two levels of descendants.
    Extend interruption to other long-running built-ins and verify it
    on physical hardware while another session is active.
    Ctrl-T reports the resident build command, process state, and CPU
    time in QEMU. Add terminal mode controls and delivery of `SIGINFO`
    to program handlers. Extend Ctrl-Z to stop
    a whole foreground job and let `jobs`, `bg`, and `fg` manage it across
    pipelines and nested commands where the process model permits.

## Ports and build infrastructure

- Prioritize CLI programs that work over Telnet. Try small FreeBSD games
  that can run with plain text input and output, and keep adding familiar
  workstation and server commands.
- Build simple current C software and more FreeBSD 2.2.x base tools on
  the target. Put the historical tool sources under `/usr/src` and add
  the compiler, make, and Autoconf features their stock builds need.
  The optional SubC compiler runs in the guest and passes 8086 assembly
  to the native `as`. It built programs with structures and larger text
  sections in QEMU. [SubC port](../ports/subc/README.md)
- Extend the GCC IA-16 Z-machine interpreter with more version 3
  instructions. It saves and restores compressed and uncompressed
  Quetzal files on CF. The optional interpreter plays the
  opening rooms of the archived Zork I story from `/mnt/dos`. `LOOK`, opening the
  mailbox, reading the leaflet, inventory, and movement passed in QEMU
  and on the DOSBox-X 80286 CPU model. The physical IBM AT opened the
  mailbox, took the leaflet, and displayed it in the inventory. A QEMU
  session reached the first troll encounter and raised its score to 35.
  Restart cleared the player's inventory. Restoring a Quetzal save
  brought it back on the DOSBox-X
  80286 model. Microsoft published the Zork I source under the MIT License.
  [Historical Source](https://github.com/historicalsource)
  [Zork I license](https://github.com/historicalsource/zork1/blob/master/LICENSE)
- Try small existing ports with the verified GCC IA-16 startup and
  file descriptor calls. Extend libc coverage and increase executable
  capacity as needed. [Cross-build instructions](rebuilding.md#cross-compile-with-gcc-ia-16)
- Extend historical BSD `sh` compatibility and investigate ports of stock
  `sh` and Bash as process and script support grows. The CF shell can
  source files from the prompt and from scripts with `. FILE`. Starting
  `sh FILE`, `sh -c`, `sh -s`, or an executable script passes exported
  variables and keeps the caller's shell state.
  `make cf-ash` supplies an executable `/bin/sh` for `system` and
  `popen` from C programs. Expose the resident shell through native
  `exec` for smaller installations.
- An unmodified configure script generated by GNU Autoconf 2.13 for a
  small C program runs on 286BSD with 2 MiB in QEMU and on the DOSBox-X 80286
  model. It identifies the bundled cc as a native compiler, updates
  `config.cache`, and uses its generated `config.status` to write a
  Makefile. The guest then builds and runs the sample using native
  `make` and `cc`. The cache writer uses a multiline case stage, and
  `config.status` uses a long `sed` argument and a parenthesized `eval`
  stage. The sample Makefile expands `@CC@` and `@DEFS@`, and native
  `cc` receives a compiler definition from `AC_DEFINE`. The CF shell saves
  execute permissions set by `chmod +x`. Signal traps beyond `EXIT`
  still need work.
  The packaged CF images include the project under
  `/usr/src/examples/autoconf`. `AC_CANONICAL_HOST` records the i286 host
  type in its Makefile. The generated script runs both host helpers
  through ordinary command substitution. `AC_CHECK_HEADERS` finds the
  two base headers and reports an absent optional header.
  `AC_CHECK_SIZEOF` runs test programs and measures both `int` and
  `char *` at two bytes. `AC_PROG_INSTALL` finds the BSD-style install
  command. The example's README shows how to build and stage the
  executable with `DESTDIR` in writable storage.
  [GNU Autoconf archive](https://ftp.gnu.org/gnu/autoconf/)
  On the optional Ash toolchain image, the same script creates its Makefile
  with the standalone SubC driver and split-text BSD `sed`. The native build
  prints the configured value 286 and reports two bytes for `int` and
  `char *`. The test sets `CPP` explicitly to `/usr/bin/cc -E`.
- The shell reads an unmodified 125,194-byte GNU Autoconf 2.73 script
  from DOS CF in QEMU. It passes the initial case dispatch and runs the
  checks for open standard descriptors and an unset path separator.
  It also reads the multiline group used to choose a path separator.
  Two long, quoted setup assignments and a multiline list of assignments
  now run. The shell evaluates the 709-byte probe and searches the
  candidate directories with nested loops. The extracted required-shell
  probe passes function calls, argument restoration, and the nested
  substitution `blah=$(echo $(echo blah))`. The complete generated
  script reads the 921-byte `as_fn_mkdir_p` body and defines functions in
  case arms. It captures the multiline backtick substitution for
  `as_me` and reports distinct values for consecutive `LINENO` lines.
  It runs the multiline `LINENO` test and skips its fallback brace
  group. The packaged `expr` accepts anchored basic regular expressions
  and extracts the value of `--srcdir=DIR` for the generated script.
  The `case` selector also preserves whitespace from unquoted expansions,
  so the script can process its saved command line with that option.
  Its multiline source-directory probe captures `pwd` inside a subshell
  and leaves the caller's directory intact.
  With 8 MiB in QEMU, the extended variable table holds the
  option defaults while `configure --help` parses its arguments.
  The directory-option validation loop reads all 22 names from a
  continued `for` header. A longer literal header also ran through its
  last word on the DOSBox-X 80286 model. The unmodified `configure --help`
  prints its help and exits with status zero, with diagnostics from
  earlier shell probes. A normal configure run writes the platform and
  core test headings to `config.log` through a redirected brace group.
  The platform here-document writes embedded backticks as text.
  A here-document line can expand to 3,967 bytes and spill to CF. A
  1,268-byte expansion matched the host checksum on a 639 KiB guest.
  The shell can capture output from a parenthesized group that feeds a pipe.
  Autoconf 2.73 uses that form for its `hostname` probe, with the group's
  diagnostics redirected to `/dev/null`.
  A 20 KiB variable table and 2,047-byte function bodies let it define
  `ac_cache_dump`, `ac_dump_debugging_info`, and `ac_exit_trap` and store
  the C23 globals. The table shares its existing extended-memory bank
  with packed subshell snapshots and `getopts` rollback storage.
  A joined assignment can read 2,751 bytes of source. Simple parameter
  expansions read the variable bank directly, with up to 5,887 bytes
  available when the input fits above the expansion workspace. A
  4,949-byte value matched the host byte for byte when written through
  a here-document. The current Autoconf run reads the 2,424-byte C99
  declarations and reaches the 20 KiB variable table limit. It returns
  to the same console session and produces no Makefile.
  The optional `make cf-ash-toolchain` image has a separate path through
  the same generated script. In an 8 MiB QEMU guest, Ash and the native
  SubC driver pass the compiler, executable suffix, native execution,
  and object suffix checks. The C99 probes fill `config.log` to the
  writable filesystem's 65,535-byte file limit. Ash then runs out of
  heap during the C89 probe, before creating a Makefile.
- Evaluate rsync and a small OpenSSL build after the toolchain can link
  larger programs. Measure cryptography and transfers on a physical 286.
- Test DOS memory reclamation on physical AT systems with resident
  drivers and small DOS program blocks.
- Revisit Poudriere and remote package builders once the workstation and
  native build environment have the required tools.

## Performance, processes, and hardware demos

1. The split-shell CF build aligns the process rows with their headings
   and reports user, system, and idle CPU percentages. The memory
   summary shows resident processes, free worker banks, kernel memory,
   reservations, and unmanaged memory.
2. `vmstat -i` reports the PIT interrupt, vector, cumulative deliveries,
   and nominal clock rate on split-shell CF builds. `vmstat -s` reports
   32-bit system and ATA counters. Add rows for any
   additional interrupt-driven devices as their drivers become available.
3. Split-shell CF terminals share eight worker slots. The kernel returns
   a session's worker slots to the pool at logout. The server can accept
   three Telnet sessions in conventional memory or seven when the larger
   set of arenas fits in extended memory. Seven logins and terminal reuse
   after logout passed on the physical IBM AT.
4. Extend CF-backed swapping where it helps memory pressure, including
   whole-process swapping where needed. The CF build already swaps
   workers and can reload clean code from their executables. On the
   physical IBM AT, `top` and `ps` showed a stopped worker as swapped.
   It resumed with its file offset intact after a four-sector round trip.
   Load more optional commands, libraries, and data from disk on demand
   and release their memory when they finish.
5. The default `/etc/rc.local` starts `syslogd` on packaged server images
   and starts `cron` when `/root/crontab` exists. Both can sleep while
   idle and share the worker pool. Sites can override the default
   startup with `/root/rc.local`.
6. `sievebench` runs the same integer sieve on 286BSD and modern Unix
   machines. The Dhrystone 2.1 port adds a separately timed integer
   benchmark for GCC IA-16 and modern Unix. Both ran on the 6 MHz IBM AT.
   [IBM AT measurements](at-demo.md#measurements-on-the-ibm-at)
7. `pmcheck` demonstrates a native worker fault. It checks protected
   mode and privilege level 3, then attempts `CLI`. The worker exits
   with status 126, leaving its shell and other sessions usable.
8. Split-shell CF kernels estimate the 286 clock at boot and report
   it in `dmesg` and `sysctl hw.clockrate`. Both reported 6 MHz on the
   physical 6 MHz IBM AT. Check another model when hardware is available.
9. Prepare a repeatable physical AT demo. Show the machine booting from
   CF with VGA and serial output, let a second person log in over
   Telnet, and run a workload while showing the machine's hardware
   report and timing. The [IBM AT demo](at-demo.md) has the commands.
10. The physical AT's Diamond SpeedSTAR Plus passed the expanded probe
    for 1 MiB of video RAM, making 832 KiB available for read-only CF
    caching. On a repeated pass over ten source files, XTIDE reads
    dropped from 985 to 618 and elapsed time from 23.47 to 22.78 seconds
    compared with the 256 KiB cache.
    [VGA cache testing](cf-storage.md#experimental-vga-sector-cache)
11. The server keeps verified shell overlays in extended RAM.
    The repeated checksum and disk-counter commands took 23 ATA reads
    on the IBM AT, down from 135 on the previous build. The optional
    Lo-tech EMS backend uses a kernel-owned window for 256 KiB of
    read-only CF data. In an emulated IBM AT it reduced a repeated
    source checksum from 661 XTIDE sectors to 194 with six bank
    switches. The optional image also swaps stopped workers through
    eight additional EMS pages and falls back to CF without the card.
    The 2 MiB configuration used 1,920 KiB for cache and the remaining
    128 KiB for swap on an emulated AT with 512 KiB of conventional RAM.
    Compare bus timing on physical hardware when a board is available.
    [Server overlay cache](cf-storage.md#server-shell-overlays-in-extended-ram)
    [DOS EMS probe](cf-storage.md#check-an-ems-configuration-from-dos)
    [Lo-tech EMS cache](cf-storage.md#experimental-lo-tech-ems-cache)
