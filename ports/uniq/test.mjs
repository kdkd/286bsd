import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');

function put(name, path) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

put('bsd-uniq', program);
const longLine = 'z'.repeat(9000) + '\n';
for (const [name, contents] of [
  ['lines.txt', 'alfa\nalpha\nALPHA\nbeta\nbeta\ngamma\n'],
  ['fields.txt', '1 cat\n2 cat\n2 dog\n'],
  ['long.txt', longLine + longLine + 'end\n'],
  ['expect.txt', '   2 ' + longLine + '   1 end\n'],
  ['many.txt', '\n'.repeat(35000)],
]) {
  const path = join(scratch, name);
  writeFileSync(path, contents);
  put(name, path);
}

const commands = [
  'cd /usr',
  './bsd-uniq -ic lines.txt',
  './bsd-uniq -c -f 1 fields.txt',
  'cat lines.txt | ./bsd-uniq -id - -',
  './bsd-uniq -c long.txt > counted.txt',
  'cmp -s expect.txt counted.txt',
  './bsd-uniq -c many.txt',
  './bsd-uniq -s 65536 lines.txt; test "$?" -eq 1',
];
const output = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  ...commands.flatMap(line => ['--command', line]), '--check-status',
], { encoding: 'latin1' });
assert.match(output, /\r\n +1 alfa\r\n +2 alpha\r\n +2 beta\r\n +1 gamma\r\n/);
assert.match(output, /\r\n +2 1 cat\r\n +1 2 dog\r\n/);
assert.match(output, /\r\nalpha\r\nbeta\r\n/);
assert.match(output, /\r\n35000 \r\n/);
assert.match(output, /illegal character skip value: 65536/);
console.log('Passed: BSD uniq handles field skips, case folding, pipes, long lines and 32-bit counts.');
