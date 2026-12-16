import assert from 'node:assert/strict';
import { execFileSync, spawn, spawnSync } from 'node:child_process';
import { once } from 'node:events';
import {
  closeSync, copyFileSync, ftruncateSync, mkdtempSync, openSync,
  readFileSync, rmSync, writeFileSync, writeSync,
} from 'node:fs';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import {
  bootDosOnly, bootFlags, bootLba, bootMax, checksumOffset, checksumWords, directoryFlag, generationOffset, groupFiles, groupSectors, idOffset,
  minSpoolSectors, moveChecksumOffset, moveLba, moveMagic, netCatalogLba, netRuntimeLba,
  parentSlotOffset, parentIdOffset, recordBytes, sectorBytes, spoolDirectoryMagic, spoolWideMagic,
  priorMaxVolumeSectors, rootLba, shellBinary, shellEnd, shellLba, spoolLba, wideGroupCount, wideVolumeSectors,
} from './cf-layout.mjs';
import { overlayFiles } from './cf-repack.mjs';
import { makeZStory, storyTitle, storyLine, storySignal } from './z-story.mjs';
import { decodeUu } from './uu.mjs';
import { verifySourceCache, verifySourceCatalog } from './source-cache-test.mjs';

const [, , freedos, qemu = 'qemu-system-i386', network = '0', releaseDir] = process.argv;
assert.ok(freedos, 'Pass the FreeDOS boot floppy image');
assert.ok(network === '0' || network === '1', 'Network mode must be 0 or 1');
const net = network === '1';
const nativeServer = process.env.BSD286_TEST_NATIVE_SERVER === '1';
const nativeXtide = process.env.BSD286_TEST_NATIVE_XTIDE === '1';
const nativeNetAdmin = process.env.BSD286_TEST_NATIVE_NET_ADMIN === '1';
const nativeServerShell = process.env.BSD286_TEST_NATIVE_SERVER_SHELL === '1';
const nativeDosSplit = process.env.BSD286_TEST_NATIVE_DOS_SPLIT === '1';
const sourceCache = process.env.BSD286_TEST_SOURCE_CACHE === '1';
const splitCompiler = process.env.BSD286_TEST_DOS_SPLIT;
const sourceCatalog = process.env.BSD286_TEST_SOURCE_CATALOG === '1';
const relocateResident = process.env.BSD286_TEST_RESIDENT_RELOCATION === '1';
const nativeNetStore = nativeNetAdmin || process.env.BSD286_TEST_NATIVE_NET_STORE === '1';
const spoolPack = process.env.BSD286_TEST_SPOOLPACK === '1';
const trace = process.env.BSD286_DOS_TRACE === '1';
const ne2kBase = process.env.NE2K_BASE || '0x300';
const ne2kIrq = process.env.NE2K_IRQ || '9';
const scratch = mkdtempSync(join(tmpdir(), '286bsd-dos-cf-'));
const disk = join(scratch, 'disk.img');
const floppy = join(scratch, 'setup.img');
const imageName = net ? '286NET.IMG' : '286BSD.IMG';
const loaderName = net ? '286NET.COM' : '286DOS.COM';
const image = join(scratch, imageName);
const loader = releaseDir ? join(releaseDir, loaderName) :
  net ? 'build/286BSDCF-SPLIT.COM' : 'build/286ATVTCF-SPLIT.COM';
const bootstrapKernel = process.env.BSD286_DOS_BOOTSTRAP_KERNEL || loader;
const listing = net ? 'build/kernel-cf-split.lst' : 'build/kernel-at-vt-cf-split.lst';
const shell = net ? 'build/shell-cf-split.bin' : 'build/shell-at-cf-split.bin';
const partitionStart = 63;
const cylinders = 160;
const sectors = cylinders * 16 * 63;
const dosOffset = partitionStart * sectorBytes;
const fatImage = disk + '@@' + dosOffset;
const prompt = 'at286% ';
const diskReport = 'wdc0: ATA PIO at 0x1f0, <QEMU HARDDISK>, ' + sectors + ' sectors (LBA28)';
const fatLongName = 'FreeDOS CF build notes.txt';
const fatLongText = 'Read through the FAT16 long name';
let httpPort;
let bootCount = 0;

function run(program, args) {
  execFileSync(program, args, { stdio: ['ignore', 'inherit', 'inherit'] });
}

function textFile(name, lines) {
  const file = join(scratch, name);
  writeFileSync(file, lines.join('\r\n') + '\r\n');
  return file;
}

async function availablePort() {
  const listener = createServer().listen(0, '127.0.0.1');
  await once(listener, 'listening');
  const port = listener.address().port;
  const closed = once(listener, 'close');
  listener.close();
  await closed;
  return port;
}

async function checkHttp() {
  const response = await fetch('http://127.0.0.1:' + httpPort + '/',
    { signal: AbortSignal.timeout(10000) });
  assert.equal(response.status, 200);
  assert.equal(await response.text(), '286BSD HTTP on DOS CompactFlash\r\n');
}

async function boot(stage, check, ram = '1M', driveImage = disk, alternateSerial = false,
  networked = net) {
  const args = [
    '-machine', 'isapc', '-cpu', '486', '-m', ram, '-no-reboot',
    '-display', 'none', '-monitor', 'none',
    ...(alternateSerial ? ['-serial', 'none'] : []), '-serial', 'stdio',
    '-drive', 'file=' + driveImage + ',if=ide,format=raw', '-boot', stage ? 'a' : 'c',
  ];
  if (stage) args.push('-drive', 'file=' + floppy + ',if=floppy,format=raw');
  else if (networked) args.push('-device', `ne2k_isa,netdev=lan,iobase=${ne2kBase},irq=${ne2kIrq}`, '-netdev',
    httpPort ? 'user,id=lan,hostfwd=tcp:127.0.0.1:' + httpPort + '-:80' : 'user,id=lan,restrict=on');
  const serialLog = trace ? openSync(join(scratch, 'serial-' + ++bootCount + '.log'), 'wx') : null;
  const child = spawn(qemu, args, { stdio: ['pipe', 'pipe', 'inherit'] });
  let childError;
  child.once('error', (error) => { childError = error; });
  child.stdin.once('error', (error) => { childError ??= error; });
  const closed = new Promise((resolve) => child.once('close', resolve));
  let output = '';
  child.stdout.setEncoding('latin1');
  child.stdout.on('data', (chunk) => {
    output += chunk;
    if (serialLog !== null) {
      writeSync(serialLog, chunk, null, 'latin1');
      process.stdout.write(chunk);
    }
  });
  // A packaged server can wait through DHCP, DNS, and one SNTP retry at boot.
  const startupTimeout = networked ? 40000 : 12000;
  async function expect(fragment, waitForPrompt = true, timeout = startupTimeout) {
    const deadline = Date.now() + timeout;
    const target = JSON.stringify(fragment);
    for (;;) {
      if (output.includes(fragment) && (!waitForPrompt || output.endsWith(prompt))) return output;
      if (childError) throw childError;
      if (child.exitCode !== null || child.signalCode !== null) {
        const reason = child.signalCode ?? 'status ' + child.exitCode;
        throw new Error('QEMU exited with ' + reason + ' while waiting for ' + target + ': ' + output.slice(-1600));
      }
      if (Date.now() >= deadline) throw new Error('Waiting for ' + target + ': ' + output.slice(-1600));
      await pause(20);
    }
  }
  try {
    await check(expect, async (line, result, waitForPrompt = true, timeout) => {
      output = '';
      child.stdin.write(line + '\r');
      return expect(result, waitForPrompt, timeout ?? 12000);
    }, (bytes) => child.stdin.write(bytes));
  } finally {
    child.kill();
    await closed;
    if (serialLog !== null) closeSync(serialLog);
  }
}

function formatDisk() {
  const mbr = Buffer.alloc(sectorBytes);
  mbr.set([0x80, 1, 1, 0, 0x0e, 15, 63, cylinders - 1], 446);
  mbr.writeUInt32LE(partitionStart, 454);
  mbr.writeUInt32LE(sectors - partitionStart, 458);
  mbr.writeUInt16LE(0xaa55, 510);
  const fd = openSync(disk, 'wx');
  try {
    ftruncateSync(fd, sectors * sectorBytes);
    writeSync(fd, mbr);
  } finally {
    closeSync(fd);
  }
  run('mformat', ['-i', fatImage, '-T', String(sectors - partitionStart),
    '-h', '16', '-s', '63', '-c', '4', '-H', String(partitionStart), '::']);
}

function fragmentImage() {
  const bytes = readFileSync(disk);
  const reserved = bytes.readUInt16LE(dosOffset + 14);
  const tables = bytes[dosOffset + 16];
  const tablesBytes = bytes.readUInt16LE(dosOffset + 22) * sectorBytes;
  const firstTable = dosOffset + reserved * sectorBytes;
  const entries = bytes.readUInt16LE(dosOffset + 17);
  const root = firstTable + tables * tablesBytes;
  const data = root + 32 * entries;
  const clusterSectors = bytes[dosOffset + 13];
  const clusterBytes = clusterSectors * sectorBytes;
  const storage = (cluster) => data + (cluster - 2) * clusterBytes;
  const link = (cluster) => bytes.readUInt16LE(firstTable + 2 * cluster);
  function setLink(cluster, next) {
    for (let table = 0; table < tables; table++) {
      bytes.writeUInt16LE(next, firstTable + table * tablesBytes + 2 * cluster);
    }
  }
  let entry = root;
  const shortName = imageName.replace('.', '  ');
  while (entry < data && bytes.toString('ascii', entry, entry + 11) !== shortName) entry += 32;
  assert.ok(entry < data, 'Missing ' + imageName + ' directory entry');
  const imageBytes = bytes.readUInt32LE(entry + 28);
  assert.equal(imageBytes, readFileSync(image).length);
  let cluster = bytes.readUInt16LE(entry + 26);
  const chain = [];
  while (cluster > 1 && cluster < 0xfff0) {
    chain.push(cluster);
    cluster = link(cluster);
    assert.ok(chain.length <= imageBytes / clusterBytes, 'Cyclic fixture image chain');
  }
  assert.ok(cluster >= 0xfff8);
  assert.equal(chain.length * clusterBytes, imageBytes);
  let free = Math.floor((bytes.length - data) / clusterBytes) + 1;
  const shellIndex = Math.floor((shellLba + 8) / clusterSectors);
  const spoolIndices = new Set();
  for (let group = 0; group < wideGroupCount; group++) {
    const directory = spoolLba + group * groupSectors;
    spoolIndices.add(Math.floor(directory / clusterSectors));
    spoolIndices.add(Math.floor((directory + 1) / clusterSectors));
  }
  const spoolFragments = [];
  for (const index of new Set([shellIndex, ...spoolIndices])) {
    const old = chain[index];
    while (link(free) !== 0) free--;
    assert.ok(storage(free) / sectorBytes >= 0x10000, 'Expected a high LBA');
    bytes.copy(bytes, storage(free), storage(old), storage(old) + clusterBytes);
    setLink(chain[index - 1], free);
    setLink(free, link(old));
    setLink(old, 0);
    chain[index] = free;
    if (spoolIndices.has(index)) spoolFragments.push(storage(free));
    free--;
  }
  writeFileSync(disk, bytes);
  return { bytes, clusterBytes, storage, chain, spoolFragments, setLink };
}

async function checkDosReclaim(constrained) {
  const testCompilerOn286 = Boolean(process.env.BSD286_BOOT_DOSBOX);
  const resident = join(scratch, 'HOLDMEM.COM');
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'C:\\HOLDMEM.COM', 'echo DOS RESERVED 344 KIB',
    'C:\\' + loaderName + ' /B:9600',
  ]);
  // mov dx, 5600h; mov ax, 3100h; int 21h: keep 344 KiB resident in DOS.
  writeFileSync(resident, Buffer.of(0xba, 0x00, 0x56, 0xb8, 0, 0x31, 0xcd, 0x21));
  const files = [startup, resident];
  if (testCompilerOn286) {
    files.push(textFile('KNR.C', [
      'static int add(s,n)',
      '    register const char *s;',
      '    short int n;',
      '{return (unsigned char)s[0]+n;}',
      'int main(void){',
      '    if (add("B",(unsigned char)257)!=67) return 1;',
      '    puts("native K&R program ran on the 286");',
      '    return 0;',
      '}',
    ]));
  }
  run('mcopy', ['-o', '-i', constrained + '@@' + dosOffset, ...files, '::']);
  const marker = 'vm0: process arenas in reclaimed DOS memory';
  await boot(false, async (expect, commandLine) => {
    await expect('DOS RESERVED 344 KIB');
    await expect(marker);
    await expect('disk0: CF snapshots mounted on /tmp and homes');
    await commandLine('meminfo', 'KiB conventional (reclaimed DOS)');
    await commandLine('cc -o /spool/reclaimed-hello hello.c', 'cc: wrote /spool/reclaimed-hello');
    await commandLine('/spool/reclaimed-hello', '\r\nHello from the 80286.\r\n');
    await commandLine('write /root/reclaimed saved in reclaimed DOS memory', prompt);
    await commandLine('halt', 'System halted', false);
  }, '1M', constrained);
  await boot(false, async (expect, commandLine) => {
    await expect(marker);
    await commandLine('cat /root/reclaimed', '\r\nsaved in reclaimed DOS memory\r\n');
    if (testCompilerOn286) {
      await commandLine('write /root/rc.local cc -o /spool/knr286 /mnt/dos/KNR.C', prompt);
      await commandLine('append /root/rc.local /spool/knr286', prompt);
    }
    await commandLine('halt', 'System halted', false);
  }, '1M', constrained);
  console.log('Passed: after DOS reserves 344 KiB, 286BSD runs native programs and saves home files across reboot.');

  if (testCompilerOn286) {
    bootDos286(constrained, ['DOS RESERVED 344 KIB', marker, 'cc: wrote /spool/knr286', 'native K&R program ran on the 286']);
    console.log('Passed: DOSBox-X boots FreeDOS and builds and runs a K&R program on the 286 CPU with reclaimed DOS memory.');
  }
}

