# FreeBSD 2.2.8 logger on 286BSD

Build the original FreeBSD `logger` with GCC IA-16 and the matching
disk-loaded shell image. The example uses 4 MiB of RAM for the
extended program arena.

```sh
make ia16-logger
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/logger.img
node tools/cfspool.mjs put build/logger.img logger build/ia16-logger/logger
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/logger.img
```

Use `/usr/logger` to invoke the port and `tail /var/log/messages` to
read its records. The port supports priorities, process IDs, and input
from a file or pipe.

```sh
/usr/logger -i -s -p local4.notice -t backup snapshot complete
echo ready | /usr/logger -p daemon.info
```

The original source and manual are in `vendor/freebsd-2.2.8/usr.bin/logger`.
This product includes software developed by the University of California,
Berkeley and its contributors.
