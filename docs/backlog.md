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
- Try a GCC IA-16 cross-build against the 286BSD worker ABI and C library.
  Use the result to test larger ports and inform the native toolchain.
  [GCC IA-16](https://github.com/tkchia/gcc-ia16)
- Extend historical BSD `sh` compatibility and investigate ports of stock
  `sh` and Bash as process and script support grows. The CF shell can
  source files from the prompt and from scripts with `. FILE`.
- Evaluate rsync and a small OpenSSL build after the toolchain can link
  larger programs. Measure cryptography and transfers on a physical 286.
- Test DOS memory reclamation on physical AT systems with resident
  drivers and small DOS program blocks.
- Revisit Poudriere and remote package builders once the workstation and
  native build environment have the required tools.