function bootDos286(driveImage, markers, finalPrompt = prompt) {
  const dosbox = process.env.BSD286_BOOT_DOSBOX;
  const output = join(scratch, 'dosbox-serial.log');
  const trial = spawnSync(dosbox, [
    '-defaultconf', '-nogui', '-nomenu', '-fastlaunch', '-set', 'cputype=286',
    '-set', 'core=normal', '-set', 'memsize=1', '-set', 'cycles=fixed 18000',
    '-set', 'sbtype=none', '-set', 'mididevice=none', '-set', 'serial1=file file:' + output,
    '-c', 'imgmount 2 "' + driveImage + '" -t hdd -fs none -size 512,63,16,128 -ide 1m',
    '-c', 'boot -l c', '-time-limit', '20',
  ], { encoding: 'utf8', timeout: 35000, env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' } });
  assert.equal(trial.status, 0, trial.error?.message ?? trial.stderr);
  const serial = readFileSync(output, 'ascii');
  for (const marker of [...markers, finalPrompt]) assert.ok(serial.includes(marker), serial);
}

async function setupDos() {
  formatDisk();
  copyFileSync(freedos, floppy);
  const command = join(scratch, 'COMMAND.COM');
  run('mcopy', ['-i', floppy, '::FREEDOS/BIN/COMMAND.COM', command]);
  const config = textFile('FDCONFIG.SYS', [
    'SHELL=\\FREEDOS\\BIN\\COMMAND.COM \\FREEDOS\\BIN /E:2048 /P=\\FDAUTO.BAT',
  ]);
  const setup = textFile('FDAUTO.BAT', [
    '@echo off', 'CTTY COM1', 'A:\\FREEDOS\\BIN\\FDISK.EXE /MBR',
    'A:\\FREEDOS\\BIN\\SYS.COM A: C:', 'echo DOS SETUP COMPLETE',
  ]);
  run('mcopy', ['-o', '-i', floppy, command, config, setup, '::']);
  await boot(true, async (expect) => {
    await expect('System transferred.', false);
    await expect('DOS SETUP COMPLETE', false);
  });
  if (releaseDir) {
    copyFileSync(join(releaseDir, imageName), image);
  } else {
    run(process.execPath, ['tools/mkbuilddisk.mjs', '--cf-wide', image, loader, listing, shell,
      ...(net ? [] : ['build/shell-cf-split.bin'])]);
  }
}

async function checkSourceCache() {
  assert.ok(net && releaseDir, 'Pass the optional DOS source cache build directory');
  run('mcopy', ['-i', fatImage, image, '::']);
  run('mcopy', ['-i', fatImage, 'build/286BSDCF-SPLIT.COM', '::STOCK.COM']);
  run('mcopy', ['-i', fatImage, loader, '::CACHED.COM']);
  const probe = async (variant, ram, commands) => {
    const startup = textFile('AUTOEXEC.BAT', [
      '@echo off', 'CTTY COM1', `C:\\${variant.toUpperCase()}.COM /B:9600 /I:${imageName}`,
    ]);
    run('mcopy', ['-o', '-i', fatImage, startup, '::']);
    const transcript = [];
    await boot(false, async (expect, commandLine) => {
      await expect('rootfs: ' + imageName + ' on DOS CF');
      for (const command of commands) transcript.push(await commandLine(command, prompt));
    }, ram, disk, false, false);
    console.log(`Booted the ${variant} DOS loader with ${ram} RAM`);
    return transcript.join('\n');
  };
  if (sourceCatalog) await verifySourceCatalog(probe, readFileSync(image));
  else await verifySourceCache(probe);
}

async function checkDosSplit() {
  assert.ok(net && releaseDir, 'Pass the FreeDOS split server build directory');
  const { values } = shellBinary(readFileSync('build/shell-cf-split.bin'));
  const text = 16 * 1024;
  const data = 1024;
  const residentKiB = Math.floor((2 * values.get('native_exec_heap_origin') + text + data) / 1024);
  const spin = Buffer.alloc(8 + text);
  spin.writeUInt16LE(0x286c, 0);
  spin.writeUInt16LE(text, 2);
  spin.writeUInt16LE(0x8000 | data, 4);
  spin.writeUInt16LE(values.get('native_exec_heap_tag'), 6);
  spin.set([0xeb, 0xfe], 8); // Remain runnable until the shell kills this job.
  const fixture = join(scratch, 'split-test');
  writeFileSync(fixture, spin);
  run(process.execPath, ['tools/cfspool.mjs', 'put', image, 'split-test', fixture]);
  const maxImage = values.get('native_exec_split_image_bytes');
  const origin = values.get('native_exec_heap_origin');
  const maxSource = join(scratch, 'maxsplit.s');
  const maxProgram = join(scratch, 'MAXSPLIT.COM');
  writeFileSync(maxSource, [
    'bits 16', 'cpu 286', `org ${origin - 8}`,
    `dw 0x286c, text_end - entry, 0x8000 | (file_end - text_end), ${values.get('native_exec_heap_tag')}`,
    'entry:', 'cmp byte [cs:text_end - 1], 0x67', 'jne failed',
    `cmp byte [${origin} + file_end - text_end - 1], 0xa7`, 'jne failed',
    'mov ax, 42', 'ret', 'failed:', 'mov ax, 1', 'ret',
    'times 57343 - ($ - entry) db 0', 'db 0x67', 'text_end:',
    `times ${maxImage - 8 - 57344 - 1} db 0`, 'db 0xa7', 'file_end:', '',
  ].join('\n'));
  run(process.env.NASM || 'nasm', ['-f', 'bin', '-o', maxProgram, maxSource]);
  const maxBytes = readFileSync(maxProgram);
  assert.equal(maxBytes.length, 65535);
  run(process.execPath, ['tools/cfspool.mjs', 'put', image, 'maxsplit', maxProgram]);
  const input = join(scratch, 'binary-input');
  writeFileSync(input, Buffer.of(0, 255, 13, 10));
  run(process.execPath, ['tools/cfspool.mjs', 'put', image, 'binary-input', input]);
  const loop = join(scratch, 'load-loop.sh');
  writeFileSync(loop, 'echo load-loop-started\nwhile true; do\ntrue\ndone\n');
  run(process.execPath, ['tools/cfspool.mjs', 'put', image, 'load-loop.sh', loop]);
  const driverSources = {
    'foreground-tree.c': [
      'int main(void) {',
      '    if (fork() == 0) {',
      '        if (fork() == 0) {',
      '            puts("foreground tree ready");',
      '            while (1) {}',
      '        }',
      '        while (1) {}',
      '    }',
      '    while (1) {}',
      '    return 0;',
      '}',
    ],
    'driver-main.c': [
      '#include <driver.h>', 'int driver_M999_helper(void);', 'static int delta = 39;',
      'int main(void) { return delta + driver_M999_helper() + BASE + FROM_HEADER; }',
    ],
    'driver-helper.c': ['static int delta = 1;', 'int driver_M999_helper(void) { return delta; }'],
    'driver.h': ['#define FROM_HEADER 1'],
    'driver-invalid.c': ['#error invalid driver source'],
    'driver-split.c': [
      '#include <driver.h>', 'int driver_M999_helper(void);',
      'static char storage[20000];', 'static int value = 39;',
      'int main(void) {',
      '    if (storage[19999]) return 1;',
      '    storage[19999] = value;',
      '    return storage[19999] + driver_M999_helper() + BASE + FROM_HEADER;',
      '}',
    ],
    'driver-overflow.c': ['char extra[12768];'],
  };
  for (const [name, lines] of Object.entries(driverSources)) {
    const source = join(scratch, name);
    writeFileSync(source, lines.join('\n') + '\n');
    run(process.execPath, ['tools/cfspool.mjs', 'put', image, name, source]);
  }
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600',
  ]);
  run('mcopy', ['-i', fatImage, loader, '::' + loaderName]);
  run('mcopy', ['-i', fatImage, startup, image, maxProgram, '::']);
  await boot(false, async (expect, commandLine, write) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await expect('CF snapshots mounted on /tmp and homes');
    await commandLine('w', 'root');
    await commandLine('uptime', 'load averages: 0.00 0.00 0.00');
    write('sh /usr/load-loop.sh\r');
    await expect('\r\nload-loop-started\r\n', false);
    await pause(5500);
    write(Buffer.of(3));
    await expect(prompt);
    const load = await commandLine('uptime', 'load averages:');
    assert.ok(Number(load.match(/load averages: (\d+\.\d+)/)?.[1]) > 0, load);
    await commandLine('cc -o /usr/tree-probe /usr/foreground-tree.c', 'cc: wrote /usr/tree-probe');
    write('/usr/tree-probe\r');
    await expect('\r\nforeground tree ready\r\n', false);
    write(Buffer.of(3));
    await expect(prompt);
    await commandLine('echo $?', '\r\n130\r\n');
    assert.doesNotMatch(await commandLine('ps -ax', prompt), /tree-probe/);
    console.log('Ctrl-C stopped the foreground process and both descendants.');
    await checkSplitResident(commandLine, residentKiB);
    await commandLine('file /usr/bin/subc', 'separate instruction and data segments');
    if (process.env.BSD286_TEST_DOS_TOOLCHAIN === '1') {
      await commandLine("ash -c 'command -v cc'", '\r\n/usr/bin/cc\r\n');
      await commandLine("ash -c 'cc -M /usr/src/ports/subc/sample.c'",
        '\r\nsample.o: /usr/src/ports/subc/sample.c');
      await commandLine("ash -c 'cc -o /usr/dos-toolchain /usr/src/ports/subc/sample.c'", prompt);
      await commandLine('echo $?', '\r\n0\r\n');
      await commandLine('/usr/dos-toolchain', '\r\nSubC compiled this structure on 286BSD\r\n');
      await commandLine('echo $?', '\r\n42\r\n');
      console.log('Passed: Ash, cc, and mininasm built and ran a program after the FreeDOS launch.');
    }
    await commandLine('mkdir -p /usr/tmp', prompt);
    await commandLine('cp -R /usr/src/ports/subc /usr/tmp', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('cd /usr/tmp/subc', prompt);
    await commandLine('cp /usr/bin/subc .', prompt);
    await commandLine('make -f SubCmakefile rebuild', 'as: wrote subc.new', true, 240000);
    await commandLine('echo $?', '\r\n0\r\n');
    await checkSplitCompiler(commandLine, './subc.new');
    await commandLine('./subc.new /usr/src/freebsd-2.2.8/usr.bin/file2c/file2c.c > file2c.s', prompt);
    await commandLine('as -O -b -o file2c file2c.s', 'as: wrote file2c');
    await commandLine("./file2c 'static char bytes[] = {' '};' < /usr/binary-input",
      '\r\nstatic char bytes[] = {\r\n0,255,13,10\r\n};\r\n');
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('mkdir "driver headers"', prompt);
    await commandLine('man -w 1 subcc', '\r\n/usr/share/man/man1/subcc.1\r\n');
    await commandLine('cp /usr/driver.h "driver headers/driver.h"', prompt);
    await commandLine('cp /usr/driver-main.c "driver main.c"', prompt);
    await commandLine('subcc -o "linked example" -D BASE=1 -I "driver headers" "driver main.c" /usr/driver-helper.c',
      'as: wrote linked example');
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('"./linked example"', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    await commandLine('subcc -o "linked example" /usr/driver-invalid.c', 'invalid driver source');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('"./linked example"', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    await commandLine('subcc -c -DBASE=1 -I "driver headers" "driver main.c"', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('head -n 1 "driver main.o"', '\r\n; 286BSD SubC object 1\r\n');
    await commandLine('file "driver main.o"', '\r\ndriver main.o: 286BSD SubC link object\r\n');
    await commandLine("cp /usr/driver-main.c 'driver $literal.c'", prompt);
    await commandLine("subcc -c -DBASE=1 -I 'driver headers' -o dollar.o 'driver $literal.c'", prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('file dollar.o', '\r\ndollar.o: 286BSD SubC link object\r\n');
    await commandLine('subcc -c -o helper.o /usr/driver-helper.c', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('subcc -o "linked objects" "driver main.o" helper.o', 'as: wrote linked objects');
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('"./linked objects"', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    await commandLine('write wrong.o invalid object', prompt);
    await commandLine('subcc -o "linked objects" wrong.o', 'wrong.o is not a SubC object');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('"./linked objects"', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    await commandLine('subcc -msplit -DBASE=1 -I "driver headers" -o "split program" /usr/driver-split.c /usr/driver-helper.c',
      'as: wrote split program');
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('file "split program"', 'separate instruction and data segments');
    await commandLine('size "split program"', ' 20000  split program');
    await commandLine('"./split program"', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    await commandLine('subcc -msplit -DBASE=1 -I "driver headers" -o "split program" /usr/driver-split.c /usr/driver-helper.c /usr/driver-overflow.c',
      'resb 32767 - (subc_data_end - SUBC_DATA_BASE)');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('"./split program"', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    await commandLine('subcc -msplit -c -DBASE=1 -I "driver headers" -o "split main.o" /usr/driver-split.c', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('file "split main.o"', '\r\nsplit main.o: 286BSD SubC split link object\r\n');
    await commandLine('subcc -msplit -c -o split-helper.o /usr/driver-helper.c', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('subcc -msplit -o split-objects "split main.o" split-helper.o', 'as: wrote split-objects');
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('cmp "split program" split-objects', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('subcc -msplit -o split-objects "split main.o" helper.o', 'helper.o uses a different segment model');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('./split-objects', prompt);
    await commandLine('echo $?', '\r\n42\r\n');
    const work = await commandLine("find /usr/tmp -name '.subcc.*'", prompt);
    assert.doesNotMatch(work, /\r\n\/usr\/tmp\/\.subcc\./);
    await commandLine('vmstat -s', '0 ATA transfer errors');
  }, '8M', disk, false, true);
  await boot(false, async (expect, commandLine) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await expect('CF snapshots mounted on /tmp and homes');
    const memory = await commandLine('meminfo', 'Extended memory:     2048 KiB');
    assert.doesNotMatch(memory, /Assembler scratch:/);
    await checkSplitResident(commandLine, residentKiB);
    await commandLine('mkdir -p /usr/tmp/subc-compact', prompt);
    await commandLine('cd /usr/tmp/subc-compact', prompt);
    await commandLine('cp /usr/src/ports/subc/sample.c /usr/src/ports/subc/subc-286.inc .', prompt);
    await checkSplitCompiler(commandLine, '/usr/bin/subc');
    for (const path of ['/usr/maxsplit', '/mnt/dos/MAXSPLIT.COM']) {
      await commandLine(path, prompt);
      await commandLine('echo $?', '\r\n42\r\n');
      for (const [option, offset] of [['-b 1', -512], ['-b -1', -512],
        ['-c -512', -512], ['-b +128', 65024], ['-b +8388608', maxBytes.length]]) {
        const sum = execFileSync('cksum', [], { input: maxBytes.subarray(offset), encoding: 'ascii' }).trim();
        await commandLine(`tail ${option} ${path} | cksum`, '\r\n' + sum + '\r\n');
      }
    }
    await commandLine('tail -b 8388608 /usr/maxsplit', 'usage: head');
    await commandLine('echo $?', '\r\n1\r\n');
    const sum = execFileSync('cksum', [], { input: Buffer.alloc(513), encoding: 'ascii' }).trim();
    await commandLine('head -c 1025 /dev/zero | tail -b +2 | cksum', '\r\n' + sum + '\r\n');
    await commandLine('vmstat -s', '0 ATA transfer errors');
  }, '3M', disk, false, true);
  console.log('Passed: SubC rebuilt from the files shipped on the FreeDOS CF image.');
  console.log('Passed: SubC compiled and top counted split text with 2 MiB of extended RAM.');
  console.log('Passed: a 65,535-byte split program ran from both writable CF and DOS FAT.');
  console.log('Passed: tail counts 512-byte blocks from either end of CF files, FAT files and pipelines.');
}

async function checkSplitResident(command, residentKiB) {
  await command('/usr/split-test &', prompt);
  const top = await command('top -b', prompt);
  const job = top.match(/^\s*(\d+)\s+root\s+RUN\s+(\d+)K\s+(\d+)K[^\r\n]*\bsplit-test\r?$/m);
  assert.ok(job, top);
  assert.equal(Number(job[2]), residentKiB);
  assert.equal(Number(job[3]), residentKiB);
  await command('kill -9 ' + job[1], prompt);
}

async function checkSplitCompiler(command, compiler) {
  await command('file ' + compiler, 'separate instruction and data segments');
  await command(compiler + ' sample.c > sample.s', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('as -O -b -o sample sample.s', 'as: wrote sample');
  await command('./sample', 'SubC compiled this structure on 286BSD');
  await command('echo $?', '\r\n42\r\n');
}

async function checkNativeKernel() {
  assert.ok(!net || nativeServer, 'Only the server kernel can build on a server image');
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600',
  ]);
  run('mcopy', ['-i', fatImage, loader, '::' + loaderName]);
  run('mcopy', ['-i', fatImage, startup, image, '::']);
  let target = 'native-kernel-vt';
  let outputName = 'kernel.com';
  if (nativeXtide) {
    target = 'native-kernel-xtide';
    outputName = 'xtide.com';
  } else if (nativeServer) {
    target = 'native-kernel-net';
    outputName = '286net.com';
  }
  const makefile = nativeNetStore ? 'Makefile.net' : 'Makefile.at';
  const flags = nativeNetStore && nativeXtide ? ' NET_FLAGS="-DCF_XTIDE=1 -DNE2K_BASE=0x320"' : '';
  if (nativeNetStore) {
    assert.ok(nativeServer || nativeXtide, 'Network runtime requires a server kernel target');
    target = nativeNetAdmin ? 'native-kernel-admin' : 'native-kernel';
    outputName = '286net.com';
  }
  await boot(false, async (expect, commandLine) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await commandLine('srcmount', 'Mounted read-only /usr/src overlay');
    if (nativeNetStore) {
      await commandLine('mkdir /spool/net-build', prompt);
      await commandLine('cd /spool/net-build', prompt);
      await commandLine("sed 's/push byte 10/push byte 33/' /usr/src/sys/kern/runtime.inc > runtime.inc", prompt);
      await commandLine('echo $?', '\r\n0\r\n');
    }
    if (nativeNetAdmin) {
      await commandLine('echo nop > uname.inc', prompt);
      await commandLine('cat /usr/src/sys/kern/uname.inc >> uname.inc', prompt);
      await commandLine('make -f /usr/src/sys/kern/Makefile.net native-admin',
        'differ: byte ', true, 120000);
      await commandLine('echo $?', '\r\n1\r\n');
      await commandLine("sed 's/BSD_VERSION_SUFFIX,0/\" #0: AT CUSTOM!\",0/' /usr/src/sys/kern/uname.inc > uname.inc", prompt);
      await commandLine('echo $?', '\r\n0\r\n');
    }
    const result = await commandLine('make -f /usr/src/sys/kern/' + makefile + flags + ' ' + target,
      prompt, true, nativeServer || nativeXtide ? 900000 : 120000);
    assert.ok(result.includes('as: wrote /spool/' + outputName), result);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('halt', 'System halted', false);
  }, nativeNetStore ? '8M' : net ? '3M' : '1M');

  const rawVolume = join(scratch, 'native-volume.img');
  const native = join(scratch, 'NATIVE.COM');
  run('mcopy', ['-i', fatImage, '::' + imageName, rawVolume]);
  run(process.execPath, ['tools/cfspool.mjs', 'get', rawVolume, outputName, native]);
  const binary = readFileSync(native);
  const size = binary.length;
  assert.ok(size > 32767 && size <= 0xff00, 'Invalid DOS COM size: ' + size);
  const netStore = join(scratch, '286NET.RT');
  const netAdmin = join(scratch, '286NET.OVL');
  let archiveSum;
  // External runtime builds load their companion files from FreeDOS.
  if ((nativeServer || nativeXtide) && !nativeNetStore)
    assert.ok(size <= bootMax * sectorBytes, 'Rebuilt server kernel exceeds the CF boot area');
  if (nativeNetStore) {
    run(process.execPath, ['tools/cfspool.mjs', 'get', rawVolume, '286net.rt', netStore]);
    archiveSum = rebuiltArchiveSum(netStore);
  }
  if (nativeNetAdmin) {
    run(process.execPath, ['tools/cfspool.mjs', 'get', rawVolume, '286net.ovl', netAdmin]);
    assert.ok(readFileSync(netAdmin).includes('AT CUSTOM!'), 'Server administration overlay is missing the edit');
  }
  if (nativeXtide) {
    assert.ok(binary.includes('wdc0: XTIDE PIO at 0x300, '), 'XTIDE disk report is missing');
    assert.ok(binary.includes('ne0: NE2000 at 0x320, '), 'XTIDE network port report is missing');
    console.log('Passed: the guest assembled a ' + size + '-byte XTIDE loader for DOS.');
    return;
  }
  textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'echo LAUNCHING NATIVE KERNEL', 'C:\\NATIVE.COM /B:9600',
  ]);
  run('mcopy', ['-o', '-i', fatImage, native, startup, '::']);
  const bootImage = nativeServer ? '286NET.IMG' : imageName;
  if (nativeServer && !net) {
    const serverImage = releaseDir ? join(releaseDir, bootImage) : join(scratch, bootImage);
    if (!releaseDir) {
      run(process.execPath, ['tools/mkbuilddisk.mjs', '--cf-wide', serverImage,
        'build/286BSDCF-SPLIT.COM', 'build/kernel-cf-split.lst', 'build/shell-cf-split.bin']);
    }
    run('mcopy', ['-i', fatImage, serverImage, '::']);
  }
  const mounted = 'rootfs: ' + bootImage + ' on DOS CF';
  if (nativeNetStore) {
    const checkRecovery = () => boot(false, async (expect) => {
      const report = await expect('CF shell unavailable.', false);
      assert.match(report, /286NET\.RT missing or unreadable/);
    });
    await checkRecovery();
    const shortStore = join(scratch, 'short.rt');
    writeFileSync(shortStore, readFileSync(netStore).subarray(0, 128));
    run('mcopy', ['-i', fatImage, shortStore, '::286NET.RT']);
    await checkRecovery();
    run('mcopy', ['-o', '-i', fatImage, netStore, '::286NET.RT']);
  }
  if (nativeNetAdmin) {
    const checkRejected = () => boot(false, async (expect, commandLine) => {
      await expect(mounted);
      await commandLine('uname -v', 'Cannot load CF command');
      await commandLine('echo $?', '\r\n1\r\n');
      await commandLine('echo shell-ok', '\r\nshell-ok\r\n');
    }, '1M', disk, false, true);
    await checkRejected();
    const damaged = join(scratch, 'bad.ovl');
    const overlay = readFileSync(netAdmin);
    overlay[0] ^= 1;
    writeFileSync(damaged, overlay);
    run('mcopy', ['-i', fatImage, damaged, '::286NET.OVL']);
    await checkRejected();
    run('mcopy', ['-o', '-i', fatImage, netAdmin, '::286NET.OVL']);
  }
  await boot(false, async (expect, commandLine) => {
    await expect('LAUNCHING NATIVE KERNEL');
    await expect(mounted);
    await commandLine('dmesg', diskReport);
    await commandLine('meminfo', nativeServer ? 'Process arenas:' : 'Assembler scratch:   1024 KiB extended');
    if (nativeNetAdmin) await commandLine('uname -v', '#0: AT CUSTOM!\r\n');
    await commandLine('cc -o /spool/check hello.c', 'cc: wrote /spool/check');
    const hello = nativeNetStore ? '\r\nHello from the 80286.!' : '\r\nHello from the 80286.\r\n';
    await commandLine('/spool/check', hello);
    if (archiveSum) await commandLine('cksum /lib/libc.a', '\r\n' + archiveSum + ' /lib/libc.a\r\n');
    if (nativeServer) {
      await commandLine('mkdir /spool/www', prompt);
      await commandLine('write /spool/www/index.html 286BSD HTTP on DOS CompactFlash', prompt);
      await checkHttp();
    }
    await commandLine('halt', 'System halted', false);
  }, nativeServer ? '1M' : '3M', disk, false, nativeServer);
  console.log('Passed: FreeDOS launched the ' + size + '-byte guest-assembled kernel, which compiled and ran a C program.');
  if (net) console.log('Passed: the 286BSD server assembled its own loader from source.');
  if (nativeServer) console.log('Passed: the guest-built server served its CF page through NE2000 HTTP.');
  if (nativeNetStore) console.log('Passed: the server ran the edited runtime and exposed the matching libc archive.');
  if (nativeNetAdmin) console.log('Passed: the server loaded its edited administration overlay and rejected missing or damaged copies.');
  if (process.env.BSD286_BOOT_DOSBOX) {
    bootDos286(disk, ['LAUNCHING NATIVE KERNEL', mounted]);
    console.log('Passed: DOSBox-X boots the guest-assembled kernel with the 286 CPU selected.');
  }
}

function spoolCheckFixtures(image) {
  const compact = readFileSync(image).subarray(0, minSpoolSectors * sectorBytes);
  const directoryAt = spoolLba * sectorBytes;
  const fixtures = [];
  function add(name, edit) {
    const bytes = Buffer.from(compact);
    const bank = bytes.subarray(directoryAt, directoryAt + sectorBytes);
    spoolDirectoryMagic.copy(bank);
    bank.writeUInt16LE(0, checksumOffset);
    bank.writeUInt16LE(checksumWords(bank), checksumOffset);
    edit(bytes, bank);
    const path = join(scratch, name);
    writeFileSync(path, bytes);
    fixtures.push({ name, path, bytes });
  }
  function record(bank, slot, name, parent = 0) {
    const at = slot * recordBytes;
    bank.write(name, at, 'ascii');
    bank.writeUInt16LE(slot, at + idOffset);
    bank[at + parentSlotOffset] = parent ? parent | directoryFlag : 0;
    bank.writeUInt16LE(parent, at + parentIdOffset);
    bank.writeUInt16LE(0, checksumOffset);
    bank.writeUInt16LE(checksumWords(bank), checksumOffset);
  }
  add('FALLBACK.IMG', (bytes, bank) => {
    bank.copy(bytes, directoryAt + sectorBytes);
    bank[0] ^= 1;
  });
  add('BADBOOT.IMG', (bytes) => { bytes[bootLba * sectorBytes + 16] = 0; });
  add('BADCODE.IMG', (bytes) => { bytes[(bootLba + 1) * sectorBytes + 16] ^= 1; });
  add('BADBANK.IMG', (bytes, bank) => { bank[checksumOffset] ^= 1; });
  add('ORPHAN.IMG', (bytes, bank) => { record(bank, 1, 'orphan', 2); });
  add('CYCLE.IMG', (bytes, bank) => { record(bank, 1, 'cycle', 1); });
  add('DUPE.IMG', (bytes, bank) => {
    record(bank, 1, 'same');
    record(bank, 2, 'same');
  });
  return fixtures;
}

async function checkSpoolExport() {
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600',
  ]);
  const input = Buffer.from(Array.from({ length: 65535 }, (_, index) => (index * 17 + (index >>> 8)) & 255));
  const inputFile = join(scratch, 'INPUT.BIN');
  writeFileSync(inputFile, input);
  run('mcopy', ['-i', fatImage, loader, '::' + loaderName]);
  run('mcopy', ['-i', fatImage, image, startup, inputFile, '::']);
  await boot(false, async (expect, commandLine) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await commandLine('srcmount', 'Mounted read-only /usr/src overlay');
    await commandLine('as -O -I /usr/src/sys/kern -I /usr/src/ports -b -o /spool/spoolget.com /usr/src/ports/spoolget.s',
      'as: wrote /spool/spoolget.com', true, 90000);
    await commandLine('cc -o /spool/hello hello.c', 'cc: wrote /spool/hello');
    await commandLine('/spool/hello', '\r\nHello from the 80286.\r\n');
    await commandLine('mkdir /spool/export', prompt);
    await commandLine('cp /mnt/dos/INPUT.BIN "/spool/export/Nested data.bin"', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    if (spoolPack) {
      await commandLine('sh /usr/src/sys/kern/rebuild-shell.sh language', 'run a full shell rebuild first');
      await commandLine('echo $?', '\r\n1\r\n');
      console.log('Rebuilding the workstation shell and kernel in 286BSD.');
      const rebuild = await commandLine('sh /usr/src/sys/kern/rebuild-shell.sh', prompt, true, 900000);
      assert.match(rebuild, /as: wrote \/spool\/shell\.bin/);
      await commandLine('echo $?', '\r\n0\r\n');
      const editor = await commandLine('cksum /spool/editor.ovl', prompt);
      const pipeline = await commandLine('cksum /spool/pipeline.ovl', prompt);
      await commandLine('mkdir /spool/local', prompt);
      await commandLine('cd /spool/local', prompt);
      await commandLine("sed 's/missing command in a list/empty command in a list/' /usr/src/sys/kern/pipeline-overlay.inc > pipeline-overlay.inc", prompt);
      await commandLine('echo $?', '\r\n0\r\n');
      await commandLine("sed 's/16-bit protected mode/16-bit protected mode, local build/' /usr/src/sys/kern/kernel.asm > kernel.asm",
        prompt, true, 120000);
      await commandLine('echo $?', '\r\n0\r\n');
      const local = await commandLine('sh /usr/src/sys/kern/rebuild-shell.sh pipeline', prompt, true, 360000);
      assert.match(local, /as: wrote \/spool\/pipeline\.sym/);
      assert.match(local, /as: wrote \/spool\/shell\.bin/);
      assert.doesNotMatch(local, /as: wrote \/spool\/editor\.sym/);
      await commandLine('echo $?', '\r\n0\r\n');
      assert.equal(await commandLine('cksum /spool/editor.ovl', prompt), editor);
      assert.notEqual(await commandLine('cksum /spool/pipeline.ovl', prompt), pipeline);
      await commandLine("sed 's/worker_empty db 0/worker_empty db 0,0/' /usr/src/sys/kern/runtime.inc > runtime.inc", prompt);
      await commandLine('echo $?', '\r\n0\r\n');
      await commandLine('make -f /usr/src/sys/kern/Makefile.sh linked-store',
        'Runtime layout differs from the installed image', true, 120000);
      await commandLine('echo $?', '\r\n1\r\n');
      await commandLine("sed 's/push byte 10/push byte 33/' /usr/src/sys/kern/runtime.inc > runtime.inc", prompt);
      await commandLine('echo $?', '\r\n0\r\n');
      const link = await commandLine('make -f /usr/src/sys/kern/Makefile.sh native-linked-kernel-vt',
        prompt, true, 600000);
      assert.match(link, /as: wrote \/spool\/linked-kernel\.com/);
      await commandLine('echo $?', '\r\n0\r\n');
    }
    await commandLine('halt', 'System halted', false);
  }, spoolPack ? '8M' : '1M');

  const saved = join(scratch, 'after-build.img');
  const extractor = join(scratch, 'SPOOLGET.COM');
  const program = join(scratch, 'before-export.bin');
  run('mcopy', ['-i', fatImage, '::' + imageName, saved]);
  run(process.execPath, ['tools/cfspool.mjs', 'get', saved, 'spoolget.com', extractor]);
  run(process.execPath, ['tools/cfspool.mjs', 'get', saved, 'hello', program]);

  const pending = readFileSync(saved);
  const journal = pending.subarray(moveLba * sectorBytes, (moveLba + 1) * sectorBytes);
  journal.fill(0);
  moveMagic.copy(journal);
  journal.writeUInt16LE(checksumWords(journal), moveChecksumOffset);
  const pendingFile = join(scratch, 'PENDING.IMG');
  writeFileSync(pendingFile, pending);
  const stagedFile = join(scratch, 'STAGED.IMG');
  const staged = readFileSync(image);
  staged[staged.length - 1] ^= 1;
  writeFileSync(stagedFile, staged);
  const shortFile = join(scratch, 'SHORT.IMG');
  const short = staged.subarray(0, staged.length - sectorBytes);
  writeFileSync(shortFile, short);
  const checkFixtures = spoolCheckFixtures(image);
  textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1',
    'SPOOLGET /C ' + imageName,
    'if errorlevel 1 goto failed',
    'SPOOLGET /c FALLBACK.IMG',
    'if errorlevel 1 goto failed',
    ...[...checkFixtures.slice(1).map(({name}) => name), 'PENDING.IMG'].flatMap(name => [
      'echo Checking ' + name,
      'SPOOLGET /C ' + name,
      'if not errorlevel 1 goto failed',
    ]),
    'echo Checks ended',
    'SPOOLGET ' + imageName + ' hello HELLO.BIN',
    'if errorlevel 1 goto failed',
    'SPOOLGET ' + imageName + ' "export/Nested data.bin" OUT.BIN',
    'if errorlevel 1 goto failed',
    'SPOOLGET ' + imageName + ' hello INPUT.BIN',
    'if not errorlevel 1 goto failed',
    'SPOOLGET ' + imageName + ' missing ABSENT.BIN',
    'if not errorlevel 1 goto failed',
    'SPOOLGET PENDING.IMG hello BUSY.BIN',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /U PENDING.IMG STAGED.IMG',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /U ' + imageName + ' PENDING.IMG',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /U ' + imageName + ' SHORT.IMG',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /U ' + imageName + ' STAGED.IMG',
    'if errorlevel 1 goto failed',
    'if exist ABSENT.BIN goto failed',
    'if exist BUSY.BIN goto failed',
    'echo SPOOL EXPORT TEST COMPLETE',
    'goto end',
    ':failed',
    'echo SPOOL EXPORT TEST FAILED',
    ':end',
  ]);
  run('mcopy', ['-o', '-i', fatImage, startup, extractor, pendingFile, stagedFile, shortFile,
    ...checkFixtures.map(({path}) => path), '::']);
  await boot(false, async (expect) => {
    const output = await expect('SPOOL EXPORT TEST COMPLETE', false, 120000);
    assert.equal((output.match(/verified CF kernel and spool directory/g) || []).length, 2);
    const checks = [
      ['BADBOOT', 'invalid CF boot header'],
      ['BADCODE', 'CF kernel checksum mismatch'],
      ['BADBANK', 'invalid 286BSD CF image or spool directory'],
      ['ORPHAN', 'invalid spool parent'],
      ['CYCLE', 'invalid spool parent'],
      ['DUPE', 'ambiguous spool path'],
      ['PENDING', 'finish a pending spool rename'],
    ];
    for (const [name, message] of checks) {
      assert.match(output, new RegExp('Checking ' + name + '\\.IMG\\r?\\nSPOOLGET: .*' + message));
    }
    assert.match(output, /cannot create a new output file/);
    assert.match(output, /spool file not found/);
    assert.match(output, /finish a pending spool rename/);
    assert.match(output, /invalid 286BSD CF image or spool directory/);
    assert.match(output, /copied and verified writable CF state/);
  });

  const actual = join(scratch, 'from-dos');
  const original = readFileSync(saved);
  for (const [first, last] of [[shellEnd, rootLba], [spoolLba, spoolLba + wideGroupCount * groupSectors]]) {
    original.copy(staged, first * sectorBytes, first * sectorBytes, last * sectorBytes);
  }
  for (const [name, bytes] of [
    ['HELLO.BIN', readFileSync(program)],
    ['OUT.BIN', input],
    ['INPUT.BIN', input],
    [imageName, original],
    ['PENDING.IMG', pending],
    ['STAGED.IMG', staged],
    ['SHORT.IMG', readFileSync(shortFile)],
    ...checkFixtures.map(({name, bytes}) => [name, bytes]),
  ]) {
    run('mcopy', ['-o', '-i', fatImage, '::' + name, actual]);
    assert.deepEqual(readFileSync(actual), bytes, name);
  }
  console.log('Passed: FreeDOS exported a guest-built program and a 65,535-byte nested file with the guest-built SPOOLGET.');
  console.log('Passed: SPOOLGET preserved both images and existing output, and rejected a missing file and pending rename.');
  console.log('Passed: SPOOLGET /U copied exactly the writable CF ranges and refused mismatched sizes and pending renames.');
  console.log('Passed: SPOOLGET /C checked the kernel and active spool banks, rejected corrupt images, and left all inputs unchanged.');
  if (process.env.BSD286_BOOT_DOSBOX) {
    textFile('AUTOEXEC.BAT', [
      '@echo off', 'CTTY COM1',
      'SPOOLGET /C ' + imageName,
      'if errorlevel 1 goto end',
      'SPOOLGET /C BADCODE.IMG',
      'if not errorlevel 1 goto end',
      'echo IMAGE CHECK COMPLETE',
      ':end',
    ]);
    run('mcopy', ['-o', '-i', fatImage, startup, '::']);
    bootDos286(disk, ['verified CF kernel and spool directory', 'CF kernel checksum mismatch',
      'IMAGE CHECK COMPLETE'], 'C:\\>');
    console.log('Passed: the guest-built SPOOLGET checks good and damaged CF images under FreeDOS on the DOSBox-X 80286.');
  }
  run('mdel', ['-i', fatImage, '::STAGED.IMG', '::SHORT.IMG', '::PENDING.IMG',
    ...checkFixtures.map(({name}) => '::' + name)]);
  await checkSpoolPortUpdate(saved, input, program);
  if (spoolPack) await checkSpoolRepack(saved, input);
}

async function checkSpoolPortUpdate(saved, input, program) {
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600',
  ]);
  const tools = 'tools/cfspool.mjs';
  const noBin = !execFileSync(process.execPath, [tools, 'ls', saved], { encoding: 'utf8' })
    .split('\n').some(line => line.endsWith('\tbin/'));

  async function prepare(lines) {
    run('mcopy', ['-o', '-i', fatImage, saved, '::' + imageName]);
    run('mcopy', ['-o', '-i', fatImage, startup, '::']);
    await boot(false, async (expect, command) => {
      await expect('rootfs: ' + imageName + ' on DOS CF');
      await command('test -d /spool/bin || mkdir /spool/bin', prompt);
      for (const line of lines) {
        await command(line, prompt);
        await command('echo $?', '\r\n0\r\n');
      }
      await command('halt', 'System halted', false);
    });
  }

  await prepare([
    'write /spool/bin/local-pref release-content',
    'write /spool/bin/local-dir release-file',
    'mkdir /spool/bin/subdir',
    'write /spool/bin/subdir/example release-child',
    'cp /spool/hello /spool/bin/new-hello',
    'cp /mnt/dos/INPUT.BIN "/spool/bin/large port.bin"',
    'touch /spool/bin/empty-port',
    'mkdir -p /spool/man/man1 /spool/man/man6 /spool/man/man7',
    'write /spool/man/man1/new-hello.1 NEW-HELLO manual',
    'write /spool/man/man6/atlas.6 ATLAS manual from release',
    'write /spool/man/man6/local.6 release manual',
    'write /spool/man/man7/ignored.7 ignored manual',
    'write /spool/release-only ignored',
  ]);
  const release = join(scratch, 'RELEASE.IMG');
  run('mcopy', ['-i', fatImage, '::' + imageName, release]);
  const releaseBytes = readFileSync(release);
  releaseBytes[releaseBytes.length - 1] ^= 1;
  writeFileSync(release, releaseBytes);
  await prepare([
    'write /spool/bin/local-pref current-content',
    'write /spool/bin/local-only current-program',
    'mkdir /spool/bin/local-dir',
    'write /spool/bin/local-dir/example current-child',
    'mkdir -p /spool/man/man6',
    'write /spool/man/man6/local.6 current manual',
    'write /spool/man/man7 keep this file',
    'write /spool/current-only keep-this',
  ]);
  const current = join(scratch, 'updated-current.img');
  run('mcopy', ['-i', fatImage, '::' + imageName, current]);
  // The previous release's shorter volume contains the same writable area.
  const previousBytes = readFileSync(current).subarray(0, priorMaxVolumeSectors * sectorBytes);
  assert.ok(previousBytes.length >= wideVolumeSectors * sectorBytes);
  writeFileSync(current, previousBytes);
  run('mcopy', ['-o', '-i', fatImage, current, '::' + imageName]);
  textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1',
    'SPOOLGET /U ' + imageName + ' RELEASE.IMG HELLO.BIN',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /U ' + imageName + ' RELEASE.IMG MERGED.IMG',
    'if errorlevel 1 goto failed',
    ...(noBin ? ['SPOOLGET /U WITHOUT.IMG RELEASE.IMG SEED.IMG', 'if errorlevel 1 goto failed'] : []),
    'echo PORT MIGRATION COMPLETE', 'goto end', ':failed', 'echo PORT MIGRATION FAILED', ':end',
  ]);
  if (noBin) run('mcopy', ['-i', fatImage, saved, '::WITHOUT.IMG']);
  run('mcopy', ['-o', '-i', fatImage, startup, release, '::']);
  await boot(false, async (expect) => {
    const output = await expect('PORT MIGRATION COMPLETE', false, 120000);
    const ticks = '.'.repeat(Math.floor(releaseBytes.length / (1024 * 1024)));
    assert.ok(output.includes('copying the new image\r\n' + ticks + '\r\n'), output);
    assert.ok(output.includes('verifying the image copy\r\n' + ticks + '\r\n'), output);
    assert.match(output,
      /copying the new image[\s\S]*verifying the image copy[\s\S]*merging bundled programs and manuals[\s\S]*copied and verified writable CF state/);
  });

  const result = join(scratch, 'MERGED.IMG');
  const probe = join(scratch, 'port-result');
  run('mcopy', ['-i', fatImage, '::MERGED.IMG', result]);
  const merged = readFileSync(result);
  assert.equal(merged.length, releaseBytes.length);
  const spoolEnd = spoolLba + wideGroupCount * groupSectors;
  for (const [first, last] of [[0, shellEnd], [rootLba, spoolLba], [spoolEnd, merged.length / sectorBytes]]) {
    assert.deepEqual(merged.subarray(first * sectorBytes, last * sectorBytes),
      releaseBytes.subarray(first * sectorBytes, last * sectorBytes));
  }
  assert.deepEqual(merged.subarray(shellEnd * sectorBytes, rootLba * sectorBytes),
    readFileSync(current).subarray(shellEnd * sectorBytes, rootLba * sectorBytes));
  function get(source, path) {
    rmSync(probe, { force: true });
    run(process.execPath, [tools, 'get', source, path, probe]);
    return readFileSync(probe);
  }
  for (const [name, reference] of [[imageName, current], ['RELEASE.IMG', release], ['HELLO.BIN', program]]) {
    run('mcopy', ['-o', '-i', fatImage, '::' + name, probe]);
    assert.deepEqual(readFileSync(probe), readFileSync(reference), name);
  }
  for (const path of ['bin/local-pref', 'bin/local-only', 'bin/local-dir/example', 'current-only',
    'man/man6/local.6', 'man/man7']) {
    assert.deepEqual(get(result, path), get(current, path), path);
  }
  assert.deepEqual(get(result, 'bin/new-hello'), readFileSync(program));
  assert.deepEqual(get(result, 'bin/large port.bin'), input);
  assert.equal(get(result, 'bin/empty-port').length, 0);
  assert.deepEqual(get(result, 'man/man1/new-hello.1'), get(release, 'man/man1/new-hello.1'));
  assert.deepEqual(get(result, 'man/man6/atlas.6'), get(release, 'man/man6/atlas.6'));
  const listing = execFileSync(process.execPath, [tools, 'ls', result], { encoding: 'utf8' });
  assert.doesNotMatch(listing, /\t(?:release-only|bin\/subdir\/?|man\/man7\/ignored\.7)$/m);
  if (noBin) {
    const seeded = join(scratch, 'SEED.IMG');
    run('mcopy', ['-i', fatImage, '::SEED.IMG', seeded]);
    assert.deepEqual(get(seeded, 'bin/new-hello'), readFileSync(program));
    assert.deepEqual(get(seeded, 'bin/large port.bin'), input);
    assert.deepEqual(get(seeded, 'man/man6/atlas.6'), get(release, 'man/man6/atlas.6'));
    assert.deepEqual(get(seeded, 'man/man7/ignored.7'), get(release, 'man/man7/ignored.7'));
    run('mdel', ['-i', fatImage, '::WITHOUT.IMG', '::SEED.IMG']);
  }

  const full = join(scratch, 'FULL.IMG');
  copyFileSync(current, full);
  const existing = execFileSync(process.execPath, [tools, 'ls', full], { encoding: 'utf8' }).trim().split('\n').length;
  const needed = listing.trim().split('\n').length - existing;
  assert.ok(needed > 1);
  writeFileSync(probe, '');
  for (let slot = existing; slot < wideGroupCount * groupFiles - needed + 1; slot++) {
    run(process.execPath, [tools, 'put', full, 'occupied-' + slot, probe]);
  }
  textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1',
    'SPOOLGET /U FULL.IMG RELEASE.IMG HELLO.BIN',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /U FULL.IMG RELEASE.IMG OVERFLOW.IMG',
    'if not errorlevel 1 goto failed', 'if exist OVERFLOW.IMG goto failed',
    'echo SHORT SPOOL PROTECTED', 'goto end', ':failed', 'echo PORT MIGRATION FAILED', ':end',
  ]);
  run('mcopy', ['-o', '-i', fatImage, startup, full, '::']);
  await boot(false, async (expect) => {
    const output = await expect('SHORT SPOOL PROTECTED', false, 120000);
    assert.equal(output.match(/no free slot for a bundled port/g)?.length, 2, output);
  });
  for (const reference of [full, release]) {
    run('mcopy', ['-o', '-i', fatImage, '::' + reference.split('/').at(-1), probe]);
    assert.deepEqual(readFileSync(probe), readFileSync(reference));
  }
  run('mdel', ['-i', fatImage, '::FULL.IMG']);

  textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1',
    'SPOOLGET /R ' + imageName + ' RELEASE.IMG',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /R ' + imageName + ' RELEASE.IMG HELLO.BIN',
    'if not errorlevel 1 goto failed',
    'SPOOLGET /R ' + imageName + ' RELEASE.IMG REFRESH.IMG',
    'if errorlevel 1 goto failed',
    'echo PORT REFRESH COMPLETE', 'goto end', ':failed', 'echo PORT REFRESH FAILED', ':end',
  ]);
  run('mcopy', ['-o', '-i', fatImage, startup, '::']);
  await boot(false, async expect => {
    await expect('PORT REFRESH COMPLETE', false, 120000);
  });
  const refreshed = join(scratch, 'REFRESH.IMG');
  run('mcopy', ['-i', fatImage, '::REFRESH.IMG', refreshed]);
  const refreshedBytes = readFileSync(refreshed);
  assert.equal(refreshedBytes.length, releaseBytes.length);
  assert.deepEqual(refreshedBytes.subarray(spoolEnd * sectorBytes),
    releaseBytes.subarray(spoolEnd * sectorBytes));
  for (const path of ['bin/local-pref', 'man/man6/local.6', 'bin/new-hello']) {
    assert.deepEqual(get(refreshed, path), get(release, path), path);
  }
  for (const path of ['bin/local-only', 'bin/local-dir/example', 'current-only', 'man/man7']) {
    assert.deepEqual(get(refreshed, path), get(current, path), path);
  }
  for (const [name, reference] of [[imageName, current], ['RELEASE.IMG', release], ['HELLO.BIN', program]]) {
    run('mcopy', ['-o', '-i', fatImage, '::' + name, probe]);
    assert.deepEqual(readFileSync(probe), readFileSync(reference), name);
  }
  run('mdel', ['-i', fatImage, '::REFRESH.IMG']);

  textFile('AUTOEXEC.BAT', ['@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600']);
  run('mcopy', ['-o', '-i', fatImage, result, '::' + imageName]);
  run('mcopy', ['-o', '-i', fatImage, startup, '::']);
  await boot(false, async (expect, command) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await command('/spool/bin/new-hello', '\r\nHello from the 80286.\r\n');
    await command('cat /spool/bin/local-pref', '\r\ncurrent-content\r\n');
    await command('man -w atlas', '\r\n/usr/man/man6/atlas.6\r\n');
    await command('man 6 atlas | head -n 1', '\r\nATLAS manual from release\r\n');
    await command('halt', 'System halted', false);
  });
  run('mdel', ['-i', fatImage, '::MERGED.IMG', '::RELEASE.IMG']);
  run('mcopy', ['-o', '-i', fatImage, saved, '::' + imageName]);
  console.log('Passed: FreeDOS merged into a larger release image, retained user entries, and booted the result.');
  console.log('Passed: FreeDOS explicitly refreshed bundled paths and preserved both input images.');
  console.log('Passed: FreeDOS checks spool capacity before attempting to create the destination.');
}

