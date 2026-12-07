# 286BSD backlog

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
  `sh` and Bash as process and script support grows.
- Evaluate rsync and a small OpenSSL build after the toolchain can link
  larger programs. Measure cryptography and transfers on a physical 286.
- Test DOS memory reclamation on physical AT systems with resident
  drivers and small DOS program blocks.
- Revisit Poudriere and remote package builders once the workstation and
  native build environment have the required tools.
