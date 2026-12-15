import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');
const output = join(scratch, 'expanded');
const diverted = 'first diversion crosses several CF sectors\n'.repeat(40);
const input = [
  "define(`project', `286BSD')dnl",
  'project',
  'eval(6 * (7 + 1))',
  'eval(-32768)',
  "translit(`retro', `re', `RE')",
  "include(`/usr/m4-include')dnl",
  'divert(2)dnl',
  'second diversion',
  'divert(1)dnl',
  diverted.trimEnd(),
  'divert(-1)dnl',
  'discard me',
  'divert(0)dnl',
  'before diversion',
  'undivert(1)dnl',
  'after diversion',
  '# final comment without newline',
].join('\n');

for (const [name, data] of [
  ['m4-input', input],
  ['m4-include', 'included project\n'],
  ['m4-syscmd', "syscmd(`echo unexpected')dnl\nsysval\n"],
]) {
  const path = join(scratch, name);
  writeFileSync(path, data);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bsdm4', program]);
const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command', '/usr/bsdm4 < /usr/m4-input > /usr/m4-output',
  '--command', '/usr/bsdm4 /usr/m4-syscmd',
  '--check-status', '--get', '/usr/m4-output', '--out', output,
], { encoding: 'latin1' });

assert.match(serial, /\r\n32512\r\n/); // The standard image has no executable /bin/sh.
assert.equal(readFileSync(output, 'utf8'),
  '286BSD\n48\n-32768\nREtRo\nincluded 286BSD\nbefore diversion\n' + diverted +
  'after diversion\n# final comment without newlinesecond diversion\n');
console.log('Passed: BSD m4 expands includes and expressions and restores CF-backed diversions byte for byte.');