function rebuiltArchiveSum(store) {
  const storeData = readFileSync(store);
  const archiveAt = storeData.lastIndexOf('!<arch>\n');
  assert.ok(archiveAt > 0);
  const archive = storeData.subarray(archiveAt);
  assert.ok(archive.includes(Buffer.of(0x6a, 0x21, 0x89, 0xf2)));
  return execFileSync('cksum', [], { input: archive, encoding: 'utf8' }).trim();
}

async function checkSpoolRepack(saved, input) {
  const expected = join(scratch, 'packed.img');
  const kernel = join(scratch, 'linked.com');
  const bad = join(scratch, 'BAD.IMG');
  const editor = join(scratch, 'editor.ovl');
  const store = join(scratch, 'store.bin');
  const spool = 'tools/cfspool.mjs';
  run(process.execPath, [spool, 'pack', saved, expected]);
  run(process.execPath, [spool, 'get', saved, 'linked-kernel.com', kernel]);
  run(process.execPath, [spool, 'get', saved, 'editor.ovl', editor]);
  run(process.execPath, [spool, 'get', saved, 'store.bin', store]);
  const archiveSum = rebuiltArchiveSum(store);
  const bytes = readFileSync(saved);
  const damaged = Buffer.from(bytes);
  const overlay = readFileSync(editor);
  // A symbol file may start with the exact same overlay bytes.
  for (let at = bytes.indexOf(overlay, spoolLba * sectorBytes); at >= 0;
      at = bytes.indexOf(overlay, at + 1)) {
    if (at % sectorBytes === 0) damaged[at] ^= 1;
  }
  writeFileSync(bad, damaged);
  const badEditor = join(scratch, 'bad-editor.ovl');
  run(process.execPath, [spool, 'get', bad, 'editor.ovl', badEditor]);
  overlay[0] ^= 1;
  assert.deepEqual(readFileSync(badEditor), overlay);
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1',
    'SPOOLGET /P ' + imageName + ' HALF.IMG INPUT.BIN',
    'if not errorlevel 1 goto failed', 'if exist HALF.IMG goto failed',
    'SPOOLGET /P BAD.IMG BADOUT.IMG BADOUT.COM',
    'if not errorlevel 1 goto failed', 'if exist BADOUT.IMG goto failed', 'if exist BADOUT.COM goto failed',
    'SPOOLGET /p ' + imageName + ' NEW.IMG NEW.COM',
    'if errorlevel 1 goto failed',
    'echo SPOOL PACK TEST COMPLETE', 'goto end',
    ':failed', 'echo SPOOL PACK TEST FAILED', ':end',
  ]);
  run('mcopy', ['-o', '-i', fatImage, startup, bad, '::']);
  await boot(false, async (expect) => {
    const output = await expect('SPOOL PACK TEST COMPLETE', false, 120000);
    assert.match(output, /cannot create a new output file/);
    assert.match(output, /invalid size or checksum/);
  });
  const rebuiltImage = join(scratch, 'from-dos.img');
  const rebuiltKernel = join(scratch, 'from-dos.com');
  const actual = join(scratch, 'from-dos');
  for (const [name, path, reference] of [
    [imageName, actual, bytes], ['INPUT.BIN', actual, input], ['BAD.IMG', actual, damaged],
    ['NEW.IMG', rebuiltImage, readFileSync(expected)], ['NEW.COM', rebuiltKernel, readFileSync(kernel)],
  ]) {
    run('mcopy', ['-o', '-i', fatImage, '::' + name, path]);
    assert.ok(readFileSync(path).equals(reference), name);
  }
  textFile('AUTOEXEC.BAT', ['@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600']);
  run('mcopy', ['-o', '-i', fatImage, rebuiltImage, '::' + imageName]);
  run('mcopy', ['-o', '-i', fatImage, rebuiltKernel, '::' + loaderName]);
  run('mcopy', ['-o', '-i', fatImage, startup, '::']);
  await boot(false, async (expect, commandLine) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await commandLine('dmesg', '\r\ncpu0: i386+, 16-bit protected mode, local build\r\n');
    await commandLine('true && ; true', '\r\nsh: empty command in a list');
    await commandLine('/spool/hello', '\r\nHello from the 80286.!');
    await commandLine('cksum /lib/libc.a', '\r\n' + archiveSum + ' /lib/libc.a\r\n');
    await commandLine('cc -o /spool/repacked hello.c', 'cc: wrote /spool/repacked');
    await commandLine('/spool/repacked', '\r\nHello from the 80286.!');
    await commandLine('cd /spool', prompt);
    await commandLine('cc -o /spool/ctags /usr/src/ports/extra/ctags.c', 'cc: wrote /spool/ctags');
    await commandLine('./ctags /root/hello.c', prompt);
    await commandLine('cat tags', '\r\nmain\t/root/hello.c\t3\r\n');
    const tag = await commandLine('vi -t main', '\x1b[3;1H', false);
    assert.match(tag, /int main\(void\)/);
    await commandLine(':q', prompt);
    await commandLine('halt', 'System halted', false);
  });
  console.log('Passed: FreeDOS repacked the guest-edited kernel, shell, and runtime and matched the host packer byte for byte.');
  console.log('Passed: the repacked system boots the edits and provides the rebuilt libc to existing and newly built programs.');
}

