import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';

const [disk] = process.argv.slice(2);
assert.ok(disk, 'Pass a CF image with SubC and subcc installed');
const commands = [
  'mkdir -p /spool/bin',
  ...['expr', 'expr-match', 'tr', 'install'].map(name =>
    `cc -o /spool/bin/${name} /usr/src/ports/extra/${name}.c`),
  'export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/spool/bin',
  'cp -R /usr/src/examples/autoconf /usr', 'cd /usr/autoconf',
  'export CC=subcc', 'export CPP=/lib/cpp',
  'sh configure --prefix=/usr/local',
  'grep "^CC=subcc$" Makefile',
  'grep "SIZEOF_INT=2" Makefile', 'grep "SIZEOF_CHAR_P=2" Makefile',
  'make', './buildhello',
  'make DESTDIR=/usr/autoconf-stage install',
  '/usr/autoconf-stage/usr/local/bin/buildhello',
];
const log = execFileSync(process.execPath, [
  'tools/at-probe.mjs', '--cf-image', disk, '--ram', '3M', '--command-wait', '240',
  ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(log, /checking whether the C compiler \(subcc +\) works\.\.\. yes/);
assert.match(log, /checking whether subcc accepts -g\.\.\. no/);
assert.match(log, /checking size of int\.\.\. 2/);
assert.match(log, /checking size of char \*\.\.\. 2/);
assert.equal(log.match(/\r\nConfigured value 286\r\nConfigured C sizes: int 2, char \* 2\r\n/g)?.length, 2, log);
console.log('Autoconf configured, built and staged the example with subcc and measured two-byte C types.');
