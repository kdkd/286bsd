# FreeBSD imports

The bundled `true` and `false` are translations of FreeBSD 2.2.8
utilities. The guest C compiler can also compile their original source,
the original `yes.c` with its K&R-style parameters, and `bin/sync/sync.c`.
`basename` and `dirname` follow the original lexical algorithms.
`cksum` uses the imported CRC table, and `/etc/services` and
`/etc/protocols` include selected entries from the historical files.
The `uniq` group selection follows the original `show()` routine.
The guest-buildable `rot13` adapts the fixed-rotation path of Berkeley
`caesar`. The packaged `caesar` adds the frequency guess with fixed-point
arithmetic. The AT reset follows the keyboard-controller path of
FreeBSD's `cpu_reset()`.
The packaged `bcd` retains the original 48-column card layout and
punch patterns from FreeBSD 2.2.8.
The `strlen` and `strcmp` routines follow the original FreeBSD pointer walks.
The unmodified source and the notices are in `vendor/freebsd-2.2.8`.
To regenerate the imports and reference pages with `mandoc`, run
`make import-base FREEBSD_SRC=../freebsd-src-official`.