async function checkNativeServerShell() {
  if (nativeDosSplit) {
    assert.ok(net && releaseDir && splitCompiler, 'Pass the split DOS server and SubC build directories');
    for (const name of ['subc', 'subc-286.inc']) {
      run(process.execPath, ['tools/cfspool.mjs', 'put', image, name, join(splitCompiler, name)]);
    }
    run(process.execPath, ['tools/cfspool.mjs', 'put', image, 'sample.c', 'ports/subc/example.c']);
  }
  const stock = readFileSync('build/shell-cf-split.bin');
  const editedMessage = 'empty command in a list';
  const { bytes, sectors, overlays, values } = shellBinary(stock);
  const stockEnd = Math.ceil(bytes / sectorBytes) * sectorBytes;
  const files = overlayFiles.map(file => file.slice(0, -4));
  assert.equal(overlays.length, files.length);
  const startup = textFile('AUTOEXEC.BAT', ['@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /B:9600']);
  run('mcopy', ['-i', fatImage, loader, '::' + loaderName]);
  run('mcopy', ['-i', fatImage, image, startup, '::']);
  await boot(false, async (expect, command) => {
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('sh /usr/src/sys/kern/rebuild-shell.sh -n kernel', 'run a full server shell rebuild first');
    await command('echo $?', '\r\n1\r\n');
    await command('mkdir /usr/build', prompt);
    await command('write /usr/build/ready previous-release', prompt);
    if (net) {
      await command('cd /usr/src', prompt);
      await command('make installworld', 'installworld: run buildworld first');
      await command('echo $?', '\r\n1\r\n');
      const flags = '-DCF_XTIDE=1 -DNE2K_BASE=0x320';
      const preview = 'sh /usr/src/sys/kern/rebuild-shell.sh -n -f "' + flags + '" world';
      await command('make -n NET_FLAGS="' + flags + '" buildworld', '\r\n' + preview + '\r\n');
      await command('echo $?', '\r\n0\r\n');
    }
    await command('sh /usr/src/sys/kern/rebuild-shell.sh -n kernel', 'run a full server shell rebuild first');
    await command('echo $?', '\r\n1\r\n');
    await command('make -f /usr/src/sys/kern/Makefile.net-shell native-linked-kernel', prompt);
    assert.doesNotMatch(await command('echo $?', prompt), /\r\n0\r\n/);
    const buildCommand = nativeDosSplit ? 'make buildworld' :
      net ? 'make NET_FLAGS=-DNE2K_BASE=' + ne2kBase + ' buildworld' : 'sh /usr/src/sys/kern/rebuild-shell.sh -n';
    const build = await command(buildCommand,
      prompt, true, 1500000);
    assert.match(build, /as: wrote \/usr\/build\/resident-map\.sym/);
    assert.match(await command('echo $?', prompt), /\r\n0\r\n/, build);
    if (net) {
      assert.ok(build.includes('-DNE2K_BASE=' + ne2kBase + ' '), build);
      if (nativeDosSplit) assert.match(build, /-DCF_SPLIT_EXEC=1/);
      assert.match(build, /as: wrote \/usr\/build\/linked-kernel\.com/);
      assert.match(build, /as: wrote \/spool\/spoolget\.com/);
    }
    if (nativeDosSplit) {
      const xtide = await command(
        'make -f /usr/src/sys/kern/Makefile.net-shell NET_FLAGS="-DCF_XTIDE=1 -DCF_SPLIT_EXEC=1 -DNE2K_BASE=0x320" native-linked-kernel',
        prompt, true, 900000);
      assert.match(await command('echo $?', prompt), /\r\n0\r\n/, xtide);
      assert.match(xtide, /as: wrote \/usr\/build\/linked-kernel\.com/);
    }
    console.log('Native stock server shell rebuilt.');
    await command('cp /usr/build/shell.bin /usr/build/shell.stock', prompt);
    for (const file of relocateResident ? files : ['pipeline']) {
      await command('cp /usr/build/' + file + '.ovl /usr/build/' + file + '.stock', prompt);
      await command('echo $?', '\r\n0\r\n');
    }
    await command('mkdir /spool/net-work', prompt);
    await command('cd /spool/net-work', prompt);
    await command("sed 's/missing command in a list/empty command in a list/' /usr/src/sys/kern/pipeline-overlay.inc > pipeline-overlay.inc", prompt);
    await command(`grep -F '${editedMessage}' pipeline-overlay.inc`, '\r\nlist_error_text db');
    const local = await command('sh /usr/src/sys/kern/rebuild-shell.sh -n pipeline', prompt, true, 480000);
    assert.match(local, /as: wrote \/usr\/build\/pipeline\.sym/);
    assert.match(local, /as: wrote \/usr\/build\/resident-map\.sym/);
    assert.doesNotMatch(local, /as: wrote \/usr\/build\/editor\.sym/);
    assert.match(await command('echo $?', prompt), /\r\n0\r\n/, local);
    console.log('Native pipeline overlay rebuilt and relinked.');
    if (relocateResident) {
      await command("sed 's/home changed, retry/home changed, retry now/' /usr/src/sys/kern/user.inc > user.inc", prompt);
      if (stockEnd < sectors * sectorBytes) {
        await command('append user.inc times ' + (stockEnd - bytes + 8) + ' db 0', prompt);
        await command('echo $?', '\r\n0\r\n');
      }
      const stale = await command('sh /usr/src/sys/kern/rebuild-shell.sh -n pipeline', prompt, true, 480000);
      assert.match(stale, /resident addresses changed, rebuild all server overlays/);
      await command('echo $?', '\r\n1\r\n');
      const rebuilt = await command('sh /usr/src/sys/kern/rebuild-shell.sh -n', prompt, true, 1200000);
      assert.match(rebuilt, /as: wrote \/usr\/build\/editor\.sym/);
      assert.match(await command('echo $?', prompt), /\r\n0\r\n/, rebuilt);
      console.log('Native server shell rebuilt after moving resident addresses.');
    }
    const rebuildFlags = net ? '' : ' -f -DNE2K_BASE=' + ne2kBase;
    const link = await command('sh /usr/src/sys/kern/rebuild-shell.sh -n' + rebuildFlags + ' kernel', prompt, true, 900000);
    assert.ok(link.includes('-DNE2K_BASE=' + ne2kBase + ' '), link);
    if (nativeDosSplit) assert.match(link, /-DCF_SPLIT_EXEC=1/);
    assert.match(link, /as: wrote \/usr\/build\/linked-kernel\.com/);
    assert.match(link, /as: wrote \/spool\/spoolget\.com/);
    assert.doesNotMatch(link, /as: wrote \/usr\/build\/resident-map\.sym/);
    await command('echo $?', '\r\n0\r\n');
    if (net) {
      await command('make -C /usr/src installworld', 'Staged server build.');
      await command('echo $?', '\r\n0\r\n');
    }
    console.log('Native server loader linked.');
    await command('halt', 'System halted', false);
  }, '8M');

  const work = join(scratch, 'WORK.IMG');
  const base = net ? work : join(scratch, 'SERVER.IMG');
  const expected = join(scratch, 'server-packed.img');
  run('mcopy', ['-i', fatImage, '::' + imageName, work]);
  if (!net) {
    if (releaseDir) copyFileSync(join(releaseDir, '286NET.IMG'), base);
    else run(process.execPath, ['tools/mkbuilddisk.mjs', '--cf-wide', base,
      'build/286BSDCF-SPLIT.COM', 'build/kernel-cf-split.lst', 'build/shell-cf-split.bin']);
  }
  const spool = 'tools/cfspool.mjs';
  function extract(path, name = 'artifact.bin') {
    const dest = join(scratch, name);
    rmSync(dest, { force: true });
    run(process.execPath, [spool, 'get', work, path, dest]);
    return dest;
  }
  function compareNative(path, expected) {
    const rebuilt = readFileSync(extract(path));
    if (rebuilt.equals(expected)) return;
    const size = Math.min(expected.length, rebuilt.length);
    const offset = expected.subarray(0, size).findIndex((byte, index) => byte !== rebuilt[index]);
    const lengths = `guest ${rebuilt.length} bytes, host ${expected.length} bytes`;
    if (offset < 0) assert.fail(`${path} has a different length (${lengths})`);
    assert.fail(`${path} differs at offset 0x${offset.toString(16)} (${lengths})`);
  }
  compareNative('build/shell.stock', stock.subarray(0, bytes));
  for (const [index, { label, padded }] of overlays.entries()) {
    const suffix = relocateResident || label === 'shell_pipeline_overlay' ? '.stock' : '.ovl';
    const name = files[index] + suffix;
    compareNative('build/' + name, padded.subarray(0, values.get(label + '_size')));
  }
  if (relocateResident) {
    const moved = readFileSync(extract('build/shell.bin'));
    assert.ok(moved.length > bytes);
    if (stockEnd < sectors * sectorBytes) assert.ok(moved.length > stockEnd);
    assert.ok(moved.length <= sectors * sectorBytes);
    assert.ok(moved.includes('home changed, retry now'));
    assert.ok(!readFileSync(extract('build/pager.ovl')).equals(readFileSync(extract('build/pager.stock', 'old-pager'))));
  }
  assert.ok(readFileSync(extract('build/pipeline.ovl')).includes(editedMessage));
  run(process.execPath, [spool, 'pack-net', work, base, expected]);
  const kernel = extract('build/linked-kernel.com', 'expected.com');
  if (nativeDosSplit) {
    assert.ok(readFileSync(kernel).length > bootMax * sectorBytes);
    assert.ok(readFileSync(expected)[bootLba * sectorBytes + bootFlags] & bootDosOnly);
  }
  const tool = extract('spoolget.com', 'SPOOLGET.COM');
  const dosScript = net ? [textFile('286BOOT.BAT', readFileSync('ports/286BOOT.BAT', 'ascii').trimEnd().split(/\r?\n/))] : [];
  textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1',
    ...(net ? [
      'call C:\\286BOOT.BAT INSTALL',
      'if not exist C:\\NEWNET.OK goto failed',
      'call C:\\286BOOT.BAT INSTALL',
    ] : [
      'SPOOLGET /N WORK.IMG WORK.IMG BAD.IMG BAD.COM',
      'if not errorlevel 1 goto failed', 'if exist BAD.IMG goto failed', 'if exist BAD.COM goto failed',
      'SPOOLGET /N WORK.IMG SERVER.IMG NEWNET.IMG NEWNET.COM',
      'if errorlevel 1 goto failed',
    ]),
    'echo SERVER REPACKED', 'goto end', ':failed', 'echo REPACK FAILED', ':end',
  ]);
  run('mcopy', ['-o', '-i', fatImage, tool, work, ...(net ? dosScript : [base]), startup, '::']);
  await boot(false, async (expect) => {
    const output = await expect('SERVER REPACKED', false, 120000);
    if (net) {
      assert.match(output, /286BSD update ready/);
      assert.match(output, /The NEWNET boot slot has files/);
    } else assert.match(output, /incompatible layouts/);
  });
  const inputImages = net ? [[imageName, work], ['WORK.IMG', work]] : [['WORK.IMG', work], ['SERVER.IMG', base]];
  for (const [name, ref] of [...inputImages, ['NEWNET.COM', kernel], ['NEWNET.IMG', expected]]) {
    const recovered = join(scratch, 'result.bin');
    run('mcopy', ['-o', '-i', fatImage, '::' + name, recovered]);
    assert.ok(readFileSync(recovered).equals(readFileSync(ref)), name);
  }
  if (!net) run('mren', ['-i', fatImage, '::NEWNET.IMG', '::286NET.IMG']);
  const bootImageName = net ? 'NEWNET.IMG' : '286NET.IMG';
  const bootCommand = net ? 'C:\\286BOOT.BAT /B:9600' : 'C:\\NEWNET.COM /B:9600';
  textFile('AUTOEXEC.BAT', ['@echo off', 'CTTY COM1', bootCommand]);
  run('mcopy', ['-o', '-i', fatImage, startup, '::']);
  await boot(false, async (expect, command) => {
    await expect('rootfs: ' + bootImageName + ' on DOS CF');
    if (relocateResident) await command('fault', 'user task faulted');
    await command('true && ; true', editedMessage);
    await command('export', 'PATH=');
    await command('cc -o /spool/rebuilt hello.c', 'cc: wrote /spool/rebuilt');
    await command('/spool/rebuilt', '\r\nHello from the 80286.\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('as -O -b -o /spool/test-clock.bin /usr/src/sys/i286/clock.s', 'as: wrote /spool/test-clock.bin');
    await command('mkdir /spool/www', prompt);
    await command('write /spool/www/index.html 286BSD HTTP on DOS CompactFlash', prompt);
    await checkHttp();
    if (nativeDosSplit) {
      await command('cd /usr', prompt);
      await checkSplitCompiler(command, './subc');
    }
    await command('halt', 'System halted', false);
  }, nativeDosSplit ? '8M' : '1M', disk, false, true);
  console.log('Passed: 286BSD rebuilt the server shell and overlays, and FreeDOS repacked the edited shell and kernel.');
  console.log('Passed: the input was preserved, the host and DOS output images match, and the server compiled C and served HTTP.');
  if (process.env.BSD286_BOOT_DOSBOX) {
    bootDos286(disk, ['rootfs: ' + bootImageName + ' on DOS CF']);
    console.log('Passed: the repacked server booted from FreeDOS with the DOSBox-X 286 CPU selected.');
  }

  const rawDisk = join(scratch, 'server-raw.img');
  if (nativeDosSplit) {
    const refused = spawnSync(process.execPath, ['tools/mkcfboot.mjs', rawDisk, 'build/cf-mbr.bin', expected], { encoding: 'utf8' });
    assert.notEqual(refused.status, 0);
    assert.match(refused.stderr, /requires its companion FreeDOS loader/);
    console.log('Passed: the rebuilt split server runs its compiler from FreeDOS.');
    return;
  }
  run(process.execPath, ['tools/mkcfboot.mjs', rawDisk, 'build/cf-mbr.bin', expected]);
  await boot(false, async (expect, command) => {
    await expect('rootfs: CF partition, read-only files loaded on demand');
    await command('cc -o /spool/raw-hello hello.c', 'cc: wrote /spool/raw-hello');
    await command('/spool/raw-hello', '\r\nHello from the 80286.\r\n');
    await command('halt', 'System halted', false);
  }, '1M', rawDisk);
  const damagedVolume = join(scratch, 'server-damaged-volume.img');
  const damagedDisk = join(scratch, 'server-damaged.img');
  for (const [name, lba] of [['catalog', netCatalogLba], ['runtime', netRuntimeLba]]) {
    const damaged = readFileSync(expected);
    damaged[lba * sectorBytes] ^= 1;
    writeFileSync(damagedVolume, damaged);
    rmSync(damagedDisk, { force: true });
    run(process.execPath, ['tools/mkcfboot.mjs', damagedDisk, 'build/cf-mbr.bin', damagedVolume]);
    await boot(false, async (expect) => {
      await expect('CF server ' + name + ' unreadable or damaged', false);
      await expect('CF shell unavailable.', false);
    }, '1M', damagedDisk);
  }
  console.log('Passed: the linked server boots from DOS CF and a raw CF partition and recovers after catalog or runtime corruption.');
}

