# mininasm

This standalone assembler accepts a subset of NASM syntax and writes
flat 8086, 80186, and 80286 binaries. The port uses the split instruction
and data executable format on 286BSD.

```sh
make ia16-mininasm
make test-ia16-mininasm
```

Copy `build/ia16-mininasm/mininasm` onto a split CF server. To assemble
a source file with NASM-style instruction size optimization, run

```sh
mininasm -O999 -f bin -o output.bin input.s
```

The test assembles a forward branch, a 286 instruction, and a 6 KiB
included data block on 286BSD, then compares the result with host NASM.

The vendored source comes from commit
`5141e2c585df9ceccedce4246ff51e3f9f4cab09`. The BSD two-clause
license is in the vendor directory.
[Upstream source](https://github.com/pts/mininasm/tree/5141e2c585df9ceccedce4246ff51e3f9f4cab09)
