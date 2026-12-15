# FreeBSD ee on 286BSD

Hugh Mahon's easy editor from FreeBSD 2.2.8 runs on a split CF system
with extended RAM. Use an ANSI terminal and allow 8 MiB for a QEMU
guest. The editor supports the original Escape menus, cursor keys,
search, formatting, and file editing. Saves replace the file after
the new contents have been written and preserve execute permission.

The optional `make cf-ash` and `make cf-ash-server` images install `ee`
in `/usr/bin` and include `man ee`.

Build with GCC IA-16. The DOSBox-X compiler wrapper also works on a Mac.
[GCC IA-16 instructions](../../docs/ia16.md)

```sh
make ia16-ee
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/ee.img
node tools/cfspool.mjs put build/ee.img ee build/ia16-ee/ee
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=8M DISK=build/ee.img
```

Run `/usr/ee /usr/notes` and type a few lines. Press Escape, choose
`a` to leave, then `a` to save. Run `cat /usr/notes` from the shell.
`make test-ia16-ee` checks editing and saving in QEMU.

The port uses a compact ANSI terminal library. Startup reads `.init.ee`,
and the command prompt accepts `help`, `read`, `write`, `exit`, and the
editor's other editing commands. The FreeBSD source, manual, and
Artistic License are included with the port.
[FreeBSD 2.2.8 ee sources](https://cgit.freebsd.org/src/tree/usr.bin/ee?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