async function checkAlternateImage(startup) {
  const alternate = join(scratch, 'ALTERNAT.IMG');
  const probe = textFile('ALTNOTE.TXT', ['Alternate image']);
  copyFileSync(image, alternate);
  run(process.execPath, ['tools/cfspool.mjs', 'put', alternate, 'alternate-note', probe]);
  const replacement = textFile('ALTSTART.BAT', [
    '@echo off', 'CTTY COM1',
    'C:\\' + loaderName + ' /I:ALTERNATE.IMG /B:9600',
    'C:\\' + loaderName + ' /I:X\\ALTERNAT.IMG /B:9600',
    'C:\\' + loaderName + ' /I:ALTERNAT.IMG /I:ALTERNAT.IMG /B:9600',
    'C:\\' + loaderName + ' /B:9600 /i:alternat.img',
  ]);
  run('mcopy', ['-o', '-i', fatImage, replacement, '::AUTOEXEC.BAT']);
  run('mcopy', ['-i', fatImage, alternate, '::']);
  await boot(false, async (expect, command) => {
    const output = await expect('rootfs: ALTERNAT.IMG on DOS CF');
    assert.equal(output.split('Use /B:RATE /I:NAME.IMG').length - 1, 3, output);
    assert.match(output, /9600 baud, 8N1/);
    await command('cat /spool/alternate-note', '\r\nAlternate image\r\n');
    await command('write /spool/alternate-write private to the alternate image', prompt);
    await command('halt', 'System halted', false);
  }, '1M', disk, false, false);

  textFile('ALTSTART.BAT', ['@echo off', 'CTTY COM1', 'C:\\' + loaderName + ' /I:MISSING.IMG /B:9600']);
  run('mcopy', ['-o', '-i', fatImage, replacement, '::AUTOEXEC.BAT']);
  await boot(false, async (expect) => {
    await expect('rootfs: matching CF root data unavailable', false);
    await expect('CF shell unavailable.', false);
  }, '1M', disk, false, false);

  const original = join(scratch, 'untouched.img');
  run('mcopy', ['-i', fatImage, '::' + imageName, original]);
  assert.ok(readFileSync(original).equals(readFileSync(image)), 'The default image changed during alternate boot');
  run('mcopy', ['-o', '-i', fatImage, '::ALTERNAT.IMG', alternate]);
  const written = join(scratch, 'alternate-write');
  run(process.execPath, ['tools/cfspool.mjs', 'get', alternate, 'alternate-write', written]);
  assert.match(readFileSync(written, 'ascii'), /private to the alternate image/);
  run('mdel', ['-i', fatImage, '::ALTERNAT.IMG']);
  run('mcopy', ['-o', '-i', fatImage, startup, '::']);
  console.log('Passed: /I selects the DOS image, preserves the default image, and recovers when the selected file is absent.');
}

