import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, program, mode] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');

function put(name, path) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

put('bsdsed', program);
const longInput = 'a'.repeat(510) + 'token\n' + 'b'.repeat(800) + 'token';
const keys = Array.from({ length: mode === '--split' ? 32 : 8 }, (_, i) => `@KEY${i}@`);
for (const [name, contents] of [
  ['rules.sed', [
    '/^drop/d', String.raw`s/\([a-z]*\)-\([0-9][0-9]*\)/\2:\1/`, 't changed',
    's/^/unchanged: /', 'b', ':changed', 'y/abc/ABC/', '',
  ].join('\r\n')],
  ['input.txt', 'drop\nbsd-286\nother\nabc-7\n'],
  ['expected.txt', '286:Bsd\nunchanged: other\n7:ABC\n'],
  ['last.txt', 'tail'],
  ['last.expect', 'tail!'],
  ['edges.expect', 'drop\ntail'],
  ['kept.expect', 'bsd-286\n'],
  ['binary.in', Buffer.from([0x61, 0xff, 0x00, 0x62, 0x0a])],
  ['binary.expect', Buffer.from([0x41, 0xff, 0x00, 0x42, 0x0a])],
  ['long.in', longInput],
  ['long.expect', longInput.replaceAll('token', 'found')],
  ['many.sed', keys.map((key, i) => `s/${key}/value${i}/g\n`).join('')],
  ['many.in', keys.join(' ') + '\n'],
  ['many.expect', keys.map((_, i) => `value${i}`).join(' ') + '\n'],
]) {
  const path = join(scratch, name);
  writeFileSync(path, contents);
  put(name, path);
}

const output = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command', 'cd /usr',
  '--command', './bsdsed -f rules.sed input.txt > result.txt',
  '--command', 'cmp -s result.txt expected.txt',
  '--command', "echo at286 | ./bsdsed 's/[0-9][0-9]*/[&]/'",
  '--command', "./bsdsed -n -e 1p -e '$p' input.txt last.txt > edges.txt",
  '--command', 'cmp -s edges.txt edges.expect',
  '--command', "./bsdsed 's/$/!/g' last.txt > last.out",
  '--command', 'cmp -s last.out last.expect',
  '--command', "./bsdsed -n '2w kept.txt' input.txt",
  '--command', 'cmp -s kept.txt kept.expect',
  '--command', "./bsdsed 'y/ab/AB/' binary.in > binary.out",
  '--command', 'cmp -s binary.out binary.expect',
  '--command', "./bsdsed 's/token/found/' long.in > long.out",
  '--command', 'cmp -s long.out long.expect',
  '--command', './bsdsed -f many.sed many.in > many.out',
  '--command', 'cmp -s many.out many.expect',
  '--command', "./bsdsed -n '1r long.in' input.txt > read.out",
  '--command', 'cmp -s read.out long.in',
  '--command', './bsdsed \'y/a/AB/\' input.txt; test "$?" -eq 1',
  '--check-status',
], { encoding: 'latin1' });
assert.match(output, /\r\nat\[286\]\r\n/);
assert.match(output, /transform strings are not the same length/);
console.log(`Passed: BSD sed handles CRLF scripts, ${keys.length} substitutions, captures, branches, pipelines, and binary data.`);
