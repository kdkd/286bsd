import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');
const output = join(scratch, 'formatted.c');
const input = [
  '/* Accumulate integers that match a mask. */',
  'int sum(int n){int i,s=0;for(i=0;i<n;i++){if(i&1)s+=i;else s+=2*i;}return s;}',
  'int mode(int n){switch(n){case 2:return 17;default:return 0;}}',
  '',
].join('\n');
const expected = [
  '/* Accumulate integers that match a mask. */',
  'int ', 'sum(int n)', '{', '    int             i, s = 0;',
  '    for (i = 0; i < n; i++) {', '\tif (i & 1)', '\t    s += i;',
  '\telse', '\t    s += 2 * i;', '    } return s;', '}',
  'int ', 'mode(int n)', '{', '    switch (n) {', '\tcase 2:return 17;',
  '      default:', '\treturn 0;', '    }', '}', '',
].join('\n');
const longLiteral = 'x'.repeat(640);

for (const [name, data] of [
  ['indent-input.c', input],
  ['indent-broken.c', 'int broken(int n){ if(n) { return 4;\n'],
  ['indent-long.c', `char *line = "${longLiteral}";\n`],
]) {
  const path = join(scratch, name);
  writeFileSync(path, data);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'indent', program]);
const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command', 'cd /usr/tmp',
  '--command', 'cp /usr/indent-input.c sample.c && chmod +x sample.c',
  '--command', '/usr/indent -npro -i4 -cli0.5 -st < sample.c > stdout.c',
  '--command', '/usr/indent -npro -i4 -cli0.5 sample.c',
  '--command', 'test -x sample.c && cmp -s sample.c.BAK /usr/indent-input.c && cmp -s stdout.c sample.c',
  '--command', '/usr/indent sample.c; test "$?" -eq 1',
  '--command', '/usr/indent -npro /usr/indent-broken.c sample.c; test "$?" -eq 1',
  '--command', 'cmp -s stdout.c sample.c',
  '--command', '/usr/indent -npro /usr/indent-long.c long.c && test -s long.c',
  '--command', 'cat long.c', '--command', 'ls -1A',
  '--check-status', '--get', '/usr/tmp/sample.c', '--out', output,
], { encoding: 'latin1' });

assert.equal(readFileSync(output, 'utf8'), expected);
assert.match(serial, /Stuff missing from end of file/);
assert.match(serial, new RegExp(`"${longLiteral}"`));
assert.doesNotMatch(serial, /\r\n\.indent\.[a-z0-9]+\r\n/i);
console.log('Passed: BSD indent formats C, retains backups and execute modes, and keeps the existing output on error.');
