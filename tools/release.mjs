import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { cpSync, existsSync, linkSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import { gunzipSync } from 'node:zlib';
import {
  groupSectors, networkStore, netCatalogLba, netEditorLba, netRuntimeLba, rootLba, sectorBytes, shellBinary, shellEnd, shellLba, spoolLba,
  volumeMagic, wideGroupCount,
} from './cf-layout.mjs';
import { makeZStory, storySignal } from './z-story.mjs';
import { checkSourceDirectories } from './native-test.mjs';
import { decodeUu } from './uu.mjs';

const make = process.env.MAKE || 'make';
const qemu = process.env.QEMU || 'qemu-system-i386';
const args = process.argv.slice(2);
const xtideRelease = args.length === 1 && args[0] === '--xtide';
const serverOutput = args.length === 2 && args[0] === '--server' ? resolve(args[1]) : null;
assert.ok(!args.length || serverOutput || xtideRelease,
  'Usage: node tools/release.mjs [--server NEW-IMAGE | --xtide]');
const serverOnly = serverOutput || xtideRelease;
const xtideToolchain = xtideRelease && process.env.DOS_SPLIT_TOOLCHAIN === '1';
const xtideSubc = xtideToolchain || (xtideRelease && process.env.DOS_SPLIT_SUBC === '1');
const ne2kBase = process.env.NE2K_BASE || (xtideRelease ? '0x320' : '0x300');
assert.match(ne2kBase, /^0x[0-9a-f]{3}$/i);
const ports = ['cal', 'catn', 'colrm', 'dd', 'expand', 'expr', 'expr-match', 'file2c', 'fmt', 'fold', 'join', 'jot', 'mktemp', 'printf', 'split', 'xargs'];
const extraPorts = ['ar-write', 'atinfo', 'atinfo-json', 'awk', 'base64', 'calendar', 'clock', 'colcrt', 'column', 'comm', 'compress', 'cpio', 'ctags', 'cube', 'diff', 'du', 'from', 'fsck_cf', 'getconf', 'getent', 'getopt', 'gzip', 'hd', 'htmltext', 'ident', 'install', 'lam', 'leave', 'life', 'locate', 'locate.code', 'look', 'm4', 'mandel', 'mtree', 'nl', 'npxbench', 'paste', 'patch', 'patch-apply', 'pathchk', 'pax', 'realpath', 'rev', 'rs', 'sha256', 'sievebench', 'sleep', 'soelim', 'stat', 'tar', 'tput', 'tsort', 'ul', 'unexpand', 'unifdef', 'untar', 'unvis', 'uudecode', 'uuencode', 'vis', 'what', 'whereis', 'yes', 'zcat'];
const gamePrograms = ['arithmetic', 'banner', 'bcd', 'caesar', 'factor', 'fish', 'fortune', 'hangman', 'morse', 'number', 'patchbay', 'pig', 'pom', 'ppt', 'primes', 'quiz', 'random', 'reversi', 'zinfo', 'zrun'];
const serverPorts = ['arithmetic', 'atinfo', 'atinfo-json', 'awk', 'bcd', 'caesar', 'cal', 'calendar', 'column', 'comm', 'compress', 'cron', 'crontab', 'dd', 'diff', 'dig', 'dig-response', 'du', 'expr', 'factor', 'fetch', 'fetch-data', 'fetch-http', 'fetch-range', 'finger', 'fingerd', 'fold', 'fortune', 'ftp', 'ftpget', 'getconf', 'getopt', 'gopher', 'gopherd', 'guesthttpd', 'hangman', 'hd', 'httpd', 'httpfiles', 'install', 'irc', 'join', 'look', 'm4', 'mktemp', 'morse', 'nc', 'npxbench', 'ntpdate', 'number', 'paste', 'patch', 'pig', 'pom', 'ppt', 'primes', 'printf', 'rdate', 'rev', 'reversi', 'sha256', 'sievebench', 'split', 'syslogd', 'telnet', 'tftpd', 'tftpput', 'timeserver', 'tput', 'tsort', 'unexpand', 'unvis', 'uudecode', 'uuencode', 'vis', 'what', 'whois', 'xargs', 'yes', 'zcat', 'zinfo', 'zrun'];
const workstationTools = [...new Set([...ports, ...extraPorts, 'locate.updatedb', 'rgrep', 'tr'])];
const workstationPrograms = [...workstationTools, ...gamePrograms];
const serverPrograms = [...new Set([...workstationPrograms, ...serverPorts])];
const networkPrograms = serverPrograms.filter(name => !workstationPrograms.includes(name));
const releasePath = '/root/bin:/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/spool/bin';
const longFortune = 'At midnight the operator wrote the new kernel to a spare card';
const binaries = ['286AT.COM', '286BSD.COM', '286ATCF.COM', '286BSDCF.COM',
  '286ATVTCF.COM', '286ATCF-SPLIT.COM', '286BSDCF-SPLIT.COM', '286ATVTCF-SPLIT.COM'];
const sources = ['Makefile', 'README.md', 'docs', 'examples', 'manuals', 'ports', 'rootfs', 'src', 'tools', 'vendor', 'web-console'];
const version = readFileSync('src/abi.inc', 'utf8').match(/^%define BSD_RELEASE "(\d+\.\d+)"$/m)?.[1];
assert.ok(version, 'Could not read the release version from src/abi.inc');
assert.equal(readFileSync('README.md', 'utf8').split('\n')[0], '# 286BSD ' + version);
const nicSuffix = ne2kBase === '0x300' ? '' : '-ne' + ne2kBase.slice(2);
const serverImage = ne2kBase === '0x300' ? 'cf-server.img' : 'cf-server-ne' + ne2kBase + '.img';
const toolchainSuffix = xtideToolchain ? '-toolchain' : xtideSubc ? '-subc' : '';
const variant = xtideRelease ? '-xtide' + nicSuffix + toolchainSuffix : nicSuffix;
const output = serverOutput ?? resolve('build', `286BSD-${version}${variant}.zip`);
assert.ok(!existsSync(output), `Output already exists at ${output}`);
mkdirSync('build', { recursive: true });
const staging = mkdtempSync(resolve('build', `release-${version}.`));
const images = join(staging, 'build');
mkdirSync(images);

function run(program, args, cwd = process.cwd(), env = process.env) {
  const options = { cwd, env, stdio: 'inherit' };
  try {
    execFileSync(program, args, options);
  } catch (error) {
    if (error.code !== 'ENOENT' || program !== process.execPath || existsSync(program)) throw error;
    // A package manager can replace Node's versioned executable during a build.
    execFileSync('node', args, options);
  }
}

function imageEnvironment(programs) {
  return programs ? { ...process.env, BSD286_PORT_BIN_DIR: programs } : process.env;
}

function buildImage(target, name, { net = 0, split = 0, vtSwap = 0, wide = 1, programs } = {}) {
  const disk = join(images, name);
  run(make, [target, 'DISK=' + disk, 'NE2K_BASE=' + ne2kBase, 'CF_DIRS=1', `CF_WIDE=${wide}`,
    `CF_NET=${net}`, `CF_SPLIT_SHELL=${split}`, `CF_VT_SWAP=${vtSwap}`], process.cwd(), imageEnvironment(programs));
  return disk;
}

function checkCfImages(directory, names) {
  for (const name of names) {
    run(process.execPath, ['tools/cfspool.mjs', 'check', join(directory, name)]);
  }
}

function readDosPartition(path) {
  return dosPartition(readFileSync(path));
}

function dosPartition(disk) {
  assert.equal(disk.readUInt16LE(510), 0xaa55);
  assert.equal(disk[450], 0xda);
  const partitionStart = disk.readUInt32LE(454) * sectorBytes;
  const partitionLength = disk.readUInt32LE(458) * sectorBytes;
  assert.ok(partitionStart >= sectorBytes);
  assert.equal(partitionStart + partitionLength, disk.length);
  const partition = disk.subarray(partitionStart);
  assert.ok(partition.subarray(0, volumeMagic.length).equals(volumeMagic));
  return partition;
}

function copyDosPair(diskName, kernelName, loaderName, imageName) {
  writeFileSync(join(images, imageName), readDosPartition(join(images, diskName)));
  cpSync(join(images, kernelName), join(images, loaderName));
}

function transferInstalledState(target, seed, installed, shellPath) {
  const image = readFileSync(target);
  const partition = image.subarray(0, volumeMagic.length).equals(volumeMagic) ? image : dosPartition(image);
  assert.equal(installed.length, seed.length);
  assert.equal(partition.length, seed.length);
  assert.ok(partition.subarray(0, volumeMagic.length).equals(volumeMagic));

  const shellImage = readFileSync(shellPath);
  const shell = shellBinary(shellImage);
  const shared = [{ lba: rootLba, count: 1 }, { lba: shellLba, count: shell.sectors + 1 }, ...shell.overlays];
  if (shell.values.get('shell_editor_extra_lba') === netEditorLba) {
    const { catalogPadded, padded } = networkStore(shellImage, shell);
    shared.push({ lba: netCatalogLba, count: catalogPadded.length / sectorBytes });
    shared.push({ lba: netRuntimeLba, count: padded.length / sectorBytes });
  }
  for (const { lba, count } of shared) {
    const start = lba * sectorBytes;
    const end = start + count * sectorBytes;
    assert.ok(partition.subarray(start, end).equals(seed.subarray(start, end)), 'CF layout differs at LBA ' + lba);
  }

  // Preserve the target boot kernel and source records. Transfer only the
  // changed snapshot and spool sectors from installation under ATA.
  const spoolEnd = spoolLba + groupSectors * wideGroupCount;
  for (let lba = 0; lba < partition.length / sectorBytes; lba++) {
    const start = lba * sectorBytes;
    const end = start + sectorBytes;
    const before = seed.subarray(start, end);
    const after = installed.subarray(start, end);
    if (before.equals(after)) continue;
    const writable = (lba >= shellEnd && lba < rootLba) || (lba >= spoolLba && lba < spoolEnd);
    assert.ok(writable && partition.subarray(start, end).equals(before), 'Cannot transfer installed state at LBA ' + lba);
    after.copy(partition, start);
  }
  writeFileSync(target, image);
}

function writeXtideRelease(server, workstation) {
  const bundle = join(staging, 'xtide');
  mkdirSync(bundle);
  const disk = join(bundle, '286NET.IMG');
  const serverTarget = xtideSubc ? 'dos-cf-split-xtide' : 'dos-cf-xtide';
  const serverArgs = ['DISK=' + disk, 'XTIDE_NE2K_BASE=' + ne2kBase];
  if (xtideSubc) serverArgs.push('DOS_SPLIT_SUBC=1', 'DOS_SPLIT_DIR=' + bundle);
  if (xtideToolchain) serverArgs.push('DOS_SPLIT_TOOLCHAIN=1');
  run(make, [serverTarget, ...serverArgs], process.cwd(), imageEnvironment(server.programs));
  transferInstalledState(disk, server.seed, server.installed, 'build/shell-cf-split.bin');
  if (!xtideSubc) cpSync('build/xtide/286NET.COM', join(bundle, '286NET.COM'));
  const workstationDisk = join(bundle, '286BSD.IMG');
  run(make, ['dos-cf-xtide-workstation', 'DISK=' + workstationDisk],
    process.cwd(), imageEnvironment(workstation.programs));
  transferInstalledState(workstationDisk, workstation.seed, workstation.installed, 'build/shell-at-cf-split.bin');
  cpSync('build/xtide/286DOS.COM', join(bundle, '286DOS.COM'));
  cpSync(join(images, 'SPOOLGET.COM'), join(bundle, 'SPOOLGET.COM'));
  writeDosBootScript(bundle);
  const names = ['286NET.COM', '286NET.IMG', '286DOS.COM', '286BSD.IMG', 'SPOOLGET.COM', '286BOOT.BAT'];
  checkCfImages(bundle, ['286NET.IMG', '286BSD.IMG']);
  const checksums = names.map(name => createHash('sha256').update(readFileSync(join(bundle, name))).digest('hex') + '  ' + name);
  writeFileSync(join(bundle, 'SHA256.TXT'), checksums.join('\n') + '\n');
  const zip = join(staging, 'xtide.zip');
  run('zip', ['-q', zip, ...names, 'SHA256.TXT'], bundle);
  run('zip', ['-T', zip]);
  linkSync(zip, output);
}

function writeDosBootScript(directory) {
  const script = readFileSync('ports/286BOOT.BAT', 'ascii');
  writeFileSync(join(directory, '286BOOT.BAT'), script.replace(/\r?\n/g, '\r\n'), 'ascii');
}

async function bootImage(name, check, ram = '1M', snapshot = false) {
  const disk = join(images, name);
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', ram, '-boot', 'c', '-no-reboot',
    '-drive', `file=${disk},if=ide,format=raw`, ...(snapshot ? ['-snapshot'] : []), '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  let error;
  guest.on('error', (failure) => { error = failure; });
  guest.stdin.on('error', (failure) => { error ??= failure; });
  const closed = new Promise((done) => guest.once('close', done));
  let output = '';
  guest.stdout.setEncoding('latin1');
  guest.stdout.on('data', (chunk) => { output += chunk; });

  async function expect(fragment, prompt = true, timeout = 30000) {
    const deadline = Date.now() + timeout;
    do {
      if (output.includes(fragment) && (!prompt || output.endsWith('at286% '))) return output;
      if (guest.exitCode !== null || guest.signalCode !== null) {
        const reason = guest.signalCode ?? 'status ' + guest.exitCode;
        throw new Error(`${name}: QEMU exited with ${reason} waiting for ${JSON.stringify(fragment)}: ${output.slice(-1400)}`);
      }
      if (error) throw error;
      await pause(20);
    } while (Date.now() < deadline);
    throw new Error(`${name}: timed out waiting for ${JSON.stringify(fragment)}: ${output.slice(-1400)}`);
  }

  try {
    await expect('286BSD ' + version, true, 65000);
    await check(async (line, fragment = 'at286% ', prompt = true, timeout) => {
      output = '';
      guest.stdin.write(line + '\r');
      return expect(fragment, prompt, timeout);
    });
  } finally {
    guest.kill();
    await closed;
  }
}

async function runInstaller(command, line) {
  const log = await command(line);
  const status = await command('echo $?');
  assert.match(status, /\r\n0\r\n/, log + status);
  return log;
}

async function checkClock(command) {
  const frame = await command('clock 1', '\r\nUTC\r\n');
  assert.match(frame, /\x1b\[2J\x1b\[H/);
  assert.match(frame, /---/);
  const piped = await command('clock | cat');
  assert.match(piped, /\r\n\d{2}:\d{2}:\d{2} UTC\r\nat286% /);
  await command('clock 3601', 'usage: clock');
  await command('echo $?', '\r\n2\r\n');
  await command('man -w clock', '\r\n/usr/share/man/man1/clock.1\r\n');
}

async function checkDigests(command) {
  for (const input of ['', 'abc', 'x'.repeat(56), 'x'.repeat(64)]) {
    const digest = createHash('sha256').update(input).digest('hex');
    await command("echo -n '" + input + "' | sha256", '\r\n' + digest + '\r\n');
  }
  const stream = Buffer.from('AT\n'.repeat(342)).subarray(0, 1025);
  const streamed = createHash('sha256').update(stream).digest('hex');
  await command('yes AT | head -c 1025 | sha256', '\r\n' + streamed + '\r\n');
  const abc = createHash('sha256').update('abc').digest('hex');
  await command("echo -n abc | sha256 -qc " + abc.toUpperCase(), '\r\n' + abc + '\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command("echo -n abc | sha256 -c " + '0'.repeat(64), '\r\n' + abc + ' [ Failed ]\r\n');
  await command('echo $?', '\r\n2\r\n');
  const input = 'two words'.repeat(8);
  const md5 = createHash('md5').update(input).digest('hex');
  const empty = createHash('md5').digest('hex');
  await command("md5 -r -s '" + input + "'", '\r\n' + md5 + ' "' + input + '"\r\n');
  await command("md5 -q -s ''", '\r\n' + empty + '\r\n');
  const trial = Buffer.alloc(64 * 1024);
  for (let index = 0; index < trial.length; index++) trial[index] = index % 64;
  const digest = createHash('sha256').update(trial).digest('hex');
  // QEMU can take nearly a minute here after the workstation pipe tests.
  await command('sha256 -t', '\r\nSHA256 time trial: 64 KiB\r\n' + digest + '\r\n', true, 120000);
  await command('man sha256 | head -n 1', '\r\nSHA256(1)');
}

async function checkCompress(command) {
  // BSD compress -b 10, on two copies of "286BSD on an IBM AT\n".
  const sample = 'H52KMnDYEDKFCIg3bkCESZhESBMQQagoCDiw4MGEC0E0fBhRAQ==';
  await command(`printf 'begin-base64 644 sample\\n${sample}\\n====\\n' | uudecode -o /spool/sample.Z`);
  await command('file -b /spool/sample.Z', "\r\ncompress'd data\r\n");
  await command('zcat /spool/sample.Z | cksum', '\r\n2966369763 40\r\n');
  await command('cat /spool/sample.Z | zcat - | cksum', '\r\n2966369763 40\r\n');
  await command('zcat /spool/sample.Z | compress -b10 > /spool/copied.Z');
  await command('cmp /spool/sample.Z /spool/copied.Z && echo compress-ok', '\r\ncompress-ok\r\n');
  await command('man compress | head -n 1', '\r\nCOMPRESS(1)');
  await command('echo corrupt | zcat', 'zcat: cannot expand .Z input');
  await command('echo $?', '\r\n1\r\n');
  await command('man zcat | head -n 1', '\r\nZCAT(1)');
  await command('man tar | head -n 1', '\r\nTAR(1)');
  await command('cd /spool');
  await command('mkdir tar-src');
  await command('write tar-src/item named-archive');
  await command('tar -cf tar-src/out.tar tar-src');
  await command('file -b tar-src/item tar-src/out.tar', '\r\ntext\r\nPOSIX tar archive\r\n');
  await command('tar -tf tar-src/out.tar', '\r\ntar-src\r\ntar-src/item\r\nat286% ');
  await command('tar -xf tar-src/out.tar -C tar-missing', 'untar: cannot enter tar-missing');
  await command('echo $?', '\r\n1\r\n');
  await command('mkdir tar-dest');
  await command('tar -xf tar-src/out.tar -C tar-dest');
  await command('cmp tar-src/item tar-dest/tar-src/item && echo extract-ok', '\r\nextract-ok\r\n');
  await command('test ! -x tar-dest/tar-src/item && echo plain-mode', '\r\nplain-mode\r\n');
  await command("echo '#!/bin/sh' > tar-src/run");
  await command("echo 'echo exec-mode' >> tar-src/run");
  await command('chmod 755 tar-src/run');
  await command('tar -cf tar-src/out.tar tar-src/run');
  await command('tar -xf tar-src/out.tar -C tar-dest');
  await command('test -x tar-dest/tar-src/run && cmp tar-src/run tar-dest/tar-src/run && tar-dest/tar-src/run',
    '\r\nexec-mode\r\n');
  await command('command -v tar-dest/tar-src/run', '\r\ntar-dest/tar-src/run\r\n');
  await command('chmod 644 tar-dest/tar-src/run');
  await command('command -v tar-dest/tar-src/run');
  await command('echo $?', '\r\n1\r\n');
  await command('tar-dest/tar-src/run', 'sh: permission denied');
  await command('rm -r tar-dest');
  await command('tar -cf tar-src/out.tar tar-src/item');
  await command('tar -tf tar-src/out.tar', '\r\ntar-src/item\r\nat286% ');
  await command('tar -cf tar-src/out.tar tar-missing', 'pax: cannot archive tar-missing');
  await command('echo $?', '\r\n1\r\n');
  await command('tar -xOf tar-src/out.tar tar-src/item', '\r\nnamed-archive\r\n');
  await command('gzip -c tar-src/out.tar > tar-src/out.tar.gz');
  await command('echo $?', '\r\n0\r\n');
  await command('cat tar-src/out.tar | gzip -c > tar-src/pipe.gz');
  await command('cmp tar-src/out.tar.gz tar-src/pipe.gz && echo gzip-ok', '\r\ngzip-ok\r\n');
  const tar = await command('uuencode tar-src/out.tar release.tar', 'begin 644 release.tar');
  const gzip = await command('uuencode tar-src/out.tar.gz release.gz', 'begin 644 release.gz');
  assert.deepEqual(gunzipSync(decodeUu(gzip, 'release.gz')), decodeUu(tar, 'release.tar'));
  await command('gzip -k tar-src/item && test -f tar-src/item && echo gzip-kept', '\r\ngzip-kept\r\n');
  await command('gzip -k tar-src/item', 'gzip: cannot create tar-src/item.gz');
  await command('echo $?', '\r\n1\r\n');
  await command('gzip -c tar-src/item | cmp -s - tar-src/item.gz && echo gzip-preserved', '\r\ngzip-preserved\r\n');
  await command('gzip -c tar-src/item tar-src/item > tar-src/both.gz');
  await command('echo $?', '\r\n0\r\n');
  const members = await command('uuencode tar-src/both.gz both.gz', 'begin 644 both.gz');
  const item = gunzipSync(decodeUu(await command('uuencode tar-src/item.gz item.gz', 'begin 644 item.gz'), 'item.gz'));
  assert.deepEqual(gunzipSync(decodeUu(members, 'both.gz')), Buffer.concat([item, item]));
  await command('rm -r tar-src');
  await command('yes archive | head -c 63487 > tar-input');
  await command('wc -c tar-input', '63487 tar-input');
  await command('tar -cf - tar-input | compress > test.tar.Z');
  await command('zcat test.tar.Z | tar -tf -', '\r\ntar-input\r\n');
  await command('tar -Ztf test.tar.Z', '\r\ntar-input\r\n');
  await command('cat test.tar.Z | tar -tZf -', '\r\ntar-input\r\n');
  const member = await command('cksum tar-input');
  const checksum = member.match(/\r\n(\d+ 63487) tar-input\r\n/);
  assert.ok(checksum, member);
  await command('tar -xOZf test.tar.Z tar-input | cksum', '\r\n' + checksum[1] + '\r\n');
  await command('tar -Ztf sample.Z', 'tar: incomplete or invalid archive');
  await command('echo $?', '\r\n1\r\n');
  await command('mkdir tar-out');
  await command('tar -Zxf test.tar.Z -C tar-out');
  await command('cmp tar-out/tar-input tar-input && echo extract-ok', '\r\nextract-ok\r\n');
  await command('cd /');
  await command('rm -r /spool/tar-out /spool/tar-input /spool/test.tar.Z');
  await command('rm /spool/sample.Z /spool/copied.Z');
  await command('man cpio | head -n 4', '\r\nCPIO(1)');
  await command('cd /spool');
  await command('mkdir -p cpio-src/sub cpio-out');
  await command("printf 'hello\\000286BSD\\377' > cpio-src/sub/item");
  await command('chmod 755 cpio-src/sub/item');
  await command('echo cpio-src/sub/item | cpio -o -H newc > cpio-test');
  await command('file -b cpio-test', '\r\nSVR4 cpio archive\r\n');
  await command('cpio -it < cpio-test', '\r\ncpio-src/sub/item\r\n');
  await command('echo cpio-src/missing | cpio -o > /dev/null', 'cpio: cannot open cpio-src/missing');
  await command('echo $?', '\r\n1\r\n');
  await command('cd cpio-out');
  await command('cpio -id < ../cpio-test');
  await command('cmp cpio-src/sub/item ../cpio-src/sub/item && test -x cpio-src/sub/item && echo cpio-ok',
    '\r\ncpio-ok\r\n');
  await command('cpio -id < ../cpio-test', 'cpio: cannot open cpio-src/sub/item');
  await command('echo $?', '\r\n1\r\n');
  await command('rm cpio-src/sub/item');
  await command('head -c 132 ../cpio-test > ../cpio-short');
  await command('cpio -id < ../cpio-short', 'cpio: archive I/O error or unsupported entry');
  await command('test ! -e cpio-src/sub/item && echo cpio-clean', '\r\ncpio-clean\r\n');
  await command('cd /');
  await command('rm -r /spool/cpio-src /spool/cpio-out /spool/cpio-test /spool/cpio-short');
  await command('halt', 'System halted', false);
}

async function checkCompress13(disk) {
  const input = Buffer.concat(Array.from({ length: 750 }, (_, number) =>
    createHash('sha256').update(String(number)).digest()));
  const path = join(images, 'lzw-input');
  const digest = createHash('sha256').update(input).digest('hex');
  writeFileSync(path, input);
  run(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'lzw-input', path]);
  await bootImage(serverImage, async (command) => {
    await command('cd /spool');
    await command('compress -c -b13 lzw-input > lzw-13.Z');
    await command('echo $?', '\r\n0\r\n');
    await command('zcat lzw-13.Z | sha256', '\r\n' + digest + '\r\n');
    await command('rm lzw-input lzw-13.Z');
    await command('halt', 'System halted', false);
  }, '4M');
  rmSync(path);
}

async function installWorkstation(image) {
  await bootImage(image, async (command) => {
    const home = await command('ls -1', '\r\nhello.c\r\n');
    assert.ok(home.includes('\r\nREADME\r\n'), home);
    await command('cc hello.c', 'bytes of 80286 code');
    await command('./a.out', '\r\nHello from the 80286.\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    const tools = await runInstaller(command, 'sh /usr/src/ports/install-workstation.sh -w');
    for (const name of [...ports, ...extraPorts, 'tr']) {
      assert.ok(tools.includes('cc: wrote /spool/bin/' + name), tools);
    }
    const games = await runInstaller(command, 'make -f /usr/src/ports/games/Makefile.cf');
    for (const name of gamePrograms) {
      assert.ok(games.includes('cc: wrote /spool/bin/' + name), games);
    }
    await command('write /root/rc export PATH=' + releasePath);
    await command('halt', 'System halted', false);
  });
  await bootImage(image, async (command) => {
    const residentPaths = { rev: '/usr/bin/rev', uuencode: '/usr/bin/uuencode', sleep: '/bin/sleep' };
    for (const name of [...ports, ...extraPorts, ...gamePrograms]) {
      const path = residentPaths[name] ?? '/spool/bin/' + name;
      await command('which ' + name, '\r\n' + path + '\r\n');
    }
    await command('/spool/bin/sleep .02; echo $?', '\r\n0\r\n');
    await command('which /spool/bin/rev', '\r\n/spool/bin/rev\r\n');
    await command('which locate.updatedb', '\r\n/spool/bin/locate.updatedb\r\n');
    await command('which rgrep', '\r\n/spool/bin/rgrep\r\n');
    await checkClock(command);
    await command('npxbench 4096', '\r\nx87: 4096 roots, checksum 8966\r\n');
    await command('sievebench', '\r\nSieve passes 32, checksum 64\r\n');
    await command('pmcheck', 'Protected mode active at privilege level 3.');
    await command('echo $?', '\r\n126\r\n');
    await command('man -w column', '\r\n/usr/share/man/man1/column.1\r\n');
    await command('man -w colcrt', '\r\n/usr/share/man/man1/colcrt.1\r\n');
    await command("printf '_\\bH_\\bi\\nplain\\n' | colcrt", '\r\nHi\r\n--\r\nplain\r\n');
    await command("printf '_\\bH_\\bi\\nplain\\n' | colcrt -", '\r\nHi\r\nplain\r\n');
    await command('man -w ul', '\r\n/usr/share/man/man1/ul.1\r\n');
    await command("printf '_\\bU B\\bB _\\bX\\bX end\\n' | ul -i", '\r\nU B X end\r\n_ ! X\r\n');
    await command("printf '_\\bH\\n' | ul -t vt100 > /usr/ul-output");
    await command("printf '\\033[0;4mH\\033[0m\\n' > /usr/ul-expected");
    await command('cmp /usr/ul-output /usr/ul-expected && echo ul-ok', '\r\nul-ok\r\n');
    await command('rm /usr/ul-output /usr/ul-expected');
    await command('man -w cube', '\r\n/usr/share/man/man1/cube.1\r\n');
    await command('apropos wireframe', '\r\ncube(1) - draw a rotating wireframe cube in text\r\n');
    await command('cube 32 | cksum', '\r\n1985600094 23040\r\n');
    await command('man -w life', '\r\n/usr/share/man/man1/life.1\r\n');
    await command('life -n 4 | cksum', '\r\n1951545130 559\r\n');
    await command("printf '.....\\n.###.\\n.....\\n' | life -n 1 - | cksum", '\r\n3510508628 559\r\n');
    await command('man -w mandel', '\r\n/usr/share/man/man1/mandel.1\r\n');
    await command('mandel | cksum', '\r\n3095628850 1716\r\n');
    await command('mandel 78 40 192 | cksum', '\r\n3388763810 3200\r\n');
    await command("printf 'name:port\\nat:23\\n' | column -t -s :", 'name  port\r\nat    23\r\n');
    await command("printf 'one\\ntwo\\nthree\\nfour\\nfive\\n' | column -c 24", 'one\tthree\tfive\r\ntwo\tfour\r\n');
    await command("printf 'one\\ntwo\\nthree\\nfour\\nfive\\n' | column -x -c 24", 'one\ttwo\tthree\r\nfour\tfive\r\n');
    await command('banner -w 24 BSD | cksum', '\r\n1519452241 562\r\n');
    await command("echo '@(#)286BSD' | what -q", '\r\n286BSD\r\n');
    await command('man strings | head -n 1', '\r\nSTRINGS(1)');
    await command('whatis strings', 'strings(1) - find printable text in binary files');
    await command("printf 'abc\\000286BSD\\000xyz' | strings -t x", '\r\n4 286BSD\r\n');
    await command('npxbench -s 4096', '\r\nsoftware: 4096 roots, checksum 8966\r\n');
    await checkDigests(command);
    await command('man fmt', 'Reflow text paragraphs');
    await command('man fold | head -1', '\r\nFOLD(1)');
    await command('echo 12345678 | fold -w 3', '\r\n123\r\n456\r\n78\r\n');
    await command("printf 'alpha beta gamma\\nabcdefghijkl\\n' | fold -sw 8",
      '\r\nalpha \r\nbeta \r\ngamma\r\nabcdefgh\r\nijkl\r\n');
    await command('echo 123456 | colrm 2 4', '\r\n156\r\n');
    await command('dd if=/dev/zero bs=500 count=80 status=none | colrm 39999 40000 | cksum',
      '\r\n2961313476 39998\r\n');
    await command('man jot | head -n 1', '\r\nJOT(1)');
    await command('whatis jot', 'jot(1) - print sequential or random data');
    await command('jot -s , 5 20 0 -5', '\r\n20,15,10,5,0\r\n');
    await command('jot -s , - 3 7', '\r\n3,4,5,6,7\r\n');
    await command('jot -s , - 7 3', '\r\n7,6,5,4,3\r\n');
    await command('jot -s , 3 - 9 2', '\r\n5,7,9\r\n');
    await command('jot -s , - 3 8 2', '\r\n3,5,7\r\n');
    await command('jot -cn -s : 3 A C', '\r\nA:B:Cat286% ');
    await command('jot -n -b x -s : 3', '\r\nx:x:xat286% ');
    await command("jot -w 'run:%03d%%' -s , 3 -1 1", '\r\nrun:-01%,run:000%,run:001%\r\n');
    await command("jot -w '%05x' 2 -1 0", '\r\n0ffff\r\n00000\r\n');
    await command("jot -c -s '' 3 x z", '\r\nxyz\r\n');
    await command('jot -r -s , 10 1 6 123', '\r\n5,2,5,5,3,4,1,5,2,4\r\n');
    await command('jot -r -s , 10 6 1 123', '\r\n5,2,5,5,3,4,1,5,2,4\r\n');
    await command('jot -r -s , 3 5 5', '\r\n5,5,5\r\n');
    await command('jot -r -s , 3 - 6 123', '\r\n5,2,5\r\n');
    await command('jot -r 1 1 6 -2', 'usage: jot');
    await command('echo $?', '\r\n1\r\n');
    await command("jot -w '%d%s' 3", 'usage: jot');
    await command('echo $?', '\r\n1\r\n');
    await command("printf 'a bb c\\nd e ff\\n' | rs -T", '\r\na   d\r\nbb  e\r\nc   ff\r\n');
    await command("printf 'a::b:\\n' | rs -c: -C, 0 4", '\r\na,,b,\r\n');
    await command("printf 'a::b:\\n' | rs -s: -C, 0 4", '\r\na,b,\r\n');
    await command('jot -r -c 16 a z 123 | rs -g0 0 8', '\r\nshoskzqy\r\nhftejryw\r\n');
    await command('man rs | head -n 4', '\r\nRS(1)');
    await command('man htmltext | head -n 4', '\r\nHTMLTEXT(1)');
    await command("printf '%s' '<h1>286BSD</h1><script>hidden</script><p>2 &lt; 3 &amp; &#x41;</p>' | htmltext",
      '\r\n286BSD\r\n2 < 3 & A\r\n');
    await command('man rev | head -n 1', '\r\nREV(1)  286BSD General Commands\r\n');
    await command('man uuencode | head -n 1', '\r\nUUENCODE(1)  286BSD General Commands\r\n');
    await command("printf 'x' | uuencode -m sample", 'begin-base64 644 sample\r\neA==\r\n====');
    await command("printf 'x' > /spool/base64.src");
    await command('uuencode -m /spool/base64.src sample > /spool/base64.uue');
    await command('uudecode -o /spool/base64.out /spool/base64.uue');
    await command('cmp /spool/base64.src /spool/base64.out && echo base64-ok', '\r\nbase64-ok\r\n');
    await command("printf 'begin-base64 644 sample\\neB==\\n====\\n' > /spool/base64.bad");
    await command('uudecode -o /spool/base64.err /spool/base64.bad', 'uudecode: invalid encoding');
    await command('test ! -e /spool/base64.err && echo incomplete-file-removed', '\r\nincomplete-file-removed\r\n');
    await command("printf 'foobar' | base64 -w 3", '\r\nZm9\r\nvYm\r\nFy\r\n');
    await command('base64 -w 0 /spool/base64.src | base64 -d > /spool/base64.raw');
    await command('cmp -s /spool/base64.src /spool/base64.raw && echo raw-base64-ok', '\r\nraw-base64-ok\r\n');
    await command("printf 'eB==' | base64 -d", 'base64: invalid encoding');
    await command('echo $?', '\r\n1\r\n');
    await command('rm /spool/base64.src /spool/base64.uue /spool/base64.out /spool/base64.bad /spool/base64.raw');
    await command("printf 'a\\tb\\001\\177\\000' > /spool/vis-input");
    await command('vis -c -w -F 12 /spool/vis-input | unvis > /spool/vis-decoded');
    await command('cmp /spool/vis-input /spool/vis-decoded && echo vis-ok', '\r\nvis-ok\r\n');
    await command('man 1 unvis | head -n 1', '\r\nVIS(1)');
    await command('rm /spool/vis-input /spool/vis-decoded');
    await command('write /spool/rev-first Alpha');
    await command("printf 'Beta' | rev /spool/rev-first -", '\r\nahplA\r\nateB\r\n');
    await command('rm /spool/rev-first');
    await command("printf 'a bb ccc dddd\\nnext line\\n' | fmt 8 12 > /spool/wrapped");
    await command("printf 'a bb ccc\\ndddd next\\nline\\n' | tr -d '\\r' > /spool/wrap-ok");
    await command('cmp /spool/wrapped /spool/wrap-ok && echo fmt-ok', '\r\nfmt-ok\r\n');
    await command('rm /spool/wrapped /spool/wrap-ok');
    await command('arithmetic -r 0', 'usage: arithmetic');
    await command('pom', '\r\nThe Moon is ');
    await command('man 6 pom | head -n 3', '\r\nPOM(6)');
    await command('whereis -ms pom', '\r\npom: /usr/share/man/man6/pom.6 /usr/src/ports/games/pom.c\r\n');
    await command('whereis -bu pom nowhere', '\r\nnowhere:\r\n');
    await command('man whereis | head -n 4', '\r\nWHEREIS(1)');
    await command('bcd 286bsd', '\r\n/286BSD' + ' '.repeat(42) + '|\r\n');
    await command('man 6 bcd | head -n 1', '\r\nBCD(6)');
    await command('ppt AT', '\r\n___________\r\n| o   .  o|\r\n| o o .o  |\r\n___________\r\n');
    await command('ppt 286BSD AT | ppt -d', '\r\n286BSD AT\r\n');
    await command('man 6 ppt | head -n 1', '\r\nPPT(6)');
    await command("printf '!\\n' | hangman", 'Word: ');
    await command('write /spool/hang-words kernel');
    await command("printf 'K\\nk\\ne\\nr\\nn\\nl' | hangman -d /spool/hang-words", 'You guessed kernel.');
    await command("printf 'a\\nb\\nc\\nd\\nf\\ng\\n' | hangman -d /spool/hang-words", 'The word was kernel.');
    await command('hangman -d /spool/hang-words -m 7', 'no words match');
    await command('rm /spool/hang-words');
    await command("printf 'one:two\\n:x:\\nlast:z' | awk -F : '{print NR, $1, $2, NF}'",
      '\r\n1 one two 2\r\n2  x 3\r\n3 last z 2\r\n');
    await command(`awk 'BEGIN{print "ready", NR, NF}' /missing-input`, '\r\nready 0 0\r\n');
    await command("printf 'one:two\\n:three' | awk -F: 'END{print NR, NF, $2}'", '\r\n2 2 three\r\n');
    await command(`printf 'one:two\\n:three' | awk -F: 'BEGIN{print "start"} /one/{print NR, $1} END{print NR, NF, $2}'`,
      '\r\nstart\r\n1 one\r\n2 2 three\r\n');
    await command("awk '/.*/'", 'awk: use a literal pattern');
    await command('echo $?', '\r\n2\r\n');
    await command("printf 'lib app\\ncc lib\\ncc lib\\napp app' | tsort",
      '\r\ncc\r\nlib\r\napp\r\n');
    const cycle = await command("printf 'b tail\\na b\\nb a' | tsort", 'tsort: cycle in data');
    assert.match(cycle, /\r\na\r\nb\r\ntail\r\n|\r\nb\r\ntail\r\na\r\n/);
    await command('echo $?', '\r\n0\r\n');
    const quiet = await command("printf 'a b\\nb a' | tsort -q", 'at286% ');
    assert.doesNotMatch(quiet, /tsort: cycle/);
    await command("printf 'unpaired' | tsort", 'tsort: unpaired node');
    await command('echo $?', '\r\n1\r\n');
    await command("echo 'Az 286!' | caesar 13", '\r\nNm 286!\r\n');
    const passage = 'The quick brown fox jumps over the lazy dog. We were waiting for the train and watched the evening light fade.';
    await command("echo '" + passage + "' | caesar 7 | caesar", '\r\n' + passage + '\r\n');
    await command('caesar 26x', 'usage: caesar');
    await command('echo $?', '\r\n2\r\n');
    await command("printf '?\\nq\\n' | reversi -2", 'Legal moves: d3 c4 f5 e6\r\nX move: \r\n');
    await command('echo -n | reversi -2', 'X move: \r\n');
    await command('man 6 reversi | head -n 1', '\r\nREVERSI(6)');
    await command('man -w reversi', '\r\n/usr/share/man/man6/reversi.6\r\n');
    await command("printf 'a1\\nr\\nq\\n' | patchbay",
      'Connected 1/16, open ends 1, moves 1\r\n');
    await command('man -w 6 patchbay', '\r\n/usr/share/man/man6/patchbay.6\r\n');
    await command('fortune -l', longFortune);
    await command('look CON', '\r\nconsole\r\n');
    await command('morse SOS', '\r\n di di dit\r\n dah dah dah\r\n di di dit\r\n');
    await command('morse -r "... --- ... / ..--- ---.. -...."', '\r\nsos 286\r\n');
    await command('number 1001 286', '\r\none thousand.\r\none.\r\n...\r\ntwo hundred eighty-six.\r\n');
    await command('number -l -- -4100.050', '\r\nminus four thousand one hundred and fifty thousandths.\r\n');
    await command('factor 1 4294967295 4294967291', '\r\n1: 1\r\n4294967295: 3 5 17 257 65537\r\n4294967291: 4294967291\r\n');
    await command('factor 4294967296', 'factor: expected a decimal integer');
    await command('echo $?', '\r\n1\r\n');
    await command('primes 0 11', '\r\n2\r\n3\r\n5\r\n7\r\n');
    await command('echo +65500 | primes', '\r\n65519\r\n65521\r\n');
    await command('primes 65536 65537', 'usage: primes');
    await command('echo $?', '\r\n1\r\n');
    await command('man 6 primes | head -n 1', 'PRIMES(6)');
    await command('TMP=$(mktemp -d /tmp/build.XXXXXX)');
    await command('test -d "$TMP"');
    await command('echo $?', '\r\n0\r\n');
    await command('rmdir "$TMP"');
    await command('echo $?', '\r\n0\r\n');
    await command('TMP=$(mktemp -t fmt)');
    await command('echo "$TMP"', '\r\n/usr/tmp/fmt.');
    await command('head -c 768 /dev/zero > "$TMP"');
    await command('wc -c "$TMP"', '\r\n768 /usr/tmp/fmt.');
    await command('test -f "$TMP" && rm "$TMP" && echo mktemp-prefix-ok', '\r\nmktemp-prefix-ok\r\n');
    await command('export TMPDIR=');
    await command('TMP=$(mktemp -t fmt)');
    await command('echo "$TMP"', '\r\n/tmp/fmt.');
    await command('rm "$TMP"');
    await command('mkdir "/usr/build tmp"');
    await command('export TMPDIR="/usr/build tmp/"');
    await command('TMP=$(mktemp)');
    await command('echo "$TMP"', '\r\n/usr/build tmp/tmp.');
    await command('test -f "$TMP" && rm "$TMP" && echo mktemp-tmpdir-ok', '\r\nmktemp-tmpdir-ok\r\n');
    await command('TMP=$(mktemp -d -p /usr -t work)');
    await command('echo "$TMP"', '\r\n/usr/work.');
    await command('test -d "$TMP" && rmdir "$TMP" && echo mktemp-dir-ok', '\r\nmktemp-dir-ok\r\n');
    await command('TMP=$(mktemp -p "/usr/build tmp" rel.XXXXXX)');
    await command('echo "$TMP"', '\r\n/usr/build tmp/rel.');
    await command('test -f "$TMP" && rm "$TMP" && echo mktemp-relative-ok', '\r\nmktemp-relative-ok\r\n');
    await command('unset TMPDIR');
    await command('rmdir "/usr/build tmp"');
    await command('cal 2 2024', '\r\n25 26 27 28 29\r\n');
    await command('cal -j 9 1752', '\r\n        245 246 258 259 260\r\n');
    await command('cal -j 12 2024', '\r\n364 365 366\r\n');
    await command('man cal | head -n 1', '\r\nCAL(1)');
    await command("printf '2/29\\tLeap day\\n3/1\\tMarch begins\\n' | calendar -f - -t 29.2.2024",
      '\r\n2/29\tLeap day\r\n3/1\tMarch begins\r\n');
    await command('echo abcdef | dd bs=3 count=1 status=none', '\r\nabcat286% ');
    await command('echo -n abc | hd', '|abc|\r\n00000003\r\n');
    await command('echo alpha | paste -d , - -', '\r\nalpha,\r\n');
    await command("printf 'one\\n\\ntwo\\n' | nl -ba -nrz -w2 -s:", '\r\n01:one\r\n02:\r\n03:two\r\n');
    await command('man nl | head -n 4', '\r\nNL(1)');
    await command("printf 'inner\\n' > /spool/roff-leaf");
    await command("printf 'middle\\n.so /spool/roff-leaf\\n' > /spool/roff-body");
    await command("printf 'start\\n.so /spool/roff-body\\nend\\n' | soelim",
      '\r\nstart\r\nmiddle\r\ninner\r\nend\r\n');
    await command("printf '.so /spool/roff-absent\\n' > /spool/roff-missing");
    await command('soelim /spool/roff-missing > /spool/roff-output', 'cannot open include');
    await command('echo $?', '\r\n1\r\n');
    await command('cmp /spool/roff-missing /spool/roff-output && echo request-kept', '\r\nrequest-kept\r\n');
    await command('rm /spool/roff-leaf /spool/roff-body /spool/roff-missing /spool/roff-output');
    await command('man soelim | head -n 4', '\r\nSOELIM(1)');
    await command('yes BSD | head -n 3', '\r\nBSD\r\nBSD\r\nBSD\r\n');
    await command('yes BSD | command head -n 2', '\r\nBSD\r\nBSD\r\n');
    await command('yes BSD | command -- command /usr/bin/head -n 2', '\r\nBSD\r\nBSD\r\n');
    await command('tput cols', '\r\n80\r\n');
    await command('tput li | cat', '\r\n25\r\n');
    await command('tput -T ansi setaf 3', '\x1b[33m');
    await command('tput -T ansi Co', '\r\n8\r\n');
    await command('tput -T vt100 colors', '\r\n-1\r\n');
    await command('echo $?', '\r\n1\r\n');
    await command('tput -T xterm-256color colors', '\r\n256\r\n');
    await command('tput -T screen-256color setaf 199', '\x1b[38;5;199m');
    await command('tput -T tmux-256color setab 255', '\x1b[48;5;255m');
    await command('tput -T xterm op', '\x1b[39;49m');
    await command('tput -T ansi rmso', '\x1b[27m');
    await command('tput -T vt100 rmso', '\x1b[0m');
    await command('tput -T vt220 sc', '\x1b7');
    await command('man tput | head -n 4', '\r\nTPUT(1)');
    await command('getconf PATH', '\r\n/bin:/sbin:/usr/bin:/usr/sbin\r\n');
    await command('getconf CLK_TCK', '\r\n100\r\n');
    await command('getconf ARG_MAX', '\r\n160\r\n');
    await command('getent passwd 001000', '\r\nguest:*:1000:1000:Guest:/home/guest:/bin/sh\r\n');
    await command('getent group games 1000', '\r\ngames:*:13:games\r\nguest:*:1000:guest\r\n');
    await command('getent hosts LOCALHOST', '\r\n127.0.0.1 localhost\r\n');
    await command('getent protocols 006 TCP', '\r\ntcp\t6\tTCP\r\ntcp\t6\tTCP\r\n');
    await command('getent services 00023/tcp null/udp', '\r\ntelnet\t\t 23/tcp\r\ndiscard\t\t  9/udp\t   sink null\r\n');
    await command('getent shells', '\r\n/bin/sh\r\n');
    await command('getent services telnet/no-transport');
    await command('echo $?', '\r\n2\r\n');
    await command('man -w getent', '\r\n/usr/share/man/man1/getent.1\r\n');
    await command('getopt abo: -abo286 file', '\r\n -a -b -o 286 -- file\r\n');
    await command('man getopt | head -n 1', '\r\nGETOPT(1)');
    await command(String.raw`printf '%s\n' '$Id: example.c,v 1.2 $' | ident`, '\r\n    $Id: example.c,v 1.2 $\r\n');
    await command('man -w ident', '\r\n/usr/share/man/man1/ident.1\r\n');
    await command("printf 'define(\\140OS\\047, \\140i286\\047)dnl\\nOS\\n' | m4", '\r\ni286\r\n');
    await command("printf 'changequote([,])dnl\\ndefine([OS], [i286])dnl\\nOS\\n' | m4", '\r\ni286\r\n');
    await command('getconf -a .', '\r\nLINK_MAX: 1\r\nNAME_MAX: 56\r\nPATH_MAX: 64\r\nPIPE_BUF: 512\r\n');
    await command('getconf NAME_MAX /usr/tmp', '\r\n56\r\n');
    await command('getconf _POSIX_VERSION', '\r\nundefined\r\n');
    await command('getconf PATH_MAX /no-such-path', 'getconf: cannot read /no-such-path');
    await command('echo $?', '\r\n1\r\n');
    await command('getconf NO_SUCH_VARIABLE', 'getconf: unknown system variable NO_SUCH_VARIABLE');
    await command('echo $?', '\r\n1\r\n');
    await command("echo AbC | tr '[:upper:]' '[:lower:]'", '\r\nabc\r\n');
    await command('halt', 'System halted', false);
  });
  console.log('Verified the installed ports and root PATH after reboot on ' + image + '.');
}

async function buildBootDemos(image) {
  const systemFloppies = [
    { name: '286AT144.IMG', kernel: '286ATFD144.COM', geometry: '' },
    { name: '286AT120.IMG', kernel: '286ATFD120.COM', geometry: '-DFLOPPY_1200=1 ' },
  ];
  const makePort = 'make -f /usr/src/ports/Makefile.cf ';
  await bootImage(image, async (command) => {
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command(makePort + 'dosdemo', 'as: wrote /spool/pmdemo.com');
    await command('echo $?', '\r\n0\r\n');
    await command(makePort + '/spool/pmboot.bin', 'as: wrote /spool/pmboot.bin');
    await command('echo $?', '\r\n0\r\n');
    await command(makePort + 'cfloader', 'as: wrote /spool/cfmbr.bin');
    await command('echo $?', '\r\n0\r\n');
    for (const [index, { geometry, kernel }] of systemFloppies.entries()) {
      const floppyEnd = 1 + Math.ceil(readFileSync(join('build', kernel)).length / sectorBytes);
      const file = '/spool/floppy' + index + '.bin';
      await command('as ' + geometry + '-DFLOPPY_STORE=1 -DFLOPPY_END=' + floppyEnd +
        ' -I /usr/src/sys/kern -b -o ' + file + ' /usr/src/sys/kern/boot-test.asm', 'as: wrote ' + file);
      await command('echo $?', '\r\n0\r\n');
    }
    await command('halt', 'System halted', false);
  });
  const disk = join(images, image);
  const sectorPath = join(staging, 'pmboot.bin');
  run(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'pmdemo.com', join(images, 'PMDEMO.COM')]);
  const cfBoot = join(images, 'CFMBR.BIN');
  run(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'cfmbr.bin', cfBoot]);
  assert.deepEqual(readFileSync(cfBoot), readFileSync('build/cf-mbr.bin'));
  run(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'pmboot.bin', sectorPath]);
  const sector = readFileSync(sectorPath);
  assert.equal(sector.length, sectorBytes);
  assert.equal(sector.readUInt16LE(510), 0xaa55);
  const floppy = Buffer.alloc(1440 * 1024);
  sector.copy(floppy);
  writeFileSync(join(images, 'pmboot.img'), floppy);
  for (const [index, { name }] of systemFloppies.entries()) {
    const systemFloppy = readFileSync(join('build', name));
    const file = 'floppy' + index + '.bin';
    const floppySectorPath = join(staging, file);
    run(process.execPath, ['tools/cfspool.mjs', 'get', disk, file, floppySectorPath]);
    const floppySector = readFileSync(floppySectorPath);
    assert.deepEqual(floppySector, systemFloppy.subarray(0, sectorBytes));
    floppySector.copy(systemFloppy);
    writeFileSync(join(images, name), systemFloppy);
  }
}

async function buildSpoolExport(image) {
  await bootImage(image, async (command) => {
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('as -O -I /usr/src/sys/kern -I /usr/src/ports -b -o /spool/spoolget.com /usr/src/ports/spoolget.s',
      'as: wrote /spool/spoolget.com');
    await command('echo $?', '\r\n0\r\n');
    await command('halt', 'System halted', false);
  });
  run(process.execPath, ['tools/cfspool.mjs', 'get', join(images, image), 'spoolget.com',
    join(images, 'SPOOLGET.COM')]);
}

async function collectPrograms(image, names, programs) {
  const disk = join(images, image);
  for (const name of names) {
    run(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'bin/' + name, join(programs, name)]);
  }
  await bootImage(image, async (command) => {
    for (const name of names) {
      await command('rm /spool/bin/' + name);
      await command('echo $?', '\r\n0\r\n');
    }
    await command('halt', 'System halted', false);
  });
}

