# Hunt the Wumpus on 286BSD

The FreeBSD 2.2.8 game runs on a split CF system with extended memory.
It works over a serial console or Telnet. Type `y` at the instructions
prompt, use `m` to move or `s` to shoot, and type `q` to quit.

Build with GCC IA-16. The DOSBox-X compiler wrapper also works on a Mac.
[GCC IA-16 instructions](../../docs/ia16.md)

```sh
make ia16-wump
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/wump.img
node tools/cfspool.mjs put build/wump.img wump build/ia16-wump/wump
node tools/cfspool.mjs put build/wump.img wump.info vendor/freebsd-2.2.8/games/wump/wump.info
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=8M DISK=build/wump.img
```

Run `/usr/wump`. On an installed system the game also reads the
instructions from `/usr/share/games/wump.info`. For a man page, use the
shipped `wump.6` from the historical source directory.

`make test-ia16-wump` checks instructions, a move, and cave size
options in QEMU. The port uses unbuffered standard output and reads
terminal line endings directly. Its cave storage is allocated from
the extended memory worker arena.
[FreeBSD 2.2.8 wump sources](https://cgit.freebsd.org/src/tree/games/wump?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
