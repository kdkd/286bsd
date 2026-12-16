import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [, , work, binary] = process.argv;
const disk = join(work, 'assembler.img');
const source = join(work, 'probe.s');
const include = join(work, 'probe.inc');
const expected = join(work, 'expected.bin');
const actual = join(work, 'actual.bin');
writeFileSync(source, [
  'bits 16', 'cpu 286', 'org 0x1e00', 'start:', 'mov ax, 0x1234',
  'imul bx, ax, 7', 'jnz finished', '%include "probe.inc"', 'finished:', 'ret', '',
].join('\n'));
writeFileSync(include, '%define FILL 0x42\ntimes 6144 db FILL\n');
execFileSync(process.env.NASM || 'nasm', ['-f', 'bin', '-o', 'expected.bin', 'probe.s'], { cwd: work });

function spool(...args) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', ...args]);
}

spool('put', disk, 'probe.s', source);
spool('put', disk, 'probe.inc', include);
spool('put', disk, 'mininasm', binary);
const guest = spawn(process.env.QEMU || 'qemu-system-i386', [
  '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-boot', 'c',
  '-drive', 'file=' + disk + ',format=raw,if=ide', '-nic', 'user,model=ne2k_isa',
  '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let output = '';
guest.stdout.setEncoding('latin1');
guest.stdout.on('data', text => { output += text; });
const prompt = /at286% $/;

async function expect(pattern) {
  const deadline = Date.now() + 90000;
  while (!pattern.test(output)) {
    assert.ok(guest.exitCode === null && Date.now() < deadline, output);
    await pause(20);
  }
  return output;
}

async function command(line, pattern = prompt) {
  output = '';
  guest.stdin.write(line + '\r');
  return expect(pattern);
}

try {
  await expect(prompt);
  await command('cd /spool');
  await command('./mininasm -O999 -f bin -o probe.bin probe.s');
  assert.match(await command('echo $?'), /\r\n0\r\n/);
  await command('halt', /System halted/);
} finally {
  guest.kill();
  await closed;
}

spool('get', disk, 'probe.bin', actual);
assert.deepEqual(readFileSync(actual), readFileSync(expected));
console.log('Passed: native mininasm output matches NASM across included data and a long 286 branch.');
