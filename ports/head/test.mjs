import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');

function put(name, path) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

put('bsd-head', program);
const boundary = 'a'.repeat(511) + '\r\n';
const prefix = Buffer.alloc(40000, 0xa5);
for (const [name, contents] of [
  ['first.txt', 'line one\nline two\n'],
  ['second.txt', 'tail\nnext\n'],
  ['long.txt', boundary + 'last'],
  ['edge.txt', boundary],
  ['large.bin', Buffer.concat([prefix, Buffer.from('other bytes')])],
  ['expect.bin', prefix],
  ['pipe.txt', 'pip'],
]) {
  const path = join(scratch, name);
  writeFileSync(path, contents);
  put(name, path);
}

const commands = [
  'cd /usr',
  './bsd-head -1 first.txt second.txt',
  './bsd-head -n 1 long.txt > got.txt',
  'cmp -s edge.txt got.txt',
  './bsd-head -c 40000 large.bin > got.txt',
  'cmp -s expect.bin got.txt',
  'echo pipe | ./bsd-head -c 3 > got.txt',
  'cmp -s pipe.txt got.txt',
  './bsd-head -n 0 first.txt > got.txt',
  'test ! -s got.txt',
  './bsd-head -c -1 first.txt; test "$?" -eq 1',
];
const output = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '1M',
  ...commands.flatMap(line => ['--command', line]), '--check-status',
], { encoding: 'latin1' });
assert.match(output, /\r\n==> first[.]txt <==\r\nline one\r\n\r\n==> second[.]txt <==\r\ntail\r\n/);
assert.match(output, /invalid count: -1/);
console.log('Passed: BSD head handles multiple files, pipes, block boundaries, and large byte counts with no extended RAM.');
