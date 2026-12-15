import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';

const [source] = process.argv.slice(2);
const release = 'release/2.2.8';
const manuals = [
  'bin/cat/cat.1',
  'bin/echo/echo.1',
  'bin/ed/ed.1',
  'bin/ls/ls.1',
  'usr.bin/basename/basename.1',
  'usr.bin/cksum/cksum.1',
  'usr.bin/colrm/colrm.1',
  'usr.bin/expand/expand.1',
  'usr.bin/file2c/file2c.1',
  'usr.bin/fmt/fmt.1',
  'usr.bin/fold/fold.1',
  'usr.bin/jot/jot.1',
  'usr.bin/last/last.1',
  'usr.bin/printf/printf.1',
  'usr.bin/uniq/uniq.1',
  'usr.bin/w/w.1',
  'usr.bin/wall/wall.1',
  'usr.bin/yes/yes.1',
];
const paths = [
  'bin/cat/cat.c',
  'bin/echo/echo.c',
  'bin/sync/sync.c',
  'usr.bin/basename/basename.c',
  'usr.bin/dirname/dirname.c',
  'usr.bin/env/env.c',
  'usr.bin/cksum/crc.c',
  'usr.bin/true/true.c',
  'usr.bin/false/false.c',
  'usr.bin/yes/yes.c',
  'usr.bin/fold/fold.c',
  'usr.bin/colrm/colrm.c',
  'usr.bin/expand/expand.c',
  'usr.bin/file2c/file2c.c',
  'usr.bin/fmt/fmt.c',
  'usr.bin/head/head.1',
  'usr.bin/head/head.c',
  'usr.bin/jot/jot.c',
  'usr.bin/locate/code/locate.code.c',
  'usr.bin/locate/locate/fastfind.c',
  'usr.bin/locate/locate/locate.1',
  'usr.bin/locate/locate/locate.h',
  'usr.bin/printf/printf.c',
  'usr.bin/rev/rev.c',
  'usr.bin/shar/shar.1',
  'usr.bin/shar/shar.sh',
  'usr.bin/soelim/soelim.1',
  'usr.bin/soelim/soelim.c',
  'usr.bin/tftp/tftp.c',
  'usr.bin/unifdef/unifdef.1',
  'usr.bin/unifdef/unifdef.c',
  'usr.bin/uname/uname.c',
  'usr.bin/unexpand/unexpand.c',
  'usr.bin/uniq/uniq.c',
  'usr.bin/wall/wall.c',
  'usr.bin/wall/ttymsg.c',
  'usr.bin/wc/wc.1',
  'usr.bin/wc/wc.c',
  'lib/libc/string/strlen.c',
  'lib/libc/string/strcmp.c',
  'lib/libc/stdio/fputs.c',
  'sys/i386/i386/vm_machdep.c',
  'usr.sbin/sysctl/sysctl.c',
  ...['COPYING', 'dc-array.c', 'dc-eval.c', 'dc-misc.c', 'dc-number.c', 'dc-proto.h', 'dc-regdef.h',
    'dc-stack.c', 'dc-string.c', 'dc-version.h', 'dc.1', 'dc.h'].map(name => 'gnu/usr.bin/dc/' + name),
  ...['COPYING', 'bcdefs.h', 'config.h', 'const.h', 'global.h', 'number.c', 'number.h', 'proto.h',
    'version.h'].map(name => 'gnu/usr.bin/bc/' + name),
  'games/bcd/bcd.c',
  'games/caesar/caesar.c',
  'games/caesar/rot13.sh',
  'games/pig/pig.c',
  'games/pig/pig.6',
  'etc/protocols',
  'etc/services',
  'etc/ttys',
  ...manuals,
];

function upstream(path) {
  return execFileSync('git', ['-C', source, 'show', release + ':' + path], { encoding: 'utf8' });
}

const files = new Map();
for (const path of paths) {
  const body = upstream(path);
  const destination = join('vendor/freebsd-2.2.8', path);
  mkdirSync(dirname(destination), { recursive: true });
  writeFileSync(destination, body);
  files.set(path, body);
}

mkdirSync('manuals', { recursive: true });
for (const path of manuals) {
  const rendered = execFileSync('mandoc', ['-Tascii', '-O', 'width=76'], {
    input: files.get(path),
    encoding: 'utf8',
  });
  const text = rendered.replace(/.\x08/g, '');
  const name = path.split('/').at(-1);
  writeFileSync(join('manuals', name), text);
  if (name === 'expand.1') writeFileSync(join('manuals', 'unexpand.1'), text);
}

const crc = files.get('usr.bin/cksum/crc.c');
const table = crc.match(/crctab\[\]\s*=\s*\{([^}]+)\}/)?.[1].match(/0x[0-9a-f]+/g);
if (table?.length !== 256) throw new Error('FreeBSD CRC table has an unexpected format');
const notices = [...crc.matchAll(/\/\*([\s\S]*?)\*\//g)].slice(0, 1)
  .flatMap((entry) => entry[1].split('\n').map((line) => ';' + line));
const lines = ['; Imported from FreeBSD 2.2.8 usr.bin/cksum/crc.c.', ...notices, 'freebsd_crctab:'];
for (let i = 0; i < 16; i += 8) lines.push('    dd ' + table.slice(i, i + 8).join(','));
writeFileSync('src/freebsd-crc.inc', lines.join('\n') + '\n');

const serviceNames = new Set(['echo', 'discard', 'daytime', 'ftp-data', 'ftp', 'telnet', 'smtp', 'domain', 'http', 'www', 'syslog', 'ntp']);
const services = files.get('etc/services').split('\n');
const preface = services.slice(0, services.findIndex((line) => /^[^#\s]/.test(line))).filter((line) => line.startsWith('#') &&
  !line.includes('$Id'));
const subset = services.filter((line) => serviceNames.has(line.split(/\s+/)[0]));
writeFileSync('rootfs/etc/services', [...preface, '# Subset of FreeBSD 2.2.8 /etc/services.', ...subset, ''].join('\n'));

const protocolRows = files.get('etc/protocols').split('\n');
const protocolNames = new Set(['ip', 'icmp', 'igmp', 'tcp', 'udp', 'ipv6', 'gre', 'raw']);
const protocolHeader = protocolRows.slice(0, protocolRows.findIndex((line) => /^[^#\s]/.test(line)));
writeFileSync('rootfs/etc/protocols', [...protocolHeader,
  ...protocolRows.filter((line) => protocolNames.has(line.split(/\s+/)[0])), ''].join('\n'));
