# 286BSD backlog

## Console, server, and workstation polish

1. Expand `dmesg` with more hardware detected at boot, including
   hardware for which a driver is still pending. The split-shell CF
   build reports the serial port, BIOS x87 flag, and primary ATA or
   XTIDE controller and disk.
2. Make `w` show when a session is idle at the shell prompt. Show the
   current foreground command while it is running. Implemented in
   the split-shell CF build.
3. Mirror the system console on VGA and the serial terminal, with input
   accepted from both the keyboard and the serial port. Mixed input and
   mirrored output work in QEMU. Verify mixed input on the physical AT.
4. Add a CGI-style interface to the HTTP server and an example that
   reports detected hardware and available and used resources. The
   optional native `httpd` runs `atinfo` for `/cgi-bin/status`, returning
   the boot hardware report and current `/spool` usage.
5. Bring `df` headings and columns closer to modern BSD output and show
   the root filesystem and `/dos` when mounted. Implemented in the
   split-shell CF build.
6. Run `rc.local` once at boot on split-shell CF builds. The server
   includes `ntpdate` for one-shot clock updates, including from
   `/root/rc.local` after network setup.
7. Clarify the `ne0` settings in `rc.conf`. Explain when DHCP supplies
   the active address and when the configured static address applies.
   Documented in the CF image.
8. Align the columns in `ls -l` so filenames start at a consistent
   position across the listing. Implemented in the split-shell CF build.
9. Make a bare `export` list the exported environment variables.
   Implemented for the floppy and CF shells.
10. Make `help` list useful commands as promised by the login message.
    Implemented for the floppy and CF shells.
11. Add timed demos of tasks that are trivial on a modern machine.
    The disk-loaded shell can time a compile or pipeline with `time`.
    `time sha256 -t` measures a 64 KiB hash workload without disk I/O.
    `npxbench` compares x87 and software square roots. The hardware and
    software runs produced the same checksum on an IBM AT with an
    80287-compatible coprocessor. Investigate enough of OpenSSL to run
    `openssl speed` and demonstrate an SSH client.
12. Extend the familiar CLI tools. Investigate nano or Pico, JOE,
    rsync, and BSD `fetch`, Wget, or curl.
13. Show a compact Fastfetch-style summary at login, with the host,
    kernel, CPU, memory, disk, shell, and terminal information available
    on the 286. The disk-loaded shell shows the summary on serial, VGA,
    and Telnet logins. Run `meminfo -s` to see it again.

## Ports and build infrastructure

- Prioritize CLI programs that work over Telnet. Try small FreeBSD games
  that can run with plain text input and output, and keep adding familiar
  workstation and server commands.
- Extend the Z-machine interpreter's support for version 3 stories that
  read from CF and save progress. Check each story's distribution terms
  before adding it. Microsoft published the Zork I source under the MIT
  License. [Historical Source](https://github.com/historicalsource)
  [Zork I license](https://github.com/historicalsource/zork1/blob/master/LICENSE)
- Try small existing ports with the verified GCC IA-16 startup and
  file descriptor calls. Extend libc coverage and increase executable
  capacity as needed. [Cross-build instructions](rebuilding.md#cross-compile-with-gcc-ia-16)
- Extend historical BSD `sh` compatibility and investigate ports of stock
  `sh` and Bash as process and script support grows. The CF shell can
  source files from the prompt and from scripts with `. FILE`.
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
   three Telnet sessions in conventional memory or five when the larger
   set of arenas fits in extended memory. Verify this on the real AT.
4. Extend CF-backed swapping where it helps memory pressure, including
   whole-process swapping where needed. The CF build already swaps
   workers and can reload clean code from their executables. Check that
   `top` and `ps` distinguish swapped processes from resident sleepers
   during normal server workloads.
5. The default `/etc/rc.local` starts `syslogd` on packaged server images
   and starts `cron` when `/root/crontab` exists. Both can sleep while
   idle and share the worker pool. Sites can override the default
   startup with `/root/rc.local`.
6. `sievebench` runs the same integer sieve on 286BSD and modern Unix
   machines. Record the compiler options, pass count, checksum, and
   elapsed time. Revisit stock FreeBSD Ports benchmarks as the native
   compiler gains support for more C programs.
7. `pmcheck` demonstrates a native worker fault. It checks protected
   mode and privilege level 3, then attempts `CLI`. The worker exits
   with status 126, leaving its shell and other sessions usable.
8. Split-shell CF kernels estimate the 286 clock at boot and report
   it in `dmesg` and `sysctl hw.clockrate`. Check the estimate against
   the physical AT's clock and another 286 if one is available.
9. Prepare a repeatable physical AT demo. Show the machine booting from
   CF with VGA and serial output, let a second person log in over
   Telnet, and run a workload while showing the machine's hardware
   report and timing. The [IBM AT demo](at-demo.md) has the commands.
