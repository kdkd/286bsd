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
const descriptorFixture = join(dirname(disk), 'descriptor.c');
writeFileSync(descriptorFixture, String.raw`#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static int check_directory(void)
{
    struct dirent entry;
    int base[2], fd;

    fd = open(".", O_RDONLY);
    if (fd < 0) return 16;
    base[0] = -1;
    base[1] = -1;
    if (getdirentries(fd, &entry, 12, base) != 12) return 17;
    if (base[0] || base[1] || entry.d_fileno[0] != 1 || entry.d_fileno[1]) return 18;
    if (entry.d_type != DT_DIR || entry.d_reclen != 12 ||
        entry.d_namlen != 1 || strcmp(entry.d_name, ".")) return 19;
    if (getdirentries(fd, &entry, 12, base) != 12) return 20;
    if (base[0] != 1 || base[1] || entry.d_namlen != 2 ||
        strcmp(entry.d_name, "..")) return 21;
    if (lseek(fd, 0, SEEK_SET) ||
        getdirentries(fd, &entry, DIRENT_ONE | sizeof(entry), base) != 12 ||
        base[0] || strcmp(entry.d_name, ".")) return 22;
    if (close(fd) || getdirentries(fd, &entry, sizeof(entry), base) != -1) return 23;
    if (getdirfsid("/usr") <= 0 || getdirfsid("/usr") != getdirfsid("/spool") ||
        getdirfsid("/usr") == getdirfsid("/") || getdirfsid("/missing") != -1) return 24;
    if (getdirfsid("/usr/include") != getdirfsid("/usr") ||
        getdirfsid("/usr/src") == getdirfsid("/usr") ||
        getdirfsid("/root") == getdirfsid("/") ||
        getdirfsid("/tmp") == getdirfsid("/root")) return 25;
    return 0;
}

int main(void)
{
    int fd, offset[2], result;
    char data[8];
    char path[64];
    struct stat info;

    if (!getcwd(path, sizeof(path)) || strcmp(path, "/usr/autoconf")) return 1;
    if (chdir("/usr")) return 2;
    if (!getcwd(path, sizeof(path)) || strcmp(path, "/usr")) return 3;
    if (!isatty(STDOUT_FILENO)) return 4;
    fd = open("descriptor.bin", O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0 || isatty(fd)) return 5;
    if (write(fd, "a\0b", 3) != 3 || lseek(fd, -2, SEEK_END) != 1) return 6;
    if (stat("descriptor.bin", &info) || (info.st_mode & S_IFMT) != S_IFREG) return 14;
    if (fstat(fd, &info) || info.st_size[0] != 3 || info.st_size[1]) return 15;
    if (read(fd, data, sizeof(data)) != 2 || data[0] || data[1] != 'b') return 7;
    if (read(fd, data, sizeof(data)) != 0) return 8;
    offset[0] = 40000;
    offset[1] = 0;
    if (lseek32(fd, offset, SEEK_SET) || offset[0] != 40000 || offset[1]) return 9;
    if (lseek(fd, 0, SEEK_CUR) != -1) return 10;
    offset[0] = 0;
    if (lseek32(fd, offset, SEEK_CUR) || offset[0] != 40000 || offset[1]) return 11;
    if (close(fd) || read(fd, data, sizeof(data)) != -1) return 12;
    if (unlink("descriptor.bin") || open("descriptor.bin", O_RDONLY) >= 0) return 13;
    result = check_directory();
    if (result) return result;
    puts("Descriptor I/O passed");
    return 0;
}
`);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'descriptor.c', descriptorFixture]);
for (const [name, source] of Object.entries({
  'macro.c': 'int result = VALUE;\n',
  'process.c': `#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
    int child = fork(), status;
    if (child < 0) return 1;
    if (!child) for (;;) {}
    if (waitpid(child, &status, WNOHANG)) return 2;
    if (kill(child, 0) || kill(child, SIGTERM)) return 3;
    if (waitpid(child, &status, 0) != child || status != SIGTERM) return 4;
    return 0;
}
`,
  'byte.c': `#define BYTE unsigned char
typedef BYTE octet;
struct packet { unsigned char code; };
static unsigned char *absent(void) { return 0; }
static unsigned char get(octet *input) { return input ? *input : 0; }
int main(void)
{
    struct packet p;
    octet b;
    unsigned char *ptr = &b;

    b = (unsigned char)456;
    p.code = get(ptr);
    ptr = 0;
    if (ptr || absent() || get(0) || sizeof(unsigned char) != 1 || p.code != 200) return 1;
    return p.code - 158;
}
`,
  'nonnull.c': `static char *missing(int value) { return value; }
static int read_byte(char *p) { return *p; }
int main(void) { char *p; p = 5; return read_byte(9); }
`,
  'unsigned-int.c': 'int main(void) { unsigned int word; return 0; }\n',
})) {
  const fixture = join(dirname(disk), name);
  writeFileSync(fixture, source);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, fixture]);
}
const commands = [
  'mkdir -p /spool/bin',
  ...['expr', 'expr-match', 'tr', 'install'].map(name =>
    `cc -o /spool/bin/${name} /usr/src/ports/extra/${name}.c`),
  'export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/spool/bin',
  'cp -R /usr/src/examples/autoconf /usr', 'cd /usr/autoconf',
  'export CC=subcc', 'export CPP="subcc -E"',
  'sh configure --prefix=/usr/local',
  'grep "^CC=subcc$" Makefile',
  'grep "SIZEOF_INT=2" Makefile', 'grep "SIZEOF_CHAR_P=2" Makefile',
  'make', './buildhello',
  'make DESTDIR=/usr/autoconf-stage install',
  '/usr/autoconf-stage/usr/local/bin/buildhello',
  'subcc -E -DVALUE=99 -U VALUE /usr/macro.c | grep -F "int result = VALUE"',
  'subcc -c /usr/src/ports/subc/getopt.c',
  'subcc -o options /spool/options.c getopt.o',
  './options',
  './options -abn42 -- -x',
  './options -n 286 file -b',
  './options -x; test "$?" -eq 2',
  './options -n; test "$?" -eq 2',
  './options + -n; test "$?" -eq 2',
  'subcc -E -o descriptor-expanded.c /spool/descriptor.c',
  'subcc -E -o descriptor-expanded.c /spool/absent.c; test "$?" -eq 1',
  'subcc -o descriptor descriptor-expanded.c',
  'srcmount',
  './descriptor',
  'subcc -o du /usr/src/ports/extra/du.c',
  './du -s /etc',
  'subcc -o process /spool/process.c', './process',
  'subcc -E /usr/byte.c | grep -F "typedef unsigned char octet"',
  'subcc -E -o byte-expanded.c /usr/byte.c',
  'grep "typedef unsigned char octet" byte-expanded.c',
  'subcc -msplit -o byte byte-expanded.c',
  './byte; test "$?" -eq 42',
  'subcc -msplit -o byte /usr/nonnull.c; test "$?" -eq 1',
  'subcc -msplit -o byte /usr/unsigned-int.c; test "$?" -eq 1',
  './byte; test "$?" -eq 42',
  'cp -R /usr/src/examples/autoconf /usr/autoconf-split',
  'cd /usr/autoconf-split',
  'export CC="subcc -msplit"',
  'sh configure --prefix=/usr/local',
  'grep "^CC=subcc -msplit$" Makefile',
  'make',
  'file buildhello',
  './buildhello',
];
const log = execFileSync(process.execPath, [
  'tools/at-probe.mjs', '--cf-image', disk, '--ram', '3M', '--command-wait', '240',
  ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(log, /checking whether the C compiler \(subcc +\) works\.\.\. yes/);
assert.match(log, /checking whether subcc accepts -g\.\.\. no/);
assert.match(log, /checking how to run the C preprocessor\.\.\. subcc -E/);
assert.match(log, /checking for sys\/stat\.h\.\.\. yes/);
assert.match(log, /checking size of int\.\.\. 2/);
assert.match(log, /checking size of char \*\.\.\. 2/);
assert.equal(log.match(/\r\nConfigured value 286\r\nConfigured C sizes: int 2, char \* 2\r\n/g)?.length, 3, log);
assert.match(log, /\r\nbuildhello: 286BSD native i286 executable, separate instruction and data segments\r\n/);
assert.match(log, /\r\noption a: none\r\noption b: none\r\noption n: 42\r\noperand: -x\r\n/);
assert.match(log, /\r\noption n: 286\r\noperand: file\r\noperand: -b\r\n/);
assert.match(log, /\r\n\.\/options: illegal option -x\r\noption x: \?\r\n/);
assert.match(log, /\r\n\.\/options: option requires an argument -n\r\noption n: \?\r\n/);
assert.match(log, /\r\noption n: :\r\n/);
assert.equal(log.match(/option requires an argument -n/g)?.length, 1, log);
assert.match(log, /\r\nDescriptor I\/O passed\r\n/);
assert.match(log, /\r\n\.\/du -s \/etc\r\n[1-9][0-9]*\t\/etc\r\n/);
assert.equal(log.match(/\r\ntypedef unsigned char octet ;\r\n/g)?.length, 2, log);
assert.match(log, /incompatible type in 'return'/);
assert.match(log, /assignment from incompatible type/);
assert.match(log, /wrong type in argument 1 of call to: read_byte/);
assert.match(log, /expected char after unsigned/);
console.log('Autoconf configured, built and staged the example with subcc and measured two-byte C types.');
console.log('Autoconf and make built the same example with CC="subcc -msplit".');
console.log('A separately compiled getopt object handled clustered options, arguments, errors and resets.');
console.log('Native descriptor calls transferred binary data, sought past 32 KiB, and read directory records.');
console.log('SubC compiled unsigned byte types and accepted zero literals in pointer contexts.');