async function checkDosCf() {
  const startup = textFile('AUTOEXEC.BAT', [
    '@echo off', 'CTTY COM1', 'echo FREEDOS BOOTED FROM CF',
    'C:\\' + loaderName + ' /B:12345', 'C:\\' + loaderName + ' /B:9600',
  ]);
  const neighbor = textFile('NEIGHBOR.TXT', ['DOS file outside the BSD image']);
  const longName = textFile(fatLongName, [fatLongText]);
  const negateScript = textFile('NEGATE.SH', [
    'set -e', 'if ! false; then', 'echo negated-condition', 'fi',
    '! true', '! false && echo continued-after-negation',
  ]);
  const sourcePadding = Array(2200).fill('; source on the DOS FAT16 volume');
  const asmSource = textFile('CFDEMO.S', [
    'bits 16', '%include "CODE.INC"', ...sourcePadding,
    'status_code shell_cc_library_overlay_checksum', 'ret',
    'incbin "POS32.DAT", 65535, 4',
    'incbin "NEIGHBOR.TXT", 65535, 4',
  ]);
  const asmHeader = textFile('CODE.INC', [
    ...sourcePadding, '%macro status_code 1', 'mov ax, %1', '%endmacro',
    'shell_cc_library_overlay_checksum equ 173',
  ]);
  const asmRepeat = textFile('FATREP.S', [
    'bits 16', '%rep 4096', 'db 0x5a', '%endrep',
    '%rep 3', ...sourcePadding.slice(0, 20), 'db 0x61', '%endrep',
  ]);
  const repeatRef = join(scratch, 'REPEAT.BIN');
  writeFileSync(repeatRef, Buffer.concat([Buffer.alloc(4096, 0x5a), Buffer.alloc(3, 0x61)]));
  const seekData = join(scratch, 'POS32.DAT');
  writeFileSync(seekData, Buffer.from(Array.from({ length: 131123 },
    (_, index) => (index ^ (index >> 8) ^ (index >> 16)) & 255)));
  const seekSource = textFile('SEEK32.C', [
    '#include <fcntl.h>', '#include <stdio.h>', '#include <unistd.h>',
    'int main(void) {',
    'int fd, copy; int pos[2]; char byte[1];',
    'fd=open("/mnt/dos/POS32.DAT",O_RDONLY); if(fd<0) return 1;',
    'copy=dup(fd); if(copy<0) return 2;',
    'pos[0]=-1; pos[1]=0;',
    'if(lseek32(fd,pos,SEEK_SET) || pos[0]!=-1 || pos[1]) return 3;',
    'if(read(copy,byte,1)!=1 || byte[0]) return 4;',
    'if(lseek(fd,0,SEEK_CUR)!=-1) return 5;',
    'if(read(fd,byte,1)!=1 || byte[0]!=1) return 6;',
    'pos[0]=0; pos[1]=0;',
    'if(lseek32(copy,pos,SEEK_CUR) || pos[0]!=1 || pos[1]!=1) return 7;',
    'pos[0]=-2; pos[1]=-1;',
    'if(lseek32(fd,pos,SEEK_END) || pos[0]!=49 || pos[1]!=2) return 8;',
    'pos[0]=-1; pos[1]=32767;',
    'if(lseek32(fd,pos,SEEK_CUR)!=-1 || pos[0]!=-1 || pos[1]!=32767) return 9;',
    'if(read(copy,byte,1)!=1 || byte[0]!=51) return 10;',
    'if(read(fd,byte,1)!=1 || byte[0]!=48) return 11;',
    'if(read(fd,byte,1)!=0) return 12;',
    'pos[0]=-1; pos[1]=-1;',
    'if(lseek32(copy,pos,SEEK_SET)!=-1 || pos[0]!=-1 || pos[1]!=-1) return 13;',
    'if(read(copy,byte,1)!=0) return 14;',
    'if(lseek32(fd,0,SEEK_SET)!=-1 || read(fd,byte,1)!=0) return 15;',
    'puts("32-bit seek verified"); return 0;',
    '}',
  ]);
  const story = makeZStory(true);
  const storySize = story.length;
  const checksum = story.readUInt16BE(28);
  const corrupted = Buffer.from(story);
  corrupted[story.readUInt16BE(6)] = 0xb0;
  corrupted[storySize - 1] ^= 1;
  const stories = [['STORY.Z3', story], ['BAD.Z3', corrupted], ['SHORT.Z3', story.subarray(0, 80)]]
    .map(([name, bytes]) => {
      const path = join(scratch, name);
      writeFileSync(path, bytes);
      return path;
    });
  const badCf = join(scratch, 'BADCF.IMG');
  const badCfBytes = readFileSync(image).subarray(0, wideVolumeSectors * sectorBytes);
  const loopCf = join(scratch, 'LOOPCF.IMG');
  const loopCfBytes = Buffer.from(badCfBytes);
  const firstBank = loopCfBytes.subarray(spoolLba * sectorBytes, (spoolLba + 1) * sectorBytes);
  const secondBank = loopCfBytes.subarray((spoolLba + 1) * sectorBytes, (spoolLba + 2) * sectorBytes);
  assert.ok(firstBank.subarray(0, spoolWideMagic.length).equals(spoolWideMagic));
  firstBank.copy(secondBank);
  firstBank.writeUInt16LE(0xffff, generationOffset);
  secondBank.writeUInt16LE(0, generationOffset);
  const loopSlot = secondBank.subarray(recordBytes, 2 * recordBytes);
  loopSlot.fill(0);
  loopSlot.write('loop', 'ascii');
  loopSlot[parentSlotOffset] = directoryFlag | 1;
  loopSlot.writeUInt16LE(2, idOffset);
  loopSlot.writeUInt16LE(2, parentIdOffset);
  for (const bank of [firstBank, secondBank]) {
    bank.writeUInt16LE(0, checksumOffset);
    bank.writeUInt16LE(checksumWords(bank), checksumOffset);
  }
  writeFileSync(loopCf, loopCfBytes);
  badCfBytes[(bootLba + 1) * sectorBytes] ^= 1;
  badCfBytes.fill(0, spoolLba * sectorBytes, (spoolLba + 2) * sectorBytes);
  writeFileSync(badCf, badCfBytes);
  run('mcopy', ['-i', fatImage, loader, '::' + loaderName]);
  run('mcopy', ['-i', fatImage, startup, neighbor, longName, negateScript, asmSource, asmHeader, seekData, seekSource,
    asmRepeat, repeatRef, ...stories, image, badCf, loopCf, '::']);
  if (!releaseDir) {
    const { values } = shellBinary(readFileSync(shell));
    const program = Buffer.alloc(608, 0x90);
    program.writeUInt16LE(0x286c, 0);
    program.writeUInt16LE(program.length - 8, 2);
    program.writeUInt16LE(0, 4);
    program.writeUInt16LE(values.get('EXEC_TAG'), 6);
    // Return 42 after executing code past the one-sector file buffer.
    Buffer.of(0xb8, 42, 0, 0xc3).copy(program, program.length - 4);
    const executable = join(scratch, 'NATIVE');
    writeFileSync(executable, program);
    run('mcopy', ['-i', fatImage, executable, '::']);
    const dosSource = join(scratch, 'ZRUNCRLF.C');
    writeFileSync(dosSource, readFileSync('ports/games/zrun.c', 'ascii').replace(/\r?\n/g, '\r\n'));
    run('mcopy', ['-i', fatImage, dosSource, '::']);
  }
  await checkAlternateImage(startup);
  const constrained = join(scratch, 'constrained.img');
  if (!net) copyFileSync(disk, constrained);
  const baseline = fragmentImage();
  const pattern = 'hello-from-the-dos-cf-image';
  await boot(false, async (expect, commandLine, send) => {
    await expect('FREEDOS BOOTED FROM CF');
    await expect('Use /B:RATE');
    await expect('sio0: COM1 at 0x3f8, 9600 baud, 8N1');
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await expect('Storage:  cfroot at /, msdosfs at /mnt/dos');
    const checksumLine = 'time md5 -q /mnt/dos/' + imageName;
    await commandLine(checksumLine, checksumLine + '\r\n', false);
    send('\x03');
    await expect(prompt);
    await commandLine('echo $?', '\r\n130\r\n');
    console.log('Passed: Ctrl-C cancels a long DOS CF checksum and returns to the shell.');
    const findLine = 'sh -c "find ' + '/mnt/dos '.repeat(11) + '/etc/fstab; echo find-continued"';
    await commandLine(findLine, '\r\n/mnt/dos\r\n', false);
    send('\x03');
    const stoppedFind = await expect(prompt);
    assert.doesNotMatch(stoppedFind, /\r\n(?:\/etc\/fstab|find-continued)\r\n/);
    await commandLine('echo $?', '\r\n130\r\n');
    console.log('Passed: Ctrl-C stops a FAT find, skips remaining roots and returns 130 from the script.');
    if (net) await commandLine('dmesg', 'ne0: NE2000 at ' + ne2kBase + ', polled ISA Ethernet');
    await commandLine('dmesg', diskReport);
    await commandLine('stty speed', '\r\n9600 baud (COM1, 8N1)\r\n');
    await commandLine('ls -1 /mnt', '\r\ndos\r\n');
    await commandLine('test -d /mnt/dos && test ! -e /dos', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('head -n 1 /mnt/dos/NEIGHBOR.TXT', '\r\nDOS file outside the BSD image\r\n');
    await commandLine('head -n 1 "/mnt/dos/' + fatLongName + '"', '\r\n' + fatLongText + '\r\n');
    await commandLine('find /mnt/dos/NEIGHBOR.TXT /etc/fstab -type f',
      '\r\n/mnt/dos/NEIGHBOR.TXT\r\n/etc/fstab\r\n');
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('find /mnt -name NEIGHBOR.TXT', '\r\n/mnt/dos/NEIGHBOR.TXT\r\n');
    await commandLine('find / -name NEIGHBOR.TXT', '\r\n/mnt/dos/NEIGHBOR.TXT\r\n');
    await commandLine('find /mnt -maxdepth 1', '\r\n/mnt\r\n/mnt/dos\r\n');
    const oneFileSystem = await commandLine('find -x /mnt /mnt/dos -name NEIGHBOR.TXT', prompt);
    assert.deepEqual(oneFileSystem.split('\r\n').slice(1, -1), ['/mnt/dos/NEIGHBOR.TXT']);
    const mountOnly = await commandLine('find /mnt -xdev', prompt);
    assert.deepEqual(mountOnly.split('\r\n').slice(1, -1), ['/mnt', '/mnt/dos']);
    if (releaseDir) {
      await commandLine('/usr/bin/dd </mnt/dos/POS32.DAT | /usr/bin/split -b65535 - /usr/stream-', prompt);
      await commandLine('echo $?', '\r\n0\r\n');
      const bytes = readFileSync(seekData);
      for (const [index, suffix] of ['aa', 'ab', 'ac'].entries()) {
        const part = bytes.subarray(index * 65535, (index + 1) * 65535);
        const sum = execFileSync('cksum', { input: part, encoding: 'ascii' }).trim();
        const name = '/usr/stream-' + suffix;
        await commandLine('cksum ' + name, '\r\n' + sum + ' ' + name + '\r\n');
        await commandLine('rm ' + name, prompt);
      }
    }
    if (!releaseDir) {
      await commandLine('command -v /mnt/dos/NATIVE', '\r\n/mnt/dos/NATIVE\r\n');
      await commandLine('/mnt/dos/NATIVE', prompt);
      await commandLine('echo $?', '\r\n42\r\n');
      await commandLine('/mnt/dos/POS32.DAT', 'No such file');
      console.log('Passed: the shell executes a multi-sector native program directly from the FAT16 volume.');
    }
    const manual = '/usr/share/man/man3/getenv.3';
    await commandLine('head -n 1 ' + manual, '\r\nGETENV(3)');
    const manualListing = await commandLine('ls -l ' + manual, '\r\n-r--r--r--');
    const manualChecksum = await commandLine('cksum ' + manual, prompt);
    const listingSize = manualListing.match(/\r\n-r--r--r--\s+(\d+)\s+\/usr\/share\/man\/man3\/getenv\.3\r\n/);
    const checksumSize = manualChecksum.match(/\r\n\d+ (\d+) \/usr\/share\/man\/man3\/getenv\.3\r\n/);
    assert.ok(listingSize && checksumSize, manualListing + manualChecksum);
    assert.equal(listingSize[1], checksumSize[1]);
    await commandLine('sh /mnt/dos/NEGATE.SH', '\r\nnegated-condition\r\ncontinued-after-negation\r\n');
    await commandLine('! false | true', prompt);
    await commandLine('echo $?', '\r\n1\r\n');
    const timed = await commandLine('time ! false', '\r\nreal ');
    assert.match(timed, /\r\nreal 0\.\d{2}\r\n/);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('! true |', 'sh: up to eight pipeline commands');
    await commandLine('echo $?', '\r\n2\r\n');
    const usage = await commandLine('df -i', '/mnt/dos');
    assert.match(usage, /\r\ncfroot +(\d+) +\1 +0 +100% +- +- +- {2}\/\r\n/);
    assert.match(usage, /\r\nmsdosfs +\d+ +\d+ +\d+ +\d+% +- +- +- {2}\/mnt\/dos\r\n/);
    const human = await commandLine('df -h /mnt/dos', 'Mounted on');
    assert.match(human, /\r\nmsdosfs +[\d.]+M +[\d.]+M +[\d.]+M +\d+% {2}\/mnt\/dos\r\n/);
    const counts = usage.match(/\r\nusrfs +\d+ +\d+ +\d+ +\d+% +(\d+) +(\d+) +\d+% {2}\/usr\r\n/);
    assert.ok(counts, usage);
    assert.equal(Number(counts[1]) + Number(counts[2]), 112, usage);
    if (!releaseDir) {
      assert.equal(Number(counts[1]), 1, usage);
      await commandLine('test -d /usr/tmp', prompt);
      await commandLine('echo $?', '\r\n0\r\n');
    }
    await commandLine('write /spool/message ' + pattern, prompt);
    for (let index = 0; index < 23; index++) {
      await commandLine('append /spool/message ' + pattern.repeat(4), prompt);
    }
    await commandLine('mkdir /spool/demo', prompt);
    await commandLine('cc -o /spool/demo/hello hello.c', 'cc: wrote /spool/demo/hello');
    await commandLine('/spool/demo/hello', '\r\nHello from the 80286.\r\n');
    await commandLine('cc -o /spool/demo/seek32 /mnt/dos/SEEK32.C', 'cc: wrote /spool/demo/seek32');
    const seekResult = await commandLine('/spool/demo/seek32', prompt);
    const seekStatus = await commandLine('echo $?', prompt);
    assert.ok(seekResult.includes('\r\n32-bit seek verified\r\n') &&
      seekStatus.includes('\r\n0\r\n'), seekResult + seekStatus);
    await commandLine('srcmount', 'Mounted read-only /usr/src overlay');
    await commandLine('cc -o /spool/demo/fsck_cf /usr/src/ports/extra/fsck_cf.c', 'cc: wrote /spool/demo/fsck_cf');
    const cleanCf = await commandLine('/spool/demo/fsck_cf -n /mnt/dos/' + imageName, 'Directory: 16 groups verified');
    assert.match(cleanCf, /Kernel: \d+ sectors verified/);
    await commandLine('echo $?', '\r\n0\r\n');
    const corruptCf = await commandLine('/spool/demo/fsck_cf /mnt/dos/BADCF.IMG', 'Directory group 1: no valid bank');
    assert.match(corruptCf, /invalid kernel header or checksum/);
    await commandLine('echo $?', '\r\n1\r\n');
    const loopedCf = await commandLine('/spool/demo/fsck_cf /mnt/dos/LOOPCF.IMG', 'Directory slot 1: invalid parent chain');
    assert.match(loopedCf, /Kernel: \d+ sectors verified/);
    assert.doesNotMatch(loopedCf, /damaged bank|no valid bank/);
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('rm /spool/demo/fsck_cf', prompt);
    console.log('Passed: fsck_cf checks the kernel, damaged directory banks, and a parent loop across generation rollover.');
    await commandLine('cc -o /spool/demo/zinfo /usr/src/ports/games/zinfo.c', 'cc: wrote /spool/demo/zinfo');
    const info = await commandLine('/spool/demo/zinfo /mnt/dos/STORY.Z3',
      'Verified ' + storySize / 2 + ' story words, checksum ' + checksum);
    assert.ok(info.includes('Z-machine version 3, release 42, serial 261207'), info);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('/spool/demo/zinfo /mnt/dos/BAD.Z3', 'zinfo: checksum mismatch');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('/spool/demo/zinfo /mnt/dos/SHORT.Z3', 'zinfo: truncated or unreadable story');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('cc -o /spool/demo/zrun /usr/src/ports/games/zrun.c', 'cc: wrote /spool/demo/zrun');
    if (!releaseDir) {
      await commandLine('cc -o /spool/demo/zrun-crlf /mnt/dos/ZRUNCRLF.C', 'cc: wrote /spool/demo/zrun-crlf');
      await commandLine('cmp -s /spool/demo/zrun /spool/demo/zrun-crlf', prompt);
      await commandLine('echo $?', '\r\n0\r\n');
      console.log('Passed: the compiler accepts a large DOS CRLF source and emits the same executable as for LF.');
    }
    const played = await commandLine('/spool/demo/zrun /mnt/dos/STORY.Z3', prompt);
    assert.ok(played.includes('\r\n' + storyTitle + '\r\n' + storyLine + '\r\n' + storySignal + '\r\n'), played);
    await commandLine('echo $?', '\r\n0\r\n');
    await commandLine('/spool/demo/zrun /mnt/dos/BAD.Z3', 'zrun: unsupported opcode 176');
    await commandLine('echo $?', '\r\n1\r\n');
    await commandLine('cd /mnt/dos', prompt);
    await commandLine('as -o /spool/demo/cfasm CFDEMO.S', 'as: wrote /spool/demo/cfasm');
    await commandLine('as -b -o /spool/demo/cfraw CFDEMO.S', 'as: wrote /spool/demo/cfraw');
    const raw = await commandLine('uuencode /spool/demo/cfraw CFRAW', '\r\nend\r\n');
    assert.deepEqual(decodeUu(raw, 'CFRAW'), Buffer.from([0xb8, 173, 0, 0xc3, 0, 1, 0, 3]));
    const readCounter = /\r\n(\d+) ATA sectors read\r\n/;
    const callCounter = /\r\n(\d+) system calls\r\n/;
    const beforeRepeat = await commandLine('vmstat -s', ' ATA sectors read');
    await commandLine('as -O -b -o /spool/demo/fatrep FATREP.S', 'as: wrote /spool/demo/fatrep');
    const afterRepeat = await commandLine('vmstat -s', ' ATA sectors read');
    await commandLine('cmp -s /spool/demo/fatrep REPEAT.BIN', prompt);
    await commandLine('echo $?', '\r\n0\r\n');
    const reads = Number(afterRepeat.match(readCounter)[1]) - Number(beforeRepeat.match(readCounter)[1]);
    const calls = Number(afterRepeat.match(callCounter)[1]) - Number(beforeRepeat.match(callCounter)[1]);
    console.log(`Passed: FAT16 assembly repeats matched across chunk boundaries in ${reads} ATA reads and ${calls} system calls.`);
    await commandLine('cd /root', prompt);
    const bootstrapChecksum = execFileSync('cksum', [bootstrapKernel], { encoding: 'utf8' })
      .trim().split(/\s+/, 2).join(' ');
    await commandLine('make bootstrap', 'Assembled /usr/obj/FULL286.COM');
    await commandLine('cksum /usr/obj/FULL286.COM', '\r\n' + bootstrapChecksum + ' /usr/obj/FULL286.COM\r\n');
    if (net) {
      await commandLine('mkdir /spool/www', prompt);
      await commandLine('write /spool/www/index.html 286BSD HTTP on DOS CompactFlash', prompt);
      await checkHttp();
    }
    await commandLine('halt', 'System halted', false);
  }, '2M');
  await boot(false, async (expect, commandLine) => {
    await expect('FREEDOS BOOTED FROM CF');
    await expect('sio0: COM1 at 0x2f8, 9600 baud, 8N1');
    await expect('rootfs: ' + imageName + ' on DOS CF');
    await commandLine('stty speed 19200', '\r\n19200 baud (COM1, 8N1)\r\n');
    await commandLine('stty speed 9600', '\r\n9600 baud (COM1, 8N1)\r\n');
    await commandLine('head -n 1 /spool/message', '\r\n' + pattern + '\r\n');
    await commandLine('tail -n 1 /spool/message', '\r\n' + pattern.repeat(4) + '\r\n');
    await commandLine('/spool/demo/hello', '\r\nHello from the 80286.\r\n');
    await commandLine('/spool/demo/cfasm', prompt);
    await commandLine('echo $?', '\r\n173\r\n');
    if (net) await checkHttp();
    await commandLine('halt', 'System halted', false);
  }, '1M', disk, true);
  const result = readFileSync(disk);
  const { spoolFragments, clusterBytes } = baseline;
  assert.ok(spoolFragments.some(offset => !result.subarray(offset, offset + clusterBytes)
    .equals(baseline.bytes.subarray(offset, offset + clusterBytes))), 'No fragmented spool directory was updated');
  for (const cluster of baseline.chain) {
    const offset = baseline.storage(cluster);
    baseline.bytes.copy(result, offset, offset, offset + baseline.clusterBytes);
  }
  assert.ok(result.equals(baseline.bytes), 'Boot or write modified DOS sectors outside ' + imageName);
  console.log('Passed: FreeDOS boots from CF alone, mounts DOS files, and preserves writes in a fragmented ' + imageName + ' across reboot.');
  console.log('Passed: serial input, output, and speed changes work with the only UART at 0x2f8.');
  console.log('Passed: the native assembler reads FAT16 source and includes over 64 KiB, copies a binary range across the boundary, and keeps the executable after reboot.');
  console.log('Passed: native 32-bit seek crosses 64 KiB on FAT16, shares offsets through dup, and preserves the offset on failure.');
  console.log('Passed: zinfo verifies a 90,144-byte version 3 story on DOS CF and detects damage or truncation.');
    console.log('Passed: zrun executes jumps and conditional branches, ZSCII escapes, and packed text and abbreviations beyond 64 KiB.');
    console.log('Passed: zrun prints small and large character operands and signed decimal numbers.');
  if (net) console.log('Passed: NE2000 HTTP serves the CF page before and after reboot.');
  if (!net) await checkDosReclaim(constrained);
  baseline.setLink(baseline.chain[0], baseline.chain[0]);
  writeFileSync(disk, baseline.bytes);
  await boot(false, async (expect) => {
    await expect('rootfs: matching CF root data unavailable', false);
    await expect('CF shell unavailable.', false);
  });
  assert.ok(readFileSync(disk).equals(baseline.bytes), 'Rejected image caused a write');
  console.log('Passed: a cyclic DOS image chain is rejected without a write.');
}

let passed = false;
try {
  if (trace) console.log('FreeDOS test files in ' + scratch);
  if ((net && !sourceCache && !splitCompiler) || nativeServer || nativeServerShell) httpPort = await availablePort();
  await setupDos();
  if (sourceCache) await checkSourceCache();
  else if (nativeServerShell) await checkNativeServerShell();
  else if (splitCompiler) await checkDosSplit();
  else if (spoolPack || process.env.BSD286_TEST_SPOOLGET === '1') await checkSpoolExport();
  else if (process.env.BSD286_TEST_NATIVE_KERNEL === '1') await checkNativeKernel();
  else await checkDosCf();
  passed = true;
} finally {
  if (trace && !passed) console.error('FreeDOS test files saved in ' + scratch);
  else rmSync(scratch, { recursive: true });
}
