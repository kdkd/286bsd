import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const work = process.argv[2];
const disk = join(work, 'compiler.img');
const source = join(work, 'probe.c');
const helper = join(work, 'helper.c');
const unused = join(work, 'unused.c');
const replacement = join(work, 'replacement.c');
const libraryMakefile = join(work, 'Library.mk');
const programMakefile = join(work, 'Program.mk');
writeFileSync(source, [
  'static int value(void) { return RESULT; }',
  '#ifdef DEP_PROBE',
  '#include "driver-local.h"',
  '#include <stdio.h>',
  '#endif',
  '#ifdef BUILD_BATCH',
  'int helper(void);',
  'int main(void) { return value() + helper(); }',
  '#else',
  'int main(void) { return value(); }',
  '#endif',
].join('\n') + '\n');
writeFileSync(helper, 'static int value(void) { return 3; }\nint helper(void) { return value(); }\n');
writeFileSync(unused, 'int missing(void);\nint main(void) { return missing(); }\n');
writeFileSync(replacement, 'int helper(void) { return 9; }\n');
writeFileSync(libraryMakefile, [
  'LIB=demo',
  'CC=/usr/bin/cc',
  'SRCS=helper.c unused.c',
  '.include <bsd.lib.mk>',
  '',
].join('\n'));
writeFileSync(programMakefile, [
  'PROG=linked',
  'SRCS=linked.c offset.c',
  'CC=/usr/bin/cc',
  'CPPFLAGS=-DRESULT=47',
  'LDFLAGS=-L.',
  'LDADD=-ldemo',
  'DPADD=libdemo.a',
  'DEPENDFILE=.program-depend',
  '.include <bsd.prog.mk>',
  '',
].join('\n'));
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'driver-probe.c', source]);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'driver-helper.c', helper]);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'driver-unused.c', unused]);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'driver-replace.c', replacement]);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'Library.mk', libraryMakefile]);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'Program.mk', programMakefile]);
for (const [name, contents] of [
  ['driver-local.h', '#include "driver-leaf.h"\n#if 0\n#include "absent.h"\n#endif\n'],
  ['driver-leaf.h', '#define LOCAL 1\n'],
  ['driver-lib-src.c', '#include "support.h"\nint helper(void) { return LIB_VALUE; }\n'],
  ['driver-lib-unused.c', '#ifndef LIBFLAG\n#define LIBFLAG 4\n#endif\nint unused_marker(void) { return LIBFLAG; }\n'],
  ['driver-lib-header.h', '#include "detail.h"\n'],
  ['driver-lib-detail.h', '#define LIB_VALUE 3\n'],
  ['driver-lib-next.h', '#define LIB_VALUE 9\n'],
  ['driver-linked.c', '#include "bonus.h"\nint helper(void);\nint offset(void);\nint main(void) { return RESULT + BONUS + helper() + offset(); }\n'],
  ['driver-offset.c', '#include "offset.h"\nint offset(void) { return OFFSET; }\n'],
  ['driver-bonus.h', '#define BONUS 0\n'],
  ['driver-offset.h', '#define OFFSET 0\n'],
]) {
  const path = join(work, name);
  writeFileSync(path, contents);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

const guest = spawn(process.env.QEMU || 'qemu-system-i386', [
  '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-boot', 'c',
  '-drive', 'file=' + disk + ',format=raw,if=ide', '-nic', 'user,model=ne2k_isa',
  '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let output = '';
guest.stdout.setEncoding('latin1');
guest.stdout.on('data', text => { output += text; });
const prompt = /at286% $/;

async function expect(pattern) {
  const deadline = Date.now() + 90000;
  while (!pattern.test(output)) {
    assert.ok(guest.exitCode === null && Date.now() < deadline, output);
    await pause(20);
  }
  return output;
}

async function command(line) {
  output = '';
  guest.stdin.write(line + '\r');
  return expect(prompt);
}

async function status(code) {
  const previous = output;
  assert.match(await command('echo $?'), new RegExp('\\r\\n' + code + '\\r\\n'), previous);
}

try {
  await expect(prompt);
  await command('srcmount');
  await command('cd /spool');
  await command("ash -c 'test -r driver-probe.c && test ! -r missing-driver-probe.c'");
  await status(0);
  await command("ash -c 'test -w driver-probe.c && test ! -w /etc/fstab'");
  await status(0);
  assert.match(await command("ash -c 'command -v cc'"), /\r\n\/usr\/bin\/cc\r\n/);
  assert.match(await command("ash -c 'sed -n 1p driver-probe.c'"), /return RESULT/);
  await command("ash -c 'cmp -s driver-probe.c driver-probe.c'");
  await status(0);
  await command("ash -c 'cmp -s driver-probe.c /dev/null'");
  await status(1);
  await command("ash -c 'cmp -s driver-probe.c missing-driver-probe.c'");
  await status(2);
  const dependencies = await command("ash -c 'cc -M driver-probe.c -DDEP_PROBE'");
  assert.match(dependencies,
    /\r\ndriver-probe\.o: driver-probe\.c driver-local\.h driver-leaf\.h \/usr\/src\/ports\/subc\/include\/stdio\.h\r\n/);
  await status(0);
  await command("ash -c 'cc -M -o driver-deps driver-probe.c'");
  await status(0);
  await command("ash -c 'cc -M -o driver-deps missing-driver.c'");
  await status(1);
  assert.match(await command('cat driver-deps'), /\r\ndriver-probe\.o: driver-probe\.c\r\n/);
  assert.match(await command("ash -c 'cc -M driver-probe.c driver-helper.c'"),
    /\r\ndriver-probe\.o: driver-probe\.c\r\ndriver-helper\.o: driver-helper\.c\r\n/);
  await status(0);
  assert.match(await command("ash -c 'cc -E driver-probe.c -D RESULT=47'"), /return 47/);
  await status(0);
  assert.match(await command("ash -c 'echo VALUE | /lib/cpp -DVALUE=38 -'"), /\r\n38 *\r\n/);
  await status(0);
  assert.match(await command("ash -c 'echo VALUE | /lib/cpp -DVALUE=38 -U VALUE'"), /\r\nVALUE *\r\n/);
  await status(0);
  assert.match(await command("ash -c 'cc -E -DRESULT=47 driver-probe.c -URESULT -DRESULT=23'"), /return 23/);
  await status(0);
  await command("ash -c 'cc -c -DBUILD_BATCH driver-probe.c -DRESULT=47 driver-helper.c'");
  await status(0);
  assert.match(await command('file driver-probe.o'), /SubC.*object/);
  assert.match(await command('file driver-helper.o'), /SubC.*object/);
  assert.match(await command('grep M999_value driver-helper.o'), /\r\nM999_value:/);
  await status(0);
  await command('subcc -o driver-batch driver-probe.o driver-helper.o');
  await status(0);
  await command('./driver-batch');
  await status(50);
  await command("ash -c 'cc -o driver-linked driver-probe.o driver-helper.o'");
  await status(0);
  await command('./driver-linked');
  await status(50);
  await command("ash -c 'cc -DBUILD_BATCH -DRESULT=32 driver-probe.c driver-helper.o -o driver-linked'");
  await status(0);
  await command('./driver-linked');
  await status(35);
  await command("ash -c 'cc -o driver-linked driver-probe.o missing-driver.o'");
  await status(1);
  await command('./driver-linked');
  await status(35);
  await command("ash -c 'cc -c -o batch.o driver-probe.c driver-helper.c'");
  await status(2);
  await command("ash -c 'cc -S -DRESULT=32 missing-driver.c driver-helper.c'");
  await status(1);
  assert.match(await command('head -n 1 driver-helper.s'), /%include/);
  await command("ash -c 'cc -S -DRESULT=31 driver-probe.c'");
  await status(0);
  await command("ash -c 'cc -S -o driver-probe.s driver-probe.c'");
  await status(1);
  await command('mininasm -O999 -f bin -o driver-assembly driver-probe.s');
  await status(0);
  await command('chmod 755 driver-assembly');
  await status(0);
  await command('./driver-assembly');
  await status(31);
  await command("ash -c 'cc -DRESULT=47 -o ./driver-probe.c driver-probe.c'");
  await status(2);
  await command("ash -c 'cc driver-probe.c -DRESULT=47 -o driver-probe'");
  await status(0);
  await command('./driver-probe');
  await status(47);
  await command("ash -c 'cc -DRESULT=47 driver-probe.c another.c -o driver-probe'");
  await status(1);
  await command("ash -c 'cc -o driver-probe driver-probe.c'");
  await status(1);
  await command('./driver-probe');
  await status(47);

  await command('mkdir /spool/bin');
  for (const tool of ['tr', 'install', 'ar-write']) {
    await command(`cc -o /spool/bin/${tool} /usr/src/ports/extra/${tool}.c`);
    await status(0);
  }
  await command('export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/spool/bin');
  await command('cp driver-helper.o driver-long-helper.o');
  await status(0);
  await command("ash -c 'cc -c driver-unused.c'");
  await status(0);
  await command('ar q driver.a driver-long-helper.o driver-probe.o driver-unused.o');
  await status(0);
  const members = await command('ar t driver.a');
  assert.match(members, /\r\ndriver-long-helper\.o\r\ndriver-probe\.o\r\ndriver-unused\.o\r\n/);
  await command("ash -c 'cc driver.a -o driver-library'");
  await status(0);
  await command('./driver-library');
  await status(50);
  for (const directory of ['/usr/libfirst', '/usr/libsecond']) {
    await command('mkdir ' + directory);
    await status(0);
  }
  await command('ar rc support.a driver-helper.o');
  await status(0);
  await command('cp support.a /usr/libfirst/libsupport.a');
  await status(0);
  await command('cp driver-probe.c /usr/libsecond/libsupport.a');
  await status(0);
  await command("ash -c 'cc -DBUILD_BATCH -DRESULT=32 driver-probe.c -L/usr/libfirst -l support -L /usr/libsecond -o driver-library'");
  await status(0);
  await command('./driver-library');
  await status(35);
  await command("ash -c 'cc driver-probe.o -L/usr/libsecond -L/usr/libfirst -lsupport -o driver-library'");
  await status(1);
  await command("ash -c 'cc driver-probe.o -L/usr/libfirst -lmissing -o driver-library'");
  await status(1);
  await command('./driver-library');
  await status(35);
  await command('cp driver-probe.c invalid.a');
  await status(0);
  await command("ash -c 'cc invalid.a -o driver-library'");
  await status(1);
  await command('./driver-library');
  await status(35);
  await command("ash -c 'cc -c -o driver-long-helper.o driver-replace.c'");
  await status(0);
  await command('ar -cr driver.a driver-long-helper.o');
  await status(0);
  assert.match(await command('ar t driver.a'),
    /\r\ndriver-long-helper\.o\r\ndriver-probe\.o\r\ndriver-unused\.o\r\n/);
  await command('cp driver.a driver-saved.a');
  await status(0);
  await command('ar r driver.a driver-helper.o missing-entry.o');
  await status(1);
  await command('cmp -s driver.a driver-saved.a');
  await status(0);
  await command("ash -c 'cc driver.a -o driver-library'");
  await status(0);
  await command('./driver-library');
  await status(56);
  await command('mkdir /usr/libdemo');
  await status(0);
  for (const [from, to] of [['Library.mk', 'Makefile'], ['driver-lib-src.c', 'helper.c'],
    ['driver-lib-unused.c', 'unused.c'], ['driver-lib-header.h', 'support.h'],
    ['driver-lib-detail.h', 'detail.h'], ['Program.mk', 'Program.mk'],
    ['driver-linked.c', 'linked.c'], ['driver-offset.c', 'offset.c'],
    ['driver-bonus.h', 'bonus.h'], ['driver-offset.h', 'offset.h']]) {
    await command(`cp ${from} /usr/libdemo/${to}`);
    await status(0);
  }
  await command('make -C /usr/libdemo depend');
  await status(0);
  assert.match(await command('cat /usr/libdemo/.depend'), /_LIB_HEADERS\+=support\.h detail\.h/);
  assert.match(output, /#deps helper\.c : support\.h detail\.h/);
  await command('cp /usr/libdemo/.depend /usr/libdemo/depend.saved');
  await status(0);
  await command('mv /usr/libdemo/detail.h /usr/libdemo/detail.saved');
  await status(0);
  await command('make -C /usr/libdemo depend');
  await status(1);
  await command('cmp -s /usr/libdemo/.depend /usr/libdemo/depend.saved');
  await status(0);
  await command('mv /usr/libdemo/detail.saved /usr/libdemo/detail.h');
  await status(0);
  await command('sleep 2');
  await status(0);
  await command('make -C /usr/libdemo');
  await status(0);
  await command('make -q -C /usr/libdemo');
  await status(0);
  await command("ash -c 'cc driver-probe.o -L/usr/libdemo -ldemo -o driver-library'");
  await status(0);
  await command('./driver-library');
  await status(50);
  await command('make -C /usr/libdemo -f Program.mk depend');
  await status(0);
  const programDependencies = await command('cat /usr/libdemo/.program-depend');
  assert.match(programDependencies, /_BSD_HEADERS\+=linked\.c bonus\.h/);
  assert.match(programDependencies, /_BSD_HEADERS\+=offset\.c offset\.h/);
  await command('sleep 2');
  await status(0);
  await command('make -C /usr/libdemo -f Program.mk');
  await status(0);
  await command('make -q -C /usr/libdemo -f Program.mk');
  await status(0);
  await command('/usr/libdemo/linked');
  await status(50);
  await command('sleep 2');
  await status(0);
  await command("echo '#define BONUS 2' > /usr/libdemo/bonus.h");
  await status(0);
  await command('make -q -C /usr/libdemo -f Program.mk');
  await status(1);
  await command('make -C /usr/libdemo -f Program.mk');
  await status(0);
  await command('/usr/libdemo/linked');
  await status(52);
  await command('sleep 2');
  await status(0);
  await command("echo '#define OFFSET 4' > /usr/libdemo/offset.h");
  await status(0);
  await command('make -q -C /usr/libdemo -f Program.mk');
  await status(1);
  await command('make -C /usr/libdemo -f Program.mk');
  await status(0);
  await command('/usr/libdemo/linked');
  await status(56);
  await command('rm /usr/libdemo/unused.o');
  await status(0);
  await command('cp /usr/libdemo/libdemo.a /usr/libdemo/libdemo.saved');
  await status(0);
  await command('sleep 2');
  await status(0);
  await command("echo 'this is invalid C' > /usr/libdemo/detail.h");
  await status(0);
  await command('make -C /usr/libdemo');
  await status(1);
  await command('cmp -s /usr/libdemo/libdemo.a /usr/libdemo/libdemo.saved');
  await status(0);
  await command('sleep 2');
  await command('cp -f driver-lib-next.h /usr/libdemo/detail.h');
  await status(0);
  await command('make -q -C /usr/libdemo');
  await status(1);
  await command('make -C /usr/libdemo DESTDIR=/usr/lib-stage install');
  await status(0);
  await command('test ! -e /usr/libdemo/unused.o');
  await status(0);
  assert.match(await command('ar t /usr/libdemo/libdemo.a'), /\r\nhelper\.o\r\nunused\.o\r\n/);
  await command('make -q -C /usr/libdemo -f Program.mk');
  await status(1);
  await command('sleep 2');
  await status(0);
  await command('make -C /usr/libdemo -f Program.mk');
  await status(0);
  await command('make -q -C /usr/libdemo -f Program.mk');
  await status(0);
  await command('/usr/libdemo/linked');
  await status(62);
  await command("ash -c 'cc driver-probe.o -L/usr/lib-stage/usr/local/lib -ldemo -o driver-library'");
  await status(0);
  await command('./driver-library');
  await status(56);
  await command('sleep 2');
  await status(0);
  await command('touch /usr/libdemo/detail.h');
  await status(0);
  await command('make -C /usr/libdemo CFLAGS=-DLIBFLAG=9');
  await status(0);
  await command('rm /usr/libdemo/unused.o');
  await status(0);
  await command('sleep 2');
  await status(0);
  await command('touch /usr/libdemo/detail.h');
  await status(0);
  await command('make -C /usr/libdemo');
  await status(0);
  await command('test -e /usr/libdemo/unused.o');
  await status(0);
  await command('make -C /usr/libdemo clean');
  await status(0);
  await command('test ! -e /usr/libdemo/libdemo.a');
  await status(0);
  await command('test ! -e /usr/libdemo/libdemo.a.flags');
  await status(0);
  await command('make -C /usr/libdemo cleandepend');
  await status(0);
  await command('test ! -e /usr/libdemo/.depend');
  await status(0);
  await command('cp -R /usr/src/examples/autoconf /usr');
  await status(0);
  await command('cd /usr/autoconf');
  const configure = await command('/usr/bin/ash ./configure --prefix=/usr/local');
  assert.match(configure, /checking whether the C compiler .* works\.\.\. yes/);
  assert.match(configure, /checking whether the C compiler .* is a cross-compiler\.\.\. no/);
  assert.match(configure, /checking whether we are using GNU C\.\.\. no/);
  assert.match(configure, /checking how to run the C preprocessor\.\.\. \/lib\/cpp/);
  assert.match(configure, /checking for string\.h\.\.\. yes/);
  assert.match(configure, /checking for sys\/stat\.h\.\.\. yes/);
  assert.match(configure, /updating cache \.\/config\.cache/);
  await status(0);
  const reconfigure = await command('/usr/bin/ash ./configure --prefix=/usr/local');
  assert.match(reconfigure, /loading cache \.\/config\.cache/);
  assert.match(reconfigure, /checking size of int\.\.\. \(cached\) 2/);
  await status(0);
  await command('make');
  await status(0);
  await command('make DESTDIR=/usr/autoconf-stage install');
  await status(0);
  for (const program of ['./buildhello', '/usr/autoconf-stage/usr/local/bin/buildhello']) {
    assert.match(await command(program), /Configured value 286\r\nConfigured C sizes: int 2, char \* 2/);
    await status(0);
  }
} finally {
  guest.kill();
  await closed;
}

console.log('Passed: Ash compiles and preserves executables, then configures, builds, and stages the Autoconf 2.13 example.');
