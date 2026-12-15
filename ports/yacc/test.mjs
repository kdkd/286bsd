import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { join } from 'node:path';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');
const grammar = fileURLToPath(new URL('./calc.y', import.meta.url));
const nested = join(scratch, 'nested.txt');
writeFileSync(nested, '('.repeat(64) + '1' + ')'.repeat(64) + '\n');
for (const [name, path] of [['yacc', program], ['calc.y', grammar], ['nested.txt', nested]]) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command', 'cd /usr',
  '--command', './yacc -dlv -b calc calc.y',
  '--command', 'cksum calc.tab.c calc.tab.h calc.output',
  '--command', './yacc -dlrv -b split calc.y',
  '--command', 'cksum split.tab.c split.code.c split.tab.h split.output',
  '--command', './yacc -Ndv -b calc calc.y',
  '--command', 'cc -o calc calc.tab.c',
  '--command', "echo '1+2*3' | ./calc",
  '--command', "echo '(2+3)*4' | ./calc",
  '--command', 'echo 3+ | ./calc; test "$?" -eq 1',
  '--command', './calc < nested.txt; test "$?" -eq 2',
  '--command', 'cksum calc.tab.h calc.output',
  '--command', 'ls -1A /usr/tmp', '--check-status',
], { encoding: 'latin1' });

const headerAndReport = '1854235271 19 calc.tab.h\r\n3240168656 1309 calc.output\r\n';
assert.ok(serial.includes('3142932230 11766 calc.tab.c\r\n' + headerAndReport));
assert.ok(serial.includes('4221830265 4348 split.tab.c\r\n3158252172 7794 split.code.c\r\n' +
  headerAndReport.replaceAll('calc.', 'split.')));
assert.equal(serial.split(headerAndReport).length, 3);
assert.match(serial, /\r\n7\r\n.*\r\n20\r\n/);
assert.match(serial, /\r\nsyntax error\r\n/);
assert.match(serial, /\r\nparser stack overflow\r\n/);
assert.doesNotMatch(serial, /\r\n\.tmp\.[a-z0-9]+\r\n/i);
console.log('Passed: Berkeley yacc preserves classic output and generates parsers for native cc.');
