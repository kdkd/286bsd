import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';

const [disk] = process.argv.slice(2);
assert.ok(disk, 'Pass a CF image with SubC and subcc installed');
const compilerFixture = join(dirname(disk), 'options.c');
writeFileSync(compilerFixture, String.raw`#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int check_reset(void)
{
    char *args[4];

    args[0] = "options";
    args[1] = "-ab";
    args[2] = "-";
    args[3] = NULL;
    optind = 0;
    if (getopt(3, args, "ab-") != 'a' || optind != 1) return 1;
    optreset = 1;
    if (getopt(3, args, "ab-") != 'a' || optind != 1) return 2;
    if (getopt(3, args, "ab-") != 'b' || optind != 2) return 3;
    if (getopt(3, args, "ab") != -1 || optind != 2) return 4;
    if (getopt(3, args, "ab-") != '-' || optind != 3) return 5;
    return 0;
}

int main(int argc, char **argv)
{
    int option;
    char *options = "abn:";

    if (argc == 1) return check_reset();
    if (argv[1][0] == '+') {
        options = ":abn:";
        optind++;
    }
    while ((option = getopt(argc, argv, options)) != -1) {
        if (option == '?' || option == ':') {
            printf("option %c: %c\n", optopt, option);
            return 2;
        }
        printf("option %c: %s\n", option, optarg ? optarg : "none");
    }
    while (optind < argc) printf("operand: %s\n", argv[optind++]);
    return 0;
}
`);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'options.c', compilerFixture]);
const commands = [
  'mkdir -p /spool/bin',
  ...['expr', 'expr-match', 'tr', 'install'].map(name =>
    `cc -o /spool/bin/${name} /usr/src/ports/extra/${name}.c`),
  'export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/spool/bin',
  'cp -R /usr/src/examples/autoconf /usr', 'cd /usr/autoconf',
  'export CC=subcc', 'export CPP=/lib/cpp',
  'sh configure --prefix=/usr/local',
  'grep "^CC=subcc$" Makefile',
  'grep "SIZEOF_INT=2" Makefile', 'grep "SIZEOF_CHAR_P=2" Makefile',
  'make', './buildhello',
  'make DESTDIR=/usr/autoconf-stage install',
  '/usr/autoconf-stage/usr/local/bin/buildhello',
  'subcc -c /usr/src/ports/subc/getopt.c',
  'subcc -o options /spool/options.c getopt.o',
  './options',
  './options -abn42 -- -x',
  './options -n 286 file -b',
  './options -x; test "$?" -eq 2',
  './options -n; test "$?" -eq 2',
  './options + -n; test "$?" -eq 2',
];
const log = execFileSync(process.execPath, [
  'tools/at-probe.mjs', '--cf-image', disk, '--ram', '3M', '--command-wait', '240',
  ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(log, /checking whether the C compiler \(subcc +\) works\.\.\. yes/);
assert.match(log, /checking whether subcc accepts -g\.\.\. no/);
assert.match(log, /checking size of int\.\.\. 2/);
assert.match(log, /checking size of char \*\.\.\. 2/);
assert.equal(log.match(/\r\nConfigured value 286\r\nConfigured C sizes: int 2, char \* 2\r\n/g)?.length, 2, log);
assert.match(log, /\r\noption a: none\r\noption b: none\r\noption n: 42\r\noperand: -x\r\n/);
assert.match(log, /\r\noption n: 286\r\noperand: file\r\noperand: -b\r\n/);
assert.match(log, /\r\n\.\/options: illegal option -x\r\noption x: \?\r\n/);
assert.match(log, /\r\n\.\/options: option requires an argument -n\r\noption n: \?\r\n/);
assert.match(log, /\r\noption n: :\r\n/);
assert.equal(log.match(/option requires an argument -n/g)?.length, 1, log);
console.log('Autoconf configured, built and staged the example with subcc and measured two-byte C types.');
console.log('A separately compiled getopt object handled clustered options, arguments, errors and resets.');
