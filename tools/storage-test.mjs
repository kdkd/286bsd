import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { closeSync, ftruncateSync, mkdtempSync, openSync, readFileSync, readSync, rmSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';
import { checkHttpCf } from './http-test.mjs';
import { maxFileBytes } from './cf-layout.mjs';
import { startJob } from './native-test.mjs';

export async function checkRoot(consoleCommand, serial, hostsText = 'CF test host') {
  const arenaKiB = process.env.BSD286_CF_SPLIT === '1' ? 285 : 253;
  await consoleCommand('meminfo', `Process arenas:      ${arenaKiB} KiB`);
  if (process.env.BSD286_CF_REJECT) {
    assert.match(serial, /rootfs: matching CF root data unavailable/);
    await consoleCommand('cat /etc/passwd', 'No such file');
    await consoleCommand('diskctl mount', 'check console privileges, disk label or snapshot');
    await consoleCommand('swapctl', 'swap: disabled');
    console.log('Passed: rejected CF partition, built-in recovery shell available.');
    return false;
  }
  if (process.env.BSD286_CF_MISMATCH) {
    assert.match(serial, /rootfs: matching CF root data unavailable/);
    assert.match(serial, /disk0: CF snapshots mounted on \/tmp and homes/);
    await consoleCommand('cat /etc/passwd', 'No such file');
    await consoleCommand('cat /root/auto-save', 'private autosave');
    await consoleCommand('mount', 'spoolfs on /spool');
    console.log('Passed: a mismatched CF root still restores snapshots and mounts the spool.');
    return false;
  }
  assert.match(serial, /rootfs: CF partition, read-only files loaded on demand/);
  if (process.env.BSD286_CF_CORRUPT) {
    assert.match(serial, /disk0: CF snapshots unavailable/);
    await consoleCommand('diskctl mount', 'check console privileges, disk label or snapshot');
    await consoleCommand('mount', 'ramfs on /tmp (shared)');
    await consoleCommand('cat /etc/passwd', 'guest:*:1000:1000');
    console.log('Passed: corrupt snapshot headers rejected while CF root remains usable.');
    return false;
  }
  assert.match(serial, /disk0: CF snapshots mounted on \/tmp and homes/);
  await consoleCommand('mount', 'ramfs on /tmp (shared, CF snapshots)');
  if (process.env.BSD286_CF_AUTOSYNC) {
    await checkAutosync(consoleCommand, process.env.BSD286_CF_AUTOSYNC);
    return false;
  }
  await consoleCommand('swapctl', 'CF partition, 4 resident worker banks');
  await consoleCommand('cat /etc/hosts', hostsText);
  await consoleCommand('man 1 cc | head -n 1', 'CC(1)  286BSD General Commands');
  await consoleCommand('man sh | head -n 1', 'SH(1)  286BSD General Commands');
  if (process.env.BSD286_CF_SPLIT === '1') {
    await consoleCommand('man 1 tail | head -n 1', 'TAIL(1)');
    const path = '/usr/src/usr.bin/vgademo/vgademo.c';
    const input = readFileSync('rootfs' + path, 'ascii').replace(/\r?\n/g, '\r\n');
    const checksum = execFileSync('cksum', [], { input, encoding: 'ascii' }).trim();
    await consoleCommand('cksum ' + path, checksum + ' ' + path);
  }
  await consoleCommand('cmp /etc/hosts /etc/hosts', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('cmp /usr/src/usr.bin/true/true.c /usr/src/usr.bin/false/false.c', 'differ');
  await consoleCommand('cat /etc/passwd', 'guest:*:1000:1000');
  await consoleCommand('cat /etc/fstab', 'cfroot');
  console.log('Passed: CF root reads on demand and two-file comparison.');
  return true;
}

export async function checkSpoolSessions(command, guest, games, operator, splitShell) {
  const prompt = 'at286% ';
  await command('touch /spool/net.txt', prompt, guest);
  await command('wc -c /spool/net.txt', '\r\n0 /spool/net.txt\r\n', operator);
  await command('write /spool/net.txt from the guest', prompt, guest);
  await command('append /spool/net.txt from games', prompt, games);
  await command('cat /spool/net.txt', '\r\nfrom the guest\r\nfrom games\r\n', operator);
  await command('rm /spool/net.txt', prompt, guest);
  if (splitShell) {
    const services = readFileSync('rootfs/etc/services', 'ascii').replace(/\r?\n/g, '\r\n');
    await command('cat /etc/services > /spool/services', prompt, guest);
    await command('wc -c /spool/services', `\r\n${services.length} /spool/services\r\n`, games);
    await command('write /spool/pipe-other Z', prompt, operator);
    await command('cat /spool/services >> /spool/pipe-other', prompt, operator);
    await command('write /tmp/readpipe.c int main(void){sleep(2); return getchar();}', prompt, guest);
    await command('cc -o /tmp/readpipe /tmp/readpipe.c', 'cc: wrote /tmp/readpipe', guest);
    await Promise.all([
      command('cat /spool/services | /tmp/readpipe', prompt, guest),
      command('cat /spool/pipe-other | /tmp/readpipe', prompt, operator),
    ]);
    await command('echo $?', `\r\n${services.charCodeAt(0)}\r\n`, guest);
    await command('echo $?', '\r\n90\r\n', operator);
    await command('rm /tmp/readpipe.c', prompt, guest);
    await command('rm /tmp/readpipe', prompt, guest);
    await command('rm /spool/pipe-other', prompt, operator);
    console.log('Passed: simultaneous Telnet sessions keep separate CF pipe input.');
    await command('cmp /etc/services /spool/services', prompt, games);
    await command('echo $?', '\r\n0\r\n', games);
    await command('cmp /spool/services /etc/services', prompt, games);
    await command('echo $?', '\r\n0\r\n', games);
    await command('cp /spool/services /spool/service-copy', prompt, games);
    await command('echo appended >> /spool/service-copy', prompt, operator);
    await command('cat /spool/service-copy', '\r\n' + services + 'appended\r\n', guest);
    for (const file of ['services', 'service-copy']) await command('rm /spool/' + file, prompt);
    await command('write /spool/flow.sh if false', prompt, guest);
    for (const line of ['then', 'echo skipped', 'else', 'echo Telnet script', 'fi']) {
      await command('append /spool/flow.sh ' + line, prompt, games);
    }
    await command(`echo 'case "$HOME" in' >> /spool/flow.sh`, prompt, games);
    for (const line of ['/home/operator) echo operator arm;;', '*) echo skipped;;', 'esac']) {
      await command('append /spool/flow.sh ' + line, prompt, games);
    }
    const output = await command('sh /spool/flow.sh', '\r\nTelnet script\r\noperator arm\r\n', operator);
    assert.ok(!output.includes('skipped'));
    await command('rm /spool/flow.sh', prompt, guest);
    await command('write /spool/count.c int main(void) {return 0', prompt, guest);
    for (let line = 0; line < 10; line++) {
      await command('append /spool/count.c ' + '+1'.repeat(60), prompt, guest);
    }
    await command('append /spool/count.c ;}', prompt, guest);
    await command('cc -o /spool/count /spool/count.c', 'cc: wrote /spool/count', guest);
    await command('/spool/count', prompt, games);
    await command('echo $?', '\r\n88\r\n', games);
    await command('export PATH=/spool', prompt, operator);
    await command('which count', '\r\n/spool/count\r\n', operator);
    await command('count', prompt, operator);
    await command('echo $?', '\r\n88\r\n', operator);
    await command('which count', 'Command not found', games);
    await command('export PATH=', prompt, operator);
    await command('rm /spool/count.c', prompt, guest);
    await command('rm /spool/count', prompt, guest);
    console.log('Passed: Telnet users redirect and copy multi-sector files, run conditional CF scripts, and share large native executables.');
  }
}

export async function checkFtpCf({ command, consoleCommand, control, ftpCommand, ftpDownload, ftpUpload, httpExchange }) {
  const prompt = 'at286% ';
  await ftpCommand(control, 'CWD /cf', '550 File or directory unavailable');
  await ftpCommand(control, 'CWD /incoming', '550 File or directory unavailable');
  if (process.env.BSD286_CF_DIRS !== '1') return;
  const services = Buffer.from(readFileSync('rootfs/etc/services', 'ascii').replace(/\r?\n/g, '\r\n'));
  await consoleCommand('mkdir /spool/ftp', prompt);
  await consoleCommand('mkdir /spool/ftp/private', prompt);
  await consoleCommand('write /spool/ftp/private/hidden unlisted', prompt);
  await consoleCommand('write /spool/hidden unlisted', prompt);
  await command('cat /etc/services > /spool/ftp/services', prompt);
  await ftpCommand(control, 'CWD /', '250 Directory changed');
  assert.equal((await ftpDownload(control, 32170, 'NLST')).toString(), 'pub\r\ntmp\r\ncf\r\n');
  await ftpCommand(control, 'CWD /cf', '250 Directory changed');
  await ftpCommand(control, 'PWD', '257 "/cf"');
  assert.equal((await ftpDownload(control, 32171, 'NLST')).toString(), 'services\r\n');
  await ftpCommand(control, 'SIZE services', `213 ${services.length}\r\n`);
  await ftpCommand(control, 'SIZE /cf/../hidden', '550 File or directory unavailable');
  await ftpCommand(control, 'SIZE private/hidden', '550 File or directory unavailable');
  await ftpCommand(control, 'EPSV', '|||2120|');
  await ftpCommand(control, 'STOR /cf/services', '550 File or directory unavailable');
  assert.deepEqual(await ftpDownload(control, 32172, 'RETR /cf/services'), services);
  await ftpCommand(control, 'FEAT', ' REST STREAM\r\n');
  await ftpCommand(control, 'REST 12x', '501 Invalid restart position');
  assert.deepEqual(await ftpDownload(control, 32190, 'RETR /cf/services', true, 513), services.subarray(513));
  async function cacheCounts() {
    const status = await consoleCommand('diskctl cache', 'CF data cache hits');
    return status.match(/CF data cache hits (\d+), misses (\d+)/).slice(1).map(Number);
  }
  const beforeResume = await cacheCounts();
  assert.deepEqual(await ftpDownload(control, 32193, 'RETR /cf/services', true, 513), services.subarray(513));
  const afterResume = await cacheCounts();
  assert.ok(afterResume[0] > beforeResume[0]);
  assert.equal(afterResume[1], beforeResume[1], `Cache counts before ${beforeResume}, after ${afterResume}`);
  assert.deepEqual(await ftpDownload(control, 32191, 'RETR /cf/services', true, services.length), Buffer.alloc(0));
  await ftpCommand(control, 'EPSV', '|||2120|');
  await ftpCommand(control, 'REST 99999', '350 Restart position saved');
  await ftpCommand(control, 'RETR /cf/services', '551 Restart position exceeds file length');
  await ftpCommand(control, 'REST 1', '350 Restart position saved');
  await ftpCommand(control, 'STOR /cf/services', '504 Restart is for downloads');
  assert.deepEqual(await ftpDownload(control, 32192, 'RETR /cf/services'), services);
  console.log('Passed: FTP resumes at an exact byte offset, accepts EOF, rejects out-of-range markers, and clears each marker.');
  console.log('Passed: a resumed FTP download reused cached CF sectors without another disk read.');
  const binary = await checkFtpIncoming({ consoleCommand, control, ftpCommand, ftpDownload, ftpUpload });
  await checkHttpCf({ consoleCommand, httpExchange }, binary);
  await consoleCommand('rm /spool/ftp/services', prompt);
  await consoleCommand('rm /spool/ftp/private/hidden', prompt);
  await consoleCommand('rm /spool/hidden', prompt);
  await consoleCommand('rmdir /spool/ftp/private', prompt);
  await consoleCommand('rmdir /spool/ftp', prompt);
  await ftpCommand(control, 'SIZE /cf/services', '550 File or directory unavailable');
  console.log('Passed: optional read-only FTP export lists and retrieves multi-sector CF files byte for byte.');
}

async function checkFtpIncoming({ consoleCommand, control, ftpCommand, ftpDownload, ftpUpload }) {
  const prompt = 'at286% ';
  const binary = Buffer.alloc(maxFileBytes);
  for (let i = 0; i < binary.length; i++) binary[i] = (i * 73 + (i >> 7)) & 255;
  await consoleCommand('mkdir /spool/incoming', prompt);
  await ftpCommand(control, 'CWD /', '250 Directory changed');
  assert.equal((await ftpDownload(control, 32173, 'NLST')).toString(), 'pub\r\ntmp\r\ncf\r\nincoming\r\n');
  await ftpCommand(control, 'CWD /incoming', '250 Directory changed');
  await ftpCommand(control, 'PWD', '257 "/incoming"');
  await ftpUpload(control, 32174, 'binary', binary, '226 Transfer complete', async () => {
    await consoleCommand('cat /spool/incoming/binary', 'No such file');
  });
  await ftpCommand(control, 'SIZE binary', '550 File or directory unavailable');
  assert.equal((await ftpDownload(control, 32175, 'NLST')).toString(), 'binary\r\n');
  await ftpCommand(control, 'EPSV', '|||2120|');
  await ftpCommand(control, 'STOR binary', '550 File or directory unavailable');
  await ftpCommand(control, 'STOR ../escape', '550 File or directory unavailable');
  await consoleCommand('mv /spool/incoming/binary /spool/ftp/binary', prompt);
  assert.deepEqual(await ftpDownload(control, 32176, 'RETR /cf/binary'), binary);
  await ftpUpload(control, 32177, '/incoming/oversize', Buffer.concat([binary, Buffer.from([1])]), '552 Upload exceeds 65535 bytes');
  await ftpUpload(control, 32178, 'aborted', binary.subarray(0, 1000), '426 Data connection closed', () => true);
  await ftpUpload(control, 32179, 'collision', binary.subarray(0, 1000), '450 Incoming directory changed', async () => {
    await consoleCommand('write /spool/incoming/collision keeper', prompt);
  });
  await consoleCommand('cat /spool/incoming/collision', 'keeper');
  await consoleCommand('rm /spool/incoming/collision', prompt);
  await ftpUpload(control, 32180, 'stale', binary.subarray(0, 1025), '450 Incoming directory changed', async () => {
    await consoleCommand('rmdir /spool/incoming', prompt);
    await consoleCommand('mkdir /spool/incoming', prompt);
  });
  assert.equal((await ftpDownload(control, 32181, 'NLST')).length, 0);
  await ftpUpload(control, 32182, 'empty', Buffer.alloc(0), '226 Transfer complete');
  assert.equal((await ftpDownload(control, 32183, 'NLST')).toString(), 'empty\r\n');
  await consoleCommand('rm /spool/incoming/empty', prompt);
  await consoleCommand('rmdir /spool/incoming', prompt);
  console.log('Passed: FTP uploads to CF preserve a 65,535-byte binary, publish only after FIN, and discard failed uploads.');
  return binary;
}

async function checkAutosync(consoleCommand, mode) {
  if (mode === 'read') {
    await consoleCommand('cat /tmp/auto-save', 'shared autosave');
    await consoleCommand('cat /root/auto-save', 'private autosave');
    await consoleCommand('cat /root/off-save', 'unmount flush');
    console.log('Passed: automatic restoration of shared and private files in conventional memory.');
    return;
  }
  const generation = async () => {
    const status = await consoleCommand('diskctl', 'generation ');
    return Number(status.match(/generation (\d+)/)[1]);
  };
  const before = await generation();
  await consoleCommand('cc /usr/src/usr.bin/fdappend/fdappend.c', 'bytes of 80286 code');
  await consoleCommand('echo shared autosave | ./a.out /tmp/auto-save', 'at286% ');
  await consoleCommand('write /root/auto-save private autosave', 'at286% ');
  const deadline = Date.now() + 38000;
  let saved;
  do {
    await pause(500);
    saved = await generation();
  } while (saved === before && Date.now() < deadline);
  assert.equal(saved, before + 1, 'The idle syncer must commit without an explicit sync');
  await consoleCommand('sync', 'Disk generation ' + saved);
  assert.equal(await generation(), saved, 'A clean sync must leave the generation alone');
  await consoleCommand('write /root/off-save unmount flush', 'at286% ');
  await consoleCommand('diskctl off', 'RAM-only');
  assert.equal(await generation(), saved + 1, 'Unmount must commit changes before disabling writes');
  console.log('Passed: idle CF syncer, clean sync and unmount flush in conventional memory.');
}

export async function checkSwap(command, consoleCommand, guest, games, operator, cfDisk) {
  await command('swapctl on', 'check console privileges');
  await consoleCommand('swapctl on', '4 resident worker banks');
  const guestJob = await startJob(command, 'spin');
  const secondGuestJob = await startJob(command, 'spin');
  const gamesJob = await startJob(command, 'spin', games);
  const operatorJob = await startJob(command, 'spin', operator);
  await consoleCommand('swapctl on', '4 resident worker banks');
  await command('stop ' + guestJob, 'at286% ');
  const secondGamesJob = await startJob(command, 'spin', games);
  await command('jobs', guestJob + ' ttyp0 W    spin');
  if (process.env.BSD286_CF_SPLIT === '1') {
    const snapshot = await command('top -b', '1 swapped');
    assert.match(snapshot, new RegExp(String.raw`\r\n\s+${guestJob} guest\s+SWAP\s+7K\s+0K\s+\d+:\d{2}\s+\d+% spin`));
  }
  await command('stop ' + gamesJob, 'at286% ', games);
  await command('bg ' + guestJob, 'at286% ');
  await command('jobs', guestJob + ' ttyp0 R    spin');
  await command('jobs', gamesJob + ' ttyp1 W    spin', games);
  await command('swapctl', 'page-outs 2, page-ins 1');
  await command('stop ' + operatorJob, 'at286% ', operator);
  await command('swapctl out ' + operatorJob, 'page-outs 3, page-ins 1', operator);
  await command('jobs', operatorJob + ' ttyp2 W    spin', operator);
  await command('bg ' + operatorJob, 'at286% ', operator);
  const pristine = await command('swapctl', 'page-outs 3, page-ins 2');
  assert.match(pristine, /sectors written 0, sectors read 0/);
  for (const [client, pid] of [[guest, guestJob], [guest, secondGuestJob], [games, gamesJob], [games, secondGamesJob], [operator, operatorJob]]) {
    await command('kill ' + pid, 'at286% ', client);
    await command('wait ' + pid, 'at286% ', client);
  }
  await consoleCommand('swapctl off', 'swap: disabled');
  await consoleCommand('swapctl on', '4 resident worker banks');
  await command('write nap.c int main(void) { int keep = 20; char b[1];', 'at286% ');
  await command('append nap.c int fd = open("/etc/hosts", 0); read(fd, b, 1); sleep(3);', 'at286% ');
  await command('append nap.c if (read(fd, b, 1) != 1) return 2; close(fd); return keep * 2 + 1; }', 'at286% ');
  await command('cc nap.c', 'bytes of 80286 code');
  const nap = await startJob(command, './a.out &');
  await command('jobs', nap + ' ttyp0 S    ./a.out');
  const guestSpin = await startJob(command, 'spin');
  const gamesSpin = await startJob(command, 'spin', games);
  const operatorSpin = await startJob(command, 'spin', operator);
  const extraSpin = await startJob(command, 'spin', games);
  await command('jobs', nap + ' ttyp0 W    ./a.out');
  await command('kill ' + extraSpin, 'at286% ', games);
  await command('wait ' + extraSpin, 'at286% ', games);
  await command('wait ' + nap, 'at286% ', guest, 6000);
  await command('echo $?', '\r\n41\r\n');
  const changed = await command('swapctl', 'page-outs 4, page-ins 3');
  const transfers = changed.match(/sectors written (\d+), sectors read (\d+)/);
  assert.ok(transfers, changed);
  const written = Number(transfers[1]);
  const sectors = process.env.BSD286_CF_SPLIT === '1' ? 15 : 8;
  assert.ok(written >= 2 && written < sectors, changed);
  assert.equal(Number(transfers[2]), written, changed);
  for (const [client, pid] of [[guest, guestSpin], [games, gamesSpin], [operator, operatorSpin]]) {
    await command('kill ' + pid, 'at286% ', client);
    await command('wait ' + pid, 'at286% ', client);
  }
  await command('rm nap.c', 'at286% ');
  if (process.env.BSD286_CF_SPLIT === '1') {
    await command('write hold.c int main(void) { sleep(15); return 0; }', 'at286% ');
    await command('cc -o hold hold.c', 'cc: wrote hold');
    const hold = await startJob(command, './hold &');
    const sleeping = await command('top -b', '5 processes:');
    assert.match(sleeping, new RegExp(String.raw`\r\n\s+${hold} guest\s+SLEEP\s+7K\s+7K\s+\d+:\d{2}\s+\d+% hold`));
    await command('stop ' + hold, 'at286% ');
    await command('swapctl out ' + hold, 'page-outs 5, page-ins 3');
    const swapped = await command('top -b', '1 swapped');
    assert.match(swapped, new RegExp(String.raw`\r\n\s+${hold} guest\s+SWAP\s+7K\s+0K\s+\d+:\d{2}\s+\d+% hold`));
    await command('kill ' + hold, 'at286% ');
    await command('wait ' + hold, 'at286% ');
    await command('rm hold', 'at286% ');
    await command('rm hold.c', 'at286% ');
    console.log('Passed: top shows a named native job and tracks its arena residency across swap.');
  }
  await consoleCommand('swapctl off', 'swap: disabled');
  console.log('Passed: automatic stopped-job eviction and swap-in on ' + (cfDisk ? 'the CF partition.' : 'the marked secondary IDE disk.'));
  console.log(`Passed: pristine workers transferred no swap data and a native worker transferred ${written} of ${sectors} sectors.`);
  console.log('Passed: native sleep, automatic eviction of an idle worker, and resume from its saved stack.');
}

function run() {
  const qemu = process.argv[2] ?? 'qemu-system-i386';
  const scratch = mkdtempSync(join(tmpdir(), '286bsd-cf-'));
  const partition = join(scratch, 'partition.img');
  const drive = join(scratch, 'primary.img');
  const start = 0x1fff0;
  const sectorSize = 512;
  const mbr = Buffer.alloc(sectorSize);
  const dos = Buffer.alloc(sectorSize, 0x5a);
  const edge = Buffer.alloc(sectorSize, 0xa5);
  const abi = readFileSync('src/abi.inc', 'utf8');
  const rootLba = Number(abi.match(/%define CF_ROOT_LBA\s+(\d+)/)[1]);

  function smoke(options) {
    execFileSync(process.execPath, ['tools/smoke.mjs', qemu, 'build/boot-cf.img'], {
      stdio: 'inherit',
      env: { ...process.env, BSD286_CF: drive, ...options },
    });
  }

  function readSector(fd, lba) {
    const bytes = Buffer.alloc(sectorSize);
    assert.equal(readSync(fd, bytes, 0, bytes.length, lba * sectorSize), bytes.length);
    return bytes;
  }

  try {
    execFileSync(process.execPath, ['tools/mkbuilddisk.mjs', '--cf', partition,
      'build/286BSDCF.COM', 'build/kernel-cf.lst'], { stdio: 'inherit' });
    const volume = readFileSync(partition);
    const sectors = volume.length / sectorSize;
    mbr[446] = 0x80;
    mbr[450] = 0x06;
    mbr.writeUInt32LE(32, 454);
    mbr.writeUInt32LE(start - 32, 458);
    mbr[466] = 0xda;
    mbr.writeUInt32LE(start, 470);
    mbr.writeUInt32LE(sectors, 474);
    mbr.writeUInt16LE(0xaa55, 510);

    const hosts = Buffer.from(readFileSync('rootfs/etc/hosts', 'utf8').replace(/\r?\n/g, '\r\n'));
    const hostsOffset = volume.indexOf(hosts, rootLba * sectorSize);
    assert.ok(hostsOffset >= (rootLba + 1) * sectorSize && hostsOffset < 1024 * sectorSize);
    Buffer.from('CF test host').copy(volume, hostsOffset);

    const fd = openSync(drive, 'wx+');
    try {
      ftruncateSync(fd, (start + sectors + 1) * sectorSize);
      writeSync(fd, mbr, 0, mbr.length, 0);
      writeSync(fd, dos, 0, dos.length, 32 * sectorSize);
      writeSync(fd, volume, 0, volume.length, start * sectorSize);
      writeSync(fd, edge, 0, edge.length, (start + sectors) * sectorSize);
      smoke({ BSD286_SAVE_MODE: 'write', BSD286_MEMORY: 'high' });
      smoke({ BSD286_SAVE_MODE: 'read', BSD286_MEMORY: 'high' });
      smoke({ BSD286_CF_AUTOSYNC: 'write', BSD286_RAM: '1M', BSD286_MEMORY: 'low' });
      smoke({ BSD286_CF_AUTOSYNC: 'read', BSD286_RAM: '1M', BSD286_MEMORY: 'low' });
      assert.deepEqual(readSector(fd, 0), mbr);
      assert.deepEqual(readSector(fd, 32), dos);
      assert.deepEqual(readSector(fd, start + sectors), edge);
      assert.deepEqual(readSector(fd, start + rootLba), volume.subarray(rootLba * sectorSize, (rootLba + 1) * sectorSize));
      console.log('Passed: CF writes preserved the DOS boot sector, partition table and root marker.');

      const rootOffset = (start + rootLba) * sectorSize;
      const original = readSector(fd, start + rootLba);
      const mismatch = Buffer.from(original);
      mismatch[16] ^= 0x80;
      assert.equal(writeSync(fd, mismatch, 0, mismatch.length, rootOffset), mismatch.length);
      smoke({ BSD286_CF_MISMATCH: '1', BSD286_RAM: '1M', BSD286_MEMORY: 'low' });
      assert.equal(writeSync(fd, original, 0, original.length, rootOffset), original.length);

      for (const lba of [768, 784]) writeSync(fd, Buffer.from([0xff]), 0, 1, (start + lba) * sectorSize);
      smoke({ BSD286_CF_CORRUPT: '1' });
      for (const lba of [768, 784]) assert.equal(readSector(fd, start + lba)[0], 0xff);

      const overlapping = Buffer.from(mbr);
      overlapping.writeUInt32LE(start - 31, 458);
      writeSync(fd, overlapping, 0, overlapping.length, 0);
      smoke({ BSD286_CF_REJECT: '1' });
      writeSync(fd, mbr, 0, mbr.length, 0);
      writeSync(fd, Buffer.from([0]), 0, 1, start * sectorSize);
      smoke({ BSD286_CF_REJECT: '1', BSD286_RAM: '1M', BSD286_MEMORY: 'low' });
    } finally {
      closeSync(fd);
    }
  } finally {
    rmSync(scratch, { recursive: true, force: true });
  }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) run();
