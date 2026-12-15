import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [mode, work] = process.argv.slice(2);
assert.ok(work && ['fixture', 'guest'].includes(mode));
if (mode === 'fixture') {
  writeFileSync(join(work, 'probe.c'), `#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile unsigned char initialized[6000] = { [0] = 23, [5999] = 167 };
static volatile unsigned char zeroed[12000];
static volatile unsigned long dividend = 51342, divisor = 222;
extern unsigned late_code(unsigned argument);

int main(int argc, char **argv)
{
    int child, status;
    char name[256];
    char *copy;

    if (argc != 2 || strcmp(argv[1], "split")) return 1;
    if (initialized[0] != 23 || initialized[5999] != 167) return 2;
    if (zeroed[0] || zeroed[11999]) return 3;
    if (dividend / divisor != 231) return 4;
    if (snprintf(name, sizeof name, "%s.BAK", argv[1]) != 9 || strcmp(name, "split.BAK")) return 8;
    zeroed[11999] = 19;
    copy = malloc(64);
    if (!copy) return 5;
    strcpy(copy, "GCC IA-16 separate code and data");
    puts(copy);
    free(copy);
    child = fork();
    if (child < 0) return 6;
    if (!child) return late_code(zeroed[11999]);
    if (waitpid(child, &status, 0) != child || status != (42 << 8)) return 7;
    return 42;
}
`);
  writeFileSync(join(work, 'late.asm'), `bits 16
cpu 286
section .text.large progbits alloc exec nowrite align=1
global late_code
late_code:
    mov bx, last_code
    jmp bx
    times 52000 db 0x90
last_code:
    mov bx, sp
    mov ax, [ss:bx+2]
    add ax, 23
    ret
`);
} else {
  const disk = join(work, 'probe.img');
  const program = join(work, 'probe');
  const bytes = readFileSync(program);
  assert.ok(bytes.readUInt16LE(2) > 48 * 1024 && bytes.length <= 65535);
  assert.ok((bytes.readUInt16LE(4) & 0x7fff) >= 18000);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'split-probe', program]);
  const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk,
    '--ram', '3M', '--command', 'file /usr/split-probe', '--command', 'size /usr/split-probe',
    '--command', '/usr/split-probe split; test "$?" -eq 42', '--command', 'vmstat -s',
    '--check-status'], { encoding: 'latin1' });
  assert.match(serial, /native i286 executable, separate instruction and data segments/);
  assert.match(serial, /\r\nGCC IA-16 separate code and data\r\n/);
  assert.match(serial, /0 ATA transfer errors/);
  console.log(`Passed: the ${bytes.length}-byte GCC IA-16 program ran and forked with separate code and data.`);
}
