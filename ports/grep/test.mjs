import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');

function put(name, path) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

put('native-grep', program);
for (const [name, contents] of [
  ['input.txt', 'alpha-286\r\nbeta[123]\nALPHA-287\nfoobar foo!\nzeta\nfoo_bar\nlast'],
  ['more.txt', 'kernel-286\nalpha-286\n'],
  ['patterns.txt', '^alpha-286$\r\n^last$'],
  ['empty.txt', Buffer.alloc(0)],
  ['binary.txt', Buffer.from([0x61, 0x00, 0x62, 0x0a])],
  ['boundary.txt', 'a'.repeat(510) + 'Z\r\nno match\r\n'],
  ['long.txt', 'a'.repeat(800) + 'TAIL\n'],
]) {
  const path = join(scratch, name);
  writeFileSync(path, contents);
  put(name, path);
}

const commands = [
  'cd /usr',
  "./native-grep -Ein '^alpha-[0-9]+$' input.txt",
  "./native-grep -Fx 'beta[123]' input.txt",
  "./native-grep -w 'foo' input.txt",
  "./native-grep -n 'TAIL$' long.txt | cut -c 1-6",
  './native-grep -f patterns.txt input.txt',
  "./native-grep -c -e '^alpha' -e '^ALPHA' input.txt more.txt",
  "./native-grep -m 1 -c 286 input.txt more.txt",
  './native-grep -q -f empty.txt input.txt; test "$?" -eq 1',
  "./native-grep -q 'b$' binary.txt",
  "./native-grep -HExc 'a+Z' boundary.txt",
  "echo value286 | ./native-grep -Ex 'value[0-9]+'",
  './native-grep -sil zeta absent.txt input.txt; test "$?" -eq 2',
  './native-grep -qs zeta absent.txt input.txt',
  './native-grep -Lc zeta input.txt more.txt',
  './native-grep -vxc zeta input.txt',
  "./native-grep '[' input.txt; test \"$?\" -eq 2",
];
const output = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  ...commands.flatMap(line => ['--command', line]), '--check-status',
], { encoding: 'latin1' });
assert.match(output, /\r\n1:alpha-286\r\n3:ALPHA-287\r\n/);
assert.match(output, /\r\nbeta\[123\]\r\n/);
assert.match(output, /\r\nfoobar foo!\r\n/);
assert.match(output, /\r\n1:aaaa\r\n/);
assert.match(output, /\r\nalpha-286\r\nlast\r\n/);
assert.match(output, /\r\ninput[.]txt:2\r\nmore[.]txt:1\r\n/);
assert.match(output, /\r\ninput[.]txt:1\r\nmore[.]txt:1\r\n/);
assert.match(output, /\r\nvalue286\r\n/);
assert.match(output, /\r\nboundary[.]txt:1\r\n/);
assert.match(output, /\r\nmore[.]txt\r\n/);
assert.match(output, /\r\n6\r\n/);
assert.match(output, /\r\ngrep: .*\r\n/);
console.log('Passed: native grep searches files, patterns from files, binary data and pipelines.');
