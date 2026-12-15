import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');

function put(name, path) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

put('bsd-wc', program);
for (const [name, contents] of [
  ['input.txt', 'alpha beta\nline 2\n'],
  ['last.txt', 'line without newline'],
  ['large.txt', 'a'.repeat(40000) + '\n'],
]) {
  const path = join(scratch, name);
  writeFileSync(path, contents);
  put(name, path);
}

const commands = [
  'cd /usr',
  './bsd-wc input.txt last.txt',
  './bsd-wc -l input.txt',
  './bsd-wc -c large.txt',
  './bsd-wc -wc large.txt',
  'echo one line | ./bsd-wc -l',
  './bsd-wc missing.txt; test "$?" -eq 1',
];
const output = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  ...commands.flatMap(line => ['--command', line]), '--check-status',
], { encoding: 'latin1' });
assert.match(output, /\r\n +2 +4 +18 input[.]txt\r\n +0 +3 +20 last[.]txt\r\n +2 +7 +38 total\r\n/);
assert.match(output, /\r\n +2 input[.]txt\r\n/);
assert.match(output, /\r\n +40001 large[.]txt\r\n/);
assert.match(output, /\r\n +1 +40001 large[.]txt\r\n/);
assert.match(output, /\r\n +1\r\n/);
assert.match(output, /missing[.]txt: open/);
console.log('Passed: BSD wc counts files, totals, pipes, and byte lengths above 32 KiB.');
