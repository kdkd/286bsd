import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [mode, work] = process.argv.slice(2);
assert.ok(work && ['fixture', 'guest'].includes(mode));
if (mode === 'fixture') {
  writeFileSync(join(work, 'probe.c'), `#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile unsigned char initialized[6000] = { [0] = 23, [5999] = 167 };
static volatile unsigned char zeroed[12000];
static volatile unsigned char low_bss[3072] __attribute__((section(".bss.low")));
static volatile unsigned long dividend = 51342, divisor = 222;
extern unsigned late_code(unsigned argument);

static int hold_text(void)
{
    static const char marker[] = "Child text survived parent exit\\n";
    int channel[2], child, status, output;
    char byte;
    if (pipe(channel)) return 10;
    child = fork();
    if (child < 0) return 11;
    if (!child) {
        close(channel[1]);
        if (read(channel[0], &byte, 1) != 0 || late_code(19) != 42) return 18;
        output = open("/usr/split-child", O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (output < 0) return 19;
        status = write(output, marker, sizeof marker - 1) != sizeof marker - 1;
        return close(output) || status;
    }
    return waitpid(child, &status, 0) != child;
}

static int replace_parent(void)
{
    int go[2], done[2], child;
    char byte, send_fd[8], receive_fd[8], child_id[8];
    char *args[6] = {"replacement", "check", send_fd, receive_fd, child_id, 0};
    low_bss[0] = 19;
    low_bss[3071] = 71;
    if (pipe(go) || pipe(done)) return 12;
    child = fork();
    if (child < 0) return 13;
    if (!child) {
        close(go[1]);
        if (low_bss[0] != 19 || low_bss[3071] != 71) return 21;
        close(done[0]);
        if (read(go[0], &byte, 1) != 1 || byte != 'G' || late_code(19) != 42) return 14;
        return write(done[1], "Y", 1) != 1;
    }
    close(go[0]);
    close(done[1]);
    snprintf(send_fd, sizeof send_fd, "%d", go[1]);
    snprintf(receive_fd, sizeof receive_fd, "%d", done[0]);
    snprintf(child_id, sizeof child_id, "%d", child);
    return execv("/usr/replacement", args);
}

static int check_replacement(char **argv)
{
    int child = atoi(argv[4]), status;
    char byte;
    if (late_code(19) != 77 || write(atoi(argv[2]), "G", 1) != 1) return 15;
    if (read(atoi(argv[3]), &byte, 1) != 1 || byte != 'Y') return 16;
    if (waitpid(child, &status, 0) != child || status) return 17;
    puts("Child text survived parent exec");
    return 0;
}

int main(int argc, char **argv)
{
    int child, status;
    char name[256];
    char *copy;

    if (low_bss[0] || low_bss[3071]) return 20;
    if (argc == 5 && !strcmp(argv[1], "check")) return check_replacement(argv);
    if (argc != 2) return 1;
    if (!strcmp(argv[1], "hold")) return hold_text();
    if (!strcmp(argv[1], "replace")) return replace_parent();
    if (strcmp(argv[1], "split")) return 1;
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
%ifndef ADDEND
%define ADDEND 23
%endif
section .text.large progbits alloc exec nowrite align=1
global late_code
late_code:
    mov bx, last_code
    jmp bx
    times 52000 db 0x90
last_code:
    mov bx, sp
    mov ax, [ss:bx+2]
    add ax, ADDEND
    ret
`);
} else {
  const disk = join(work, 'probe.img');
  const program = join(work, 'probe');
  const bytes = readFileSync(program);
  assert.ok(bytes.readUInt16LE(2) > 48 * 1024 && bytes.length <= 65535);
  assert.ok((bytes.readUInt16LE(4) & 0x7fff) >= 18000);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'split-probe', program]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'replacement', join(work, 'replacement')]);
  const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk,
    '--ram', '3M', '--command', 'file /usr/split-probe', '--command', 'size /usr/split-probe',
    '--command', '/usr/split-probe split; test "$?" -eq 42', '--command', '/usr/split-probe replace',
    '--command', 'top -b', '--command', '/usr/split-probe hold &', '--command', 'sleep 1',
    '--command', 'top -b', '--command', 'kill -9 $!', '--command', 'sleep 1',
    '--command', 'cat /usr/split-child', '--command', 'top -b', '--command', 'vmstat -s',
    '--check-status'], { encoding: 'latin1' });
  assert.match(serial, /native i286 executable, separate instruction and data segments/);
  assert.match(serial, /\r\nGCC IA-16 separate code and data\r\n/);
  assert.match(serial, /\r\nChild text survived parent exec\r\n/);
  assert.match(serial, /\r?\nChild text survived parent exit\r?\n/);
  const memory = [...serial.matchAll(/Mem: \d+K total, (\d+)K resident/g)].map(([, kib]) => Number(kib));
  const workers = [...serial.matchAll(/^\s*\d+\s+root\s+SLEEP\s+\d+K\s+(\d+)K[^\r\n]*\bsplit-probe\r?$/gm)];
  assert.equal(memory.length, 3, serial);
  assert.equal(workers.length, 2, serial);
  const rowTotal = workers.reduce((sum, [, kib]) => sum + Number(kib), 0);
  assert.ok(rowTotal - (memory[1] - memory[0]) >= Math.floor(bytes.readUInt16LE(2) / 1024), serial);
  assert.equal(memory[2], memory[0], serial);
  assert.match(serial, /0 ATA transfer errors/);
  console.log(`Passed: the ${bytes.length}-byte GCC IA-16 probe kept shared text across fork and parent exec.`);
}