async function packagePrograms(image, seed, names, {
  net = 0, vtSwap = 0, programs = mkdtempSync(join(staging, 'programs.')),
} = {}) {
  const disk = join(images, image);
  await collectPrograms(image, names.filter(name => !existsSync(join(programs, name))), programs);
  for (const name of ['egrep', 'fgrep', 'mkdep', 'pico', 'shar']) {
    cpSync('ports/' + name + '.sh', join(programs, name));
  }
  const extraPrograms = process.env.BSD286_EXTRA_PORT_BIN_DIR;
  if (net && extraPrograms) {
    for (const name of readdirSync(extraPrograms)) {
      cpSync(join(extraPrograms, name), join(programs, name), { force: false, errorOnExist: true });
    }
  }
  const installed = readDosPartition(disk);
  const repacked = buildImage('cf-boot', image + '.repacked', { net, split: 1, vtSwap, programs });
  transferInstalledState(repacked, seed, installed, 'build/shell-' + (net ? '' : 'at-') + 'cf-split.bin');
  renameSync(repacked, disk);
  await bootImage(image, async (command) => {
    if (net) {
      await command('netstat', 'udp   *.514');
      await command('which irc', '\r\n/usr/bin/irc\r\n');
      await command('man irc | head -n 4', '\r\nIRC(1)');
      await command('which dig', '\r\n/usr/bin/dig\r\n');
      await command('man dig | head -n 4', '\r\nDIG(1)');
      await command('gopher', '\r\nusage: gopher ');
      await command('man 1 gopher | head -n 4', '\r\nGOPHER(1)');
      await command('gopherd', '\r\nusage: gopherd ');
      await command('man 1 gopherd | head -n 4', '\r\nGOPHERD(1)');
      await command('man 8 fingerd | head -n 4', '\r\nFINGERD(8)');
      await command('man 8 timeserver | head -n 4', '\r\nTIMESERVER(8)');
    }
    const files = await command('ls -1 /usr/bin');
    assert.equal(files.split('\r\n').filter(line => line === 'uuencode').length, 1, files);
    await command('man -w sleep', '\r\n/usr/share/man/man1/sleep.1\r\n');
    await command('/usr/bin/sleep .02; echo $?', '\r\n0\r\n');
    await command('which patchbay', '\r\n/usr/bin/patchbay\r\n');
    await command('test ! -e /usr/local && echo clean-site', '\r\nclean-site\r\n');
    await command('mkdir /usr/site-build && cd /usr/site-build');
    await command('write site-port.c int main(void){puts("site program");return 0;}');
    await command('write site-other.c int main(void){return 0;}');
    await command('mkdep site-port.c site-other.c');
    await command('cat .depend', '\r\nsite-port.o: site-port.c\r\nsite-other.o: site-other.c\r\n');
    await command('mkdep -p -f checked -DTEST=1 site-port.c');
    await command('cat checked', '\r\nsite-port: site-port.c\r\n');
    await command('mkdep -p -f checked site-port.c missing.c', 'cc: unsupported syntax or size');
    await command('echo $?', '\r\n1\r\n');
    await command('cat checked', '\r\nsite-port: site-port.c\r\n');
    await command('man -w mkdep', '\r\n/usr/share/man/man1/mkdep.1\r\n');
    await command('write Makefile PROG=site-port');
    await command('append Makefile .include <bsd.prog.mk>');
    await command('make', 'cc: wrote site-port');
    await command('make install', '/usr/local/bin/site-port');
    await command('test -w /usr/local/bin && echo site-directory', '\r\nsite-directory\r\n');
    await command('site-po\t', '\r\nsite program\r\n');
    await command('cd /root && rm -r /usr/site-build /usr/local/bin/site-port');
    await command('rmdir /usr/local/bin /usr/local');
    await command('echo $?', '\r\n0\r\n');
    for (const name of names) assert.ok(files.includes('\r\n' + name + '\r\n'), files);
    await command('lif\t-n 4 | cksum', '\r\n1951545130 559\r\n');
    await command('which shutdown', '\r\n/sbin/shutdown\r\n');
    await command('man -w 1 pathchk', '\r\n/usr/share/man/man1/pathchk.1\r\n');
    await command('pathchk -p reports/today && echo portable-path', '\r\nportable-path\r\n');
    await command('pathchk /etc/passwd/child', 'component is not a directory');
    await command('echo $?', '\r\n1\r\n');
    await command("printf 'first\\nold\\nlast\\n' > /usr/patch-old");
    await command("printf '2c2\\n< old\\n---\\n> new\\n' > /usr/patch-delta");
    await command('patch -o /usr/patch-old /usr/patch-old /usr/patch-delta');
    await command('echo $?', '\r\n0\r\n');
    await command('cat /usr/patch-old', '\r\nfirst\r\nnew\r\nlast\r\n');
    await command('rm /usr/patch-old /usr/patch-delta');
    await command('whatis as', '\r\nas(1) - assemble 80286 machine code\r\n');
    await command('man -w as', '\r\n/usr/share/man/man1/as.1\r\n');
    await command('man -w 6 quiz', '\r\n/usr/share/man/man6/quiz.6\r\n');
    await command("printf '\\nquit\\n' | quiz purpose command", '0 correct, 1 revealed');
    await command('which column', '\r\n/usr/bin/column\r\n');
    await command('which nl', '\r\n/usr/bin/nl\r\n');
    await command('whatis nl', '\r\nnl(1) - number lines\r\n');
    await command('man leave | head -n 4', '\r\nLEAVE(1)');
    const reminder = await command('leave +0000; sleep 2', 'Time to leave!');
    const reminderPid = reminder.match(/Alarm set for \d\d:\d\d UTC \(pid (\d+)\)/)?.[1];
    assert.ok(reminderPid, reminder);
    await command('kill ' + reminderPid);
    await command('whatis pom', '\r\npom(6) - display the phase of the Moon\r\n');
    await command('whatis soelim', '\r\nsoelim(1) - expand roff file inclusion requests\r\n');
    await command('man -w ctags', '\r\n/usr/share/man/man1/ctags.1\r\n');
    await command('ctags -f - /root/hello.c', '\r\nmain\t/root/hello.c\t3\r\n');
    await command("printf '%s\\n' 'int decorated(void) __attribute__((unused)) { return 0; }' > /usr/ctags-check.c");
    await command("printf '%s\\n' 'int prototype(void) __attribute__((unused));' >> /usr/ctags-check.c");
    await command("printf '%s\\n' 'struct __attribute__((packed)) { int value; } item;' >> /usr/ctags-check.c");
    const attributed = await command('ctags -f - /usr/ctags-check.c', '\r\ndecorated\t/usr/ctags-check.c\t1\r\n');
    assert.doesNotMatch(attributed, /\r\n(?:prototype|struct)\t/);
    await command('rm /usr/ctags-check.c');
    await command('man -w 8 mtree', '\r\n/usr/share/man/man8/mtree.8\r\n');
    await command('mkdir -p /usr/mtree-check/sub');
    await command('write "/usr/mtree-check/sub/with space" sample');
    await command('chmod +x "/usr/mtree-check/sub/with space" && echo mode-set', '\r\nmode-set\r\n');
    await command('mtree -c -p /usr/mtree-check',
      '\r\n. type=dir\r\nsub type=dir\r\nwith\\040space type=file size=8\r\n..\r\n..\r\n');
    await command('mtree -cd -p /usr/mtree-check', '\r\n. type=dir\r\nsub type=dir\r\n..\r\n..\r\n');
    await command('rm -r /usr/mtree-check');
    const joinRows = ['L'.repeat(100), 'M'.repeat(100)];
    await command('write /usr/join-left b:' + joinRows[0]);
    await command('append /usr/join-left b:' + joinRows[1]);
    await command('write /usr/join-right b:R1');
    await command('append /usr/join-right b:R2');
    const joined = '\r\n' + joinRows.flatMap(row => ['R1', 'R2'].map(field =>
      'b:' + row + ':' + field + '\r\n')).join('');
    await command('join -t : /usr/join-left /usr/join-right', joined);
    await command('cat /usr/join-left | join -t : - /usr/join-right', joined);
    await command('rm /usr/join-left /usr/join-right');
    await command('whatis unifdef', '\r\nunifdef(1) - remove conditional source lines\r\n');
    await command('man -w unifdef', '\r\n/usr/share/man/man1/unifdef.1\r\n');
    const selected = await command("printf 'before\\n#/* flag */ifdef AT\\nchosen\\n#else\\nskipped\\n#endif\\nafter\\n' | unifdef -DAT",
      '\r\nbefore\r\nchosen\r\nafter\r\n');
    assert.doesNotMatch(selected, /\r\n(?:skipped|#endif)\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command('whatis locate', '\r\nlocate(1) - find pathnames in a compressed database\r\n');
    await command('man -w locate', '\r\n/usr/share/man/man1/locate.1\r\n');
    await command('locate /bin/sh', '\r\n/bin/sh\r\n');
    await command('locate -i kernel.asm', '\r\n/usr/src/sys/kern/kernel.asm\r\n');
    await command("locate -c '/usr/bin/locate*'", '\r\n3\r\n');
    await command("printf '%s\\n' /etc/hosts /usr/src/clock.s | locate.code > /usr/locate-test.db");
    await command('echo $?', '\r\n0\r\n');
    await command('locate -d /usr/locate-test.db clock', '\r\n/usr/src/clock.s\r\n');
    await command('rm /usr/locate-test.db');
    await command('write /usr/locate-release-probe local file');
    await command('locate.updatedb');
    await command('echo $?', '\r\n0\r\n');
    await command('locate locate-release-probe', '\r\n/usr/locate-release-probe\r\n');
    await command('locate /usr/.locate.');
    await command('echo $?', '\r\n1\r\n');
    await command('rm /usr/locate.database /usr/locate-release-probe');
    await command('whatis realpath', '\r\nrealpath(1) - print absolute filesystem paths\r\n');
    await command('man realpath | head -n 3', '\r\nREALPATH(1)');
    await command('cd /etc');
    await command('realpath', '\r\n/etc\r\n');
    await command('realpath ./passwd ../etc///hosts ///', '\r\n/etc/passwd\r\n/etc/hosts\r\n/\r\n');
    await command('realpath passwd/..', 'passwd/..: Not a directory');
    await command('echo $?', '\r\n1\r\n');
    const paths = await command('realpath -q no-such-dir/.. ./hosts', '\r\n/etc/hosts\r\n');
    assert.doesNotMatch(paths, /realpath:.*No such file/);
    await command('echo $?', '\r\n1\r\n');
    await command('cd /root');
    await command('which pico', '\r\n/usr/bin/pico\r\n');
    await command('whatis pico', '\r\npico(1) - edit a file with Pico-style shortcuts\r\n');
    await command('pico', '\r\nusage: pico file\r\n');
    await command('echo $?', '\r\n1\r\n');
    await command("printf 'at-6\\nxt-4\\npc-8\\n' | egrep '^(at|xt)-[0-9]+$'", '\r\nat-6\r\nxt-4\r\n');
    await command("printf 'a.b\\nab\\n' | fgrep -nx 'a.b'", '\r\n1:a.b\r\n');
    await command('fgrep -q "missing pattern" /etc/hosts');
    await command('echo $?', '\r\n1\r\n');
    await command('man -w egrep', '\r\n/usr/share/man/man1/egrep.1\r\n');
    await command('man -w fgrep', '\r\n/usr/share/man/man1/fgrep.1\r\n');
    await command('man -w rgrep', '\r\n/usr/share/man/man1/rgrep.1\r\n');
    await command('mkdir -p "/usr/rgrep-test/sub dir"');
    await command('write "/usr/rgrep-test/sub dir/hit file" tested line');
    await command('write "/usr/rgrep-test/other file" tested again');
    await command('rgrep tested "/usr/rgrep-test/sub dir" "/usr/rgrep-test/other file"',
      '\r\n/usr/rgrep-test/sub dir/hit file:1:tested line\r\n/usr/rgrep-test/other file:1:tested again\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('rgrep missing /usr/rgrep-test');
    await command('echo $?', '\r\n1\r\n');
    await command('rgrep tested /nonexistent', 'find: /nonexistent: No such file');
    await command('echo $?', '\r\n2\r\n');
    await command('rm -rf /usr/rgrep-test');
    await command('whatis whereis', '\r\nwhereis(1) - find binaries, manuals, and sources\r\n');
    await command("printf 'quick apple, yellow rhythm QUEEN\\nEOF' | pig",
      '\r\nickquay appleway, yelloway ythmrhay EENQUay\r\nEOFwayat286% ');
    await command('man 6 pig | head -n 1', '\r\nPIG(6)');
    await command("printf 'sample-one\\nsample-two' | random 1",
      '\r\nsample-one\r\nsample-twoat286% ');
    await command('random -e 1 && echo roll-ok', '\r\nroll-ok\r\n');
    await command('man 6 random | head -n 1', '\r\nRANDOM(6)');
    const fish = await command('echo quit | fish', '\r\nGo Fish.');
    assert.ok(fish.endsWith('Rank to request: \r\nat286% '), fish);
    await command('echo $?', '\r\n0\r\n');
    await command('man 6 fish | head -n 1', '\r\nFISH(6)');
    await command('test -x /usr/bin/column && test ! -w /usr/bin/column && echo packaged', '\r\npackaged\r\n');
    await command('ls -lF /usr/bin/column', '\r\n-r-xr-xr-x ');
    await command("printf 'name:port\\nat:23\\n' | column -t -s :", 'name  port\r\nat    23\r\n');
    await command('mkdir /usr/shar-source');
    await command('cd /usr/shar-source');
    await command('mkdir project');
    await command("printf 'int main(void) {return 0;}\\n' > project/main.c");
    await command('which shar', '\r\n/usr/bin/shar\r\n');
    await command('test -x /usr/bin/shar && echo executable', '\r\nexecutable\r\n');
    await command('file -b /usr/bin/shar', '\r\ntext\r\n');
    await command('file -b /usr/bin/column', '\r\n286BSD native i286 executable\r\n');
    await command('man shar | head -n 3', 'SHAR(1)');
    await command('shar ../project', '\r\nshar: invalid relative path ../project\r\n');
    await command('echo $?', '\r\n66\r\n');
    await command('shar project project/main.c > /usr/demo.shar');
    await command('echo $?', '\r\n0\r\n');
    await command('head -n 1 /usr/demo.shar', '# This is a shell archive.');
    await command('mkdir /usr/shar-target');
    await command('cd /usr/shar-target');
    await command('sh /usr/demo.shar', '\r\nc - project\r\nx - project/main.c\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('cmp project/main.c /usr/shar-source/project/main.c && echo shar-ok', '\r\nshar-ok\r\n');
    await command('cd /');
    await command('rm -r /usr/shar-source /usr/shar-target /usr/demo.shar');
    const storySum = execFileSync('cksum', [join(images, 'MIDNIGHT.Z3')], { encoding: 'ascii' })
      .split(/\s+/, 2).join(' ');
    await command('cksum /usr/share/games/midnight.z3', '\r\n' + storySum + ' /usr/share/games/midnight.z3\r\n');
    const story = readFileSync(join(images, 'MIDNIGHT.Z3'));
    await command('zinfo /usr/share/games/midnight.z3',
      '\r\nVerified ' + story.readUInt16BE(26) + ' story words, checksum ' + story.readUInt16BE(28) + '\r\n');
    await command("echo '6 + 8' | xargs expr", '\r\n14\r\n');
    await command(String.raw`expr '--srcdir=/usr/probe' : '[^=]*=\(.*\)'`, '\r\n/usr/probe\r\n');
    await command('zrun /usr/share/games/midnight.z3', storySignal);
    const usage = await command('df -i /spool');
    const fields = usage.split('\r\n').find(row => row.startsWith('usrfs '))?.split(/\s+/);
    // Each group can be rebuilt using the same available writable file slots.
    const buildSlots = Math.max(workstationTools.length, gamePrograms.length,
      net ? networkPrograms.length : 0);
    assert.ok(fields && Number(fields[6]) >= buildSlots, usage);
    await command('halt', 'System halted', false);
  });
  return { programs, seed, installed };
}

async function buildWorkstation(image, { vtSwap = 0, demos = false, dos = false } = {}) {
  const disk = buildImage('cf-boot', image, { vtSwap, split: 1 });
  const seed = readDosPartition(disk);
  await installWorkstation(image);
  // Put the ports in the read-only catalog to free assembler scratch slots.
  const workstation = await packagePrograms(image, seed, workstationPrograms, { vtSwap });
  if (demos) await buildBootDemos(image);
  if (dos) await buildSpoolExport(image);
  return workstation;
}

try {
  writeFileSync(join(images, 'MIDNIGHT.Z3'), makeZStory());
  if (!serverOnly) {
    run(make, ['all', 'test-floppy-store', ...binaries.map((name) => 'build/' + name)]);
    for (const name of binaries) cpSync('build/' + name, join(images, name));
    await buildWorkstation('cf-boot.img');
  }
  const serverDisk = buildImage('cf-boot', serverImage, { net: 1, split: 1 });
  const serverSeed = readDosPartition(serverDisk);
  const compiled = mkdtempSync(join(staging, 'server-programs.'));
  await bootImage(serverImage, async (command) => {
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await runInstaller(command, 'sh /usr/src/ports/install-workstation.sh');
    await command('halt', 'System halted', false);
  });
  // Export the workstation tools before compiling the network tools so
  // the build can use the same writable file slots for both batches.
  await collectPrograms(serverImage, workstationPrograms, compiled);
  await bootImage(serverImage, async (command) => {
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('mkdir /usr/www && cp /usr/src/examples/www/index.html /usr/www/index.html');
    await command('echo $?', '\r\n0\r\n');
    await command('mkdir /usr/gopher && cp /usr/src/examples/gopher/gophermap /usr/gopher/gophermap');
    await command('echo $?', '\r\n0\r\n');
    await command('cp /usr/src/examples/gopher/welcome.txt /usr/gopher/welcome.txt');
    await command('echo $?', '\r\n0\r\n');
    await command('mkdir /usr/finger && cp /usr/src/examples/finger/index /usr/finger/index');
    await command('echo $?', '\r\n0\r\n');
    await command('cp /usr/src/examples/finger/guest /usr/finger/guest');
    await command('echo $?', '\r\n0\r\n');
    const installed = await runInstaller(command, 'sh /usr/src/ports/install-server.sh -n');
    for (const name of networkPrograms.filter(name => name !== 'crontab')) {
      assert.ok(installed.includes('cc: wrote /spool/bin/' + name + '\r\n'), installed);
    }
    await command('test -x /spool/bin/crontab && echo installed-crontab', '\r\ninstalled-crontab\r\n');
    await command('write /root/rc export PATH=' + releasePath);
    if (xtideRelease) {
      await command('write /root/rc.conf ifconfig_ne0=DHCP');
      await command('echo $?', '\r\n0\r\n');
    }
    await command('halt', 'System halted', false);
  });
  const server = await packagePrograms(serverImage, serverSeed, serverPrograms, { net: 1, programs: compiled });
  await bootImage(serverImage, async (command) => {
    await command('gopherd /usr/gopher &', 'started PID');
    await command('netstat -an', 'tcp   *.7070');
    await command('gopher -p 7070 127.0.0.1', '0Welcome to 286BSD');
    await command('gopher -p 7070 127.0.0.1 welcome.txt', 'Welcome to the 286BSD Gopher server.');
    await command('echo $?', '\r\n0\r\n');
  }, '1M', true);
  await bootImage(serverImage, async (command) => {
    await command('man 8 fingerd | head -n 1', '\r\nFINGERD(8)');
    await command('fingerd /usr/finger 7979 &', 'started PID');
    await command('netstat -an', 'tcp   *.7979');
    await command('finger @127.0.0.1:7979', '\r\nLogin    Name\r\n guest   Guest\r\n');
    await command('finger -l guest@127.0.0.1:7979', 'Log in as guest and run make');
    await command('echo $?', '\r\n0\r\n');
  }, '1M', true);
  await bootImage(serverImage, async (command) => {
    if (xtideRelease) await command('cat /root/rc.conf', '\r\nifconfig_ne0=DHCP\r\n');
    await checkClock(command);
    await command('netstat', 'udp   *.514');
    await command('npxbench 4096', '\r\nx87: 4096 roots, checksum 8966\r\n');
    await command('sievebench', '\r\nSieve passes 32, checksum 64\r\n');
    await command('pmcheck', 'Protected mode active at privilege level 3.');
    await command('echo $?', '\r\n126\r\n');
    await command('make kernel /usr/src/sys/i286/clock.s', 'Linked /usr/obj/286BSD.COM');
    const kernelSum = execFileSync('cksum', ['build/286BSDCF-SPLIT.COM'], { encoding: 'ascii' }).split(/\s+/, 2).join(' ');
    await command('cksum /usr/obj/286BSD.COM', '\r\n' + kernelSum + ' /usr/obj/286BSD.COM\r\n');
    const bootLog = await command('dmesg', 'wdc0: ATA PIO');
    const faultRecord = /^Fault pid vec ip cs flags sp ss err \d+ 13 \d+ \d+ \d+ \d+ \d+ 0\r\n/m;
    assert.match(bootLog, faultRecord);
    await checkDigests(command);
    const atinfo = await command('atinfo -g', 'Content-Type: text/plain\r\n\r\n');
    assert.match(atinfo, /\r\n\/spool: \d+ used, \d+ free slots\r\n/);
    const memory = atinfo.match(/\r\nKiB total=(\d+) resident=(\d+) free=(\d+) kernel=(\d+) reserved=(\d+) unmanaged=(\d+)\r\n/);
    assert.ok(memory, atinfo);
    assert.equal(Number(memory[1]), memory.slice(2).reduce((sum, value) => sum + Number(value), 0));
    await command('top -b 1', `Mem: ${memory[1]}K total`);
    assert.equal(atinfo.replace('atinfo -g\r\nContent-Type: text/plain\r\n\r\n', '')
      .replace(/\/spool: \d+ used, \d+ free slots\r\n/, '').replace(memory[0].slice(2), ''),
      bootLog.replace('dmesg\r\n', '').replace(faultRecord, ''));
    await command('getconf OPEN_MAX', '\r\n10\r\n');
    await command('getopt ao: -a -o 286 -- -b', '\r\n -a -o 286 -- -b\r\n');
    await command('getopt o: -o', 'getopt: argument required for o');
    await command('echo $?', '\r\n1\r\n');
    await command("awk -F: '/root/ {print $1, NF}' /etc/passwd", '\r\nroot 7\r\n');
    await command("printf 'build link\\nlink install' | tsort", '\r\nbuild\r\nlink\r\ninstall\r\n');
    await command('getconf PATH_MAX /spool', '\r\n64\r\n');
    await command("stat -f '%HT%T' /etc /dev/null /dev/zero", '\r\nDirectory/\r\nCharacter Device\r\nCharacter Device\r\n');
    await command('write /usr/stat-mode specimen');
    await command('chmod +x /usr/stat-mode');
    await command("stat -f '%p %Op %Lp %Hp %Mp %Sp %SHp %SMp %SLp %T' /usr/stat-mode",
      '\r\n100755 100755 755 10 0 -rwxr-xr-x rwx r-x r-x *\r\n');
    await command('chmod -x /usr/stat-mode');
    await command("stat -f '%p %Lp %Sp %T' /usr/stat-mode", '\r\n100644 644 -rw-r--r-- \r\n');
    await command("stat -f '%Sz' /usr/stat-mode", 'stat: invalid format');
    await command('echo $?', '\r\n2\r\n');
    await command('rm /usr/stat-mode');
    await command('ls -l /dev/zero', '\r\ncrw-r--r-- ');
    await command('dd if=/dev/zero bs=512 count=3 status=none | cksum', '\r\n3849957965 1536\r\n');
    await command('man stat | head -n 1', '\r\nSTAT(1)');
    await command("printf 'x\\ny\\n' > /usr/lam-left");
    await command("printf '12345\\r\\n' > /usr/lam-right");
    await command('lam /usr/lam-left -s: -p04.3 /usr/lam-right', '\r\nx:0123\r\ny:0000\r\n');
    await command("printf '1\\n2\\n3\\n' | lam - -", '\r\n12\r\n3\r\n');
    const lamFirst = 'x'.repeat(79);
    const lamSecond = 'y'.repeat(36);
    await command('write /usr/lam-input ' + lamFirst);
    await command('append /usr/lam-input ' + lamSecond);
    await command('append /usr/lam-input tail');
    await command('lam - -s: - < /usr/lam-input > /usr/lam-result');
    const lamDigest = createHash('sha256').update(lamFirst + ':' + lamSecond + '\ntail:\n').digest('hex');
    await command('sha256 -q /usr/lam-result', '\r\n' + lamDigest + '\r\n');
    await command('rm /usr/lam-input /usr/lam-result');
    const mailbox = '/usr/src/examples/mail/notes.mbox';
    const mailFirst = 'From operator@example.invalid Tue Jan  5 20:15:00 1999';
    const mailSecond = 'From postmaster@example.invalid Wed Jan  6 09:30:00 1999';
    await command('from -f ' + mailbox, '\r\n' + mailFirst + '\r\n' + mailSecond + '\r\n');
    const filteredMail = await command('from -s PostMASTER -f - < ' + mailbox, '\r\n' + mailSecond + '\r\n');
    assert.ok(!filteredMail.includes(mailFirst), filteredMail);
    await command('man -w from', '\r\n/usr/share/man/man1/from.1\r\n');
    await command('ar qc /usr/release.a /etc/fstab');
    await command('ar -q /usr/release.a /etc/services');
    await command('ar t /usr/release.a', '\r\nfstab\r\nservices\r\n');
    await command('ar p /usr/release.a fstab > /usr/release-fstab');
    await command('cmp /etc/fstab /usr/release-fstab && echo ar-ok', '\r\nar-ok\r\n');
    await command('rm /usr/release.a /usr/release-fstab');
    await command('man -w lam', '\r\n/usr/share/man/man1/lam.1\r\n');
    await command('man lam | head -n 4', '\r\nLAM(1)');
    await command('man cut | head -n 4', '\r\nCUT(1)');
    await command('man 8 timeserver | head -n 1', '\r\nTIMESERVER(8)');
    await command('rm /usr/lam-left /usr/lam-right');
    await command('basename -s .c /usr/src/one.c /root/two.c', '\r\none\r\ntwo\r\n');
    await command('dirname /usr/src/one.c /root/two.c', '\r\n/usr/src\r\n/root\r\n');
    const rotated = Buffer.from('Nm\n'.repeat(513)).subarray(0, 1537);
    const rotatedChecksum = createHash('md5').update(rotated).digest('hex');
    await command('yes Az | head -c 1537 | caesar 13 | md5', '\r\n' + rotatedChecksum + '\r\n');
    await command('echo -n abc | hd -n 2', '|ab|\r\n00000002\r\n');
    await command('hexdump -C -s 65536 -n 1 /dev/zero', '|.|\r\n00010001\r\n');
    const wideDump = await command('hd -n 65537 /dev/zero', '\r\n00010001\r\n');
    assert.match(wideDump, /^\*\r\n00010000  00 .*\|\.\|\r\n00010001\r\n/m);
    const answer = Buffer.from('BSD\n'.repeat(385)).subarray(0, 1537);
    const checksum = createHash('md5').update(answer).digest('hex');
    await command('yes BSD | head -c 1537 | md5', '\r\n' + checksum + '\r\n');
    await command('yes BSD | head -c 1537 | tee /spool/tee-a /spool/tee-b | md5', '\r\n' + checksum + '\r\n');
    await command('cmp -s /spool/tee-a /spool/tee-b && echo tee-ok', '\r\ntee-ok\r\n');
    await command('md5 -q /spool/tee-a', '\r\n' + checksum + '\r\n');
    await command('rm -v /spool/tee-a /spool/tee-b', '\r\n/spool/tee-a\r\n/spool/tee-b\r\n');
    await command('man tee | head -n 1', '\r\nTEE(1)');
    await command('echo alpha | paste -d , - -', '\r\nalpha,\r\n');
    await command("printf '%s %04x\\n' ready 0x2a", '\r\nready 002a\r\n');
    await command("echo alpha beta | xargs -n1 printf '[%s]\\n'", '\r\n[alpha]\r\n[beta]\r\n');
    await command('VALUE=$(expr 40 + 2)');
    await command('echo "$VALUE"', '\r\n42\r\n');
    await command('echo aaabbbccc | tr -ds b ac', '\r\nac\r\n');
    await command('arithmetic -r 0', 'usage: arithmetic');
    await command('pom', '\r\nThe Moon is ');
    await command('man 6 pom | head -n 3', '\r\nPOM(6)');
    await command('whereis -ms pom', '\r\npom: /usr/share/man/man6/pom.6 /usr/src/ports/games/pom.c\r\n');
    await command('whereis -bu pom nowhere', '\r\nnowhere:\r\n');
    await command('man whereis | head -n 4', '\r\nWHEREIS(1)');
    await command("printf 'QR\\n' | bcd", '\r\n/QR' + ' '.repeat(46) + '|\r\n');
    await command("printf '?\\nq\\n' | reversi -2", 'Legal moves: d3 c4 f5 e6\r\nX move: \r\n');
    await command('man 6 reversi | head -n 1', '\r\nREVERSI(6)');
    await command('man -w 6 reversi', '\r\n/usr/share/man/man6/reversi.6\r\n');
    await command('fortune -l', longFortune);
    await command('echo .5 | number -l', '\r\nfive tenths.\r\n');
    const factors = await command('echo 2047 +0000065537 0 3 | factor', '\r\n2047: 23 89\r\n65537: 65537\r\n');
    assert.ok(!factors.includes('\r\n3:'));
    await command("printf 'SoS 286?\\r\\n' | morse -s | morse -r", '\r\nsos 286?\r\n');
    await command("printf '%s' '... --- ...' | morse -r", '\r\nsos\r\n');
    await command('morse -rs', 'usage: morse');
    await command('echo $?', '\r\n1\r\n');
    await command('number ' + '1' + '0'.repeat(32), '\r\none hundred nonillion.\r\n');
    await command('number ' + '1' + '0'.repeat(33), 'number: invalid number or over 33 digits');
    await command('echo $?', '\r\n1\r\n');
    await command('zrun /usr/share/games/midnight.z3', storySignal);
    await command('date 2402291722.00', '2024-02-29 17:22:');
    await command('write /tmp/task.c int main(int argc, char **argv){ int i; if(argc<2 || getchar()!=-1) return 9; for(i=1;i<argc;i++) puts(argv[i]); return 0; }');
    await command('cc -o /tmp/task /tmp/task.c', 'cc: wrote /tmp/task');
    const schedules = [
      '22 17 29 2 4 /tmp/task calendar-match',
      '22 17 1 2 4 /tmp/task weekday-match',
      '22 17 29 2 7 /tmp/task date-match',
      '20-24/2,59 16-18 15,29 1-3 1 /tmp/task range-match',
      '*/11 17 */2 2 4 /tmp/task stepped-match',
      '22 17 * FeB-dEC/2 TuE-SAT/2 /tmp/task named-match',
      '22 17 * 2 3 /tmp/task wrong-weekday',
      '22 17 28 2 * /tmp/task wrong-date',
      '23 17 * * * /tmp/task wrong-minute',
      '22 17 */2 2 1 /tmp/task wrong-stepped-day',
      '@reboot /tmp/task wrong-reboot',
    ];
    for (const [index, entry] of schedules.entries()) {
      await command((index ? 'append' : 'write') + ' /tmp/crontab ' + entry);
    }
    const checkSchedule = await command('cron -c /tmp/crontab');
    assert.doesNotMatch(checkSchedule, /-match|invalid entry/);
    await command('echo $?', '\r\n0\r\n');
    const jobs = await command('cron -n /tmp/crontab', '\r\ncalendar-match\r\n');
    assert.ok(jobs.includes('\r\nweekday-match\r\n') && jobs.includes('\r\ndate-match\r\n'), jobs);
    assert.ok(jobs.includes('\r\nrange-match\r\n') && jobs.includes('\r\nstepped-match\r\n'), jobs);
    assert.match(jobs, /\r\nnamed-match\r\n/);
    assert.ok(!jobs.includes('wrong-'), jobs);
    await command('echo $?', '\r\n0\r\n');
    await command('write /tmp/badcron */0 17 * * * /tmp/task wrong-invalid');
    await command('append /tmp/badcron */11 17 * * * /tmp/no-job');
    await command('append /tmp/badcron 22 17 * * * /tmp/task after-failed-job');
    const rejected = await command('cron -n /tmp/badcron', '\r\ncron: invalid entry or job failed\r\n');
    assert.match(rejected, /\r\nafter-failed-job\r\n/);
    assert.doesNotMatch(rejected, /\r\nwrong-invalid\r\n|cannot read crontab/);
    await command('echo $?', '\r\n1\r\n');
    await command(`printf '%s\\n' '* * * * * /tmp/task "two words" "" a\\ b c d e f' > /tmp/argcron`);
    await command('cron -n /tmp/argcron', '\r\ntwo words\r\n\r\na b\r\nc\r\nd\r\ne\r\nf\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command(`printf '%s\\n' '23 17 * * * /tmp/task "unterminated' >> /tmp/argcron`);
    const checkArguments = await command('cron -c /tmp/argcron', '\r\ncron: invalid entry or job failed\r\n');
    assert.doesNotMatch(checkArguments, /two words/);
    await command('echo $?', '\r\n1\r\n');
    await command('append /tmp/badcron * * * * * /tmp/task overflow b c d e f g h');
    await command(`printf '%s\\n' '* * * * * /tmp/task "unterminated' >> /tmp/badcron`);
    await command('append /tmp/badcron * * * february thu /tmp/task wrong-name');
    const badArguments = await command('cron -n /tmp/badcron', '\r\nafter-failed-job\r\n');
    assert.equal(badArguments.match(/\r\ncron: invalid entry or job failed/g)?.length, 5, badArguments);
    assert.doesNotMatch(badArguments, /\r\n(?:overflow|unterminated|wrong-name)\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command('man -w 1 crontab', '\r\n/usr/share/man/man1/crontab.1\r\n');
    await command('crontab - < /tmp/crontab');
    await command('crontab -l', '\r\n' + schedules[0] + '\r\n');
    await command('crontab /tmp/badcron', '\r\ncron: invalid entry or job failed\r\n');
    await command('cmp -s /root/crontab /tmp/crontab && echo table-preserved', '\r\ntable-preserved\r\n');
    await command('crontab -r');
    await command('crontab -l', '\r\ncrontab: no crontab for root\r\n');
    await command('fetch', '\r\nusage: fetch ');
    await command('ftpget', '\r\nusage: ftpget ');
    await command('tftpd', '\r\nusage: tftpd ');
    await command('man 8 tftpd | head -n 1', '\r\nTFTPD(8)');
    await command('tftpput', '\r\nusage: tftpput ');
    await command('ntpdate', '\r\nusage: ntpdate ');
    await command('rdate', '\r\nusage: rdate ');
    await command('man 8 rdate | head -n 1', '\r\nRDATE(8)');
    await command('guesthttpd 8081', '\r\nusage: guesthttpd PORT as guest');
    await command('man 8 guesthttpd | head -n 1', '\r\nGUESTHTTPD(8)');

    await command('ftp', '\r\n       ftp get|put|ls|dir|size HOST PORT REMOTE-PATH\r\n');
    await command('nc', '\r\nusage: nc ');
    await command('whois', '\r\nusage: whois ');
    await command('syslogd -h', '\r\nusage: syslogd [-o LOGFILE]\r\n');
    await command('halt', 'System halted', false);
  }, '1M', true);
  await bootImage(serverImage, checkCompress, '2M');
  await checkCompress13(serverDisk);
  await bootImage(serverImage, async (command) => {
    await command('test -w /usr/www/index.html && echo writable-site', '\r\nwritable-site\r\n');
    await command('fetch -o /tmp/site http://127.0.0.1/');
    await command('cmp -s /tmp/site /usr/www/index.html && echo served-site', '\r\nserved-site\r\n');
    await command('fetch http://127.0.0.1/ | htmltext',
      '\r\nThis page is served by 286BSD, a BSD-style system for the Intel 80286.\r\n');
    await checkSourceDirectories(command);
    await command('mkdir /usr/autoconf-demo');
    await command('cd /usr/autoconf-demo');
    for (const name of ['configure', 'Makefile.in', 'hello.c', 'config.guess', 'config.sub', 'install-sh']) {
      await command('cp /usr/src/examples/autoconf/' + name + ' .');
    }
    await command('chmod +x configure');
    await command('export PATH=.:$PATH');
    await command('command -v configure', '\r\n./configure\r\n');
    const configured = await command('configure --prefix=/usr/local', 'creating Makefile');
    assert.match(configured, /checking for cc\.\.\. cc/);
    assert.match(configured, /checking whether the C compiler \(cc +\) works\.\.\. yes/);
    assert.ok(configured.includes('checking host system type... i286-local-286bsd' + version));
    assert.match(configured, /checking for a BSD compatible install\.\.\. \/usr\/bin\/install -c/);
    assert.match(configured, /checking how to run the C preprocessor\.\.\. \/lib\/cpp/);
    assert.match(configured, /checking for string\.h\.\.\. yes/);
    assert.match(configured, /checking for sys\/stat\.h\.\.\. yes/);
    assert.match(configured, /checking for sys\/mman\.h\.\.\. no/);
    assert.match(configured, /checking size of int\.\.\. 2/);
    assert.match(configured, /checking size of char \*\.\.\. 2/);
    await command("grep '^HOST=' Makefile", '\r\nHOST=i286-local-286bsd' + version + '\r\n');
    await command("grep '^CPP=' Makefile", '\r\nCPP=/lib/cpp\r\n');
    await command('make', 'cc: wrote buildhello');
    await command('./buildhello', '\r\nConfigured value 286\r\nConfigured C sizes: int 2, char * 2\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('make DESTDIR=/usr/autoconf-stage install', '/usr/autoconf-stage/usr/local/bin/buildhello');
    await command('echo $?', '\r\n0\r\n');
    await command('/usr/autoconf-stage/usr/local/bin/buildhello',
      '\r\nConfigured value 286\r\nConfigured C sizes: int 2, char * 2\r\n');
    await command('halt', 'System halted', false);
  }, '2M', true);
  if (serverOutput) {
    checkCfImages(images, [serverImage]);
    linkSync(join(images, serverImage), output);
  } else if (xtideRelease) {
    const workstation = await buildWorkstation('xtide-workstation.img', { vtSwap: 1, dos: true });
    writeXtideRelease(server, workstation);
  } else {
    copyDosPair(serverImage, '286BSDCF-SPLIT.COM', '286NET.COM', '286NET.IMG');
    writeDosBootScript(images);
    await buildWorkstation('cf-lowmem.img', { vtSwap: 1, demos: true, dos: true });
    copyDosPair('cf-lowmem.img', '286ATVTCF-SPLIT.COM', '286DOS.COM', '286BSD.IMG');
    buildImage('cf-partition', 'cf-dos-partition.img', { wide: 0 });
    checkCfImages(images, [serverImage, 'cf-boot.img', 'cf-lowmem.img', 'cf-dos-partition.img', '286NET.IMG', '286BSD.IMG']);
    run(make, ['source-file', 'source-file-at', 'source-tree',
      'SOURCE_FILE=' + join(images, '286SRC.NSK'), 'AT_SOURCE_FILE=' + join(images, 'AT286SRC.NSK'),
      'TREE_FILE=' + join(images, '286TREE.NSK')]);
    for (const name of sources) {
      cpSync(name, join(staging, name), {
        recursive: true,
        filter: file => !['node_modules', '.DS_Store'].includes(basename(file)),
      });
    }
    const checksums = readdirSync(images).sort().map((name) => {
      const data = readFileSync(join(images, name));
      return createHash('sha256').update(data).digest('hex') + '  build/' + name;
    });
    writeFileSync(join(staging, 'SHA256SUMS'), checksums.join('\n') + '\n');
    const temporaryZip = join(staging, 'release.zip');
    run('zip', ['-q', '-r', temporaryZip, 'build', 'SHA256SUMS', ...sources], staging);
    run('zip', ['-T', temporaryZip]);
    linkSync(temporaryZip, output);
  }
  rmSync(staging, { recursive: true });
  console.log(output);
} catch (error) {
  console.error(`Release staging retained in ${staging}`);
  throw error;
}
