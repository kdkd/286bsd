# FreeBSD units on 286BSD

Adrian Mariano's `units` from FreeBSD 2.2.8 converts between 501 units
and 41 prefixes. It accepts compound units and shows both the conversion
factor and its reciprocal. The port uses software double precision, so
an 80287 is optional. Use a split CF system with at least 4 MiB of RAM.

Build with GCC IA-16. On a Mac, the DOSBox-X compiler wrapper can build
the same target. [GCC IA-16 instructions](../../docs/ia16.md)

```sh
make ia16-units
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/units.img
node tools/cfspool.mjs put build/units.img units build/ia16-units/units
node tools/cfspool.mjs put build/units.img units.lib build/ia16-units/units.lib
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=8M DISK=build/units.img
```

From the guest, convert 60 miles per hour to kilometers per hour.

```text
/usr/units -f /usr/units.lib '60 miles/hour' 'km/hour'
        * 96.56064
        / 0.010356187
```

Omit the two expressions for interactive conversion. The port accepts
an alternate units file of up to 12 KiB with `-f`. The default pathname is
`/usr/share/misc/units.lib`. The original database and manual are
included alongside the FreeBSD source.
[FreeBSD 2.2.8 units sources](https://cgit.freebsd.org/src/tree/usr.bin/units?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
