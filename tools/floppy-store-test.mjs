import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { copyFileSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import { sourceLba } from './cf-layout.mjs';

const [qemu = 'qemu-system-i386', ...images] = process.argv.slice(2);
assert.ok(images.length, 'Usage: node tools/floppy-store-test.mjs QEMU FLOPPY [...]');
const sectorBytes = 512;
const bootSource = readFileSync(new URL('../src/floppy-defs.inc', import.meta.url), 'ascii');
const saveSource = readFileSync(new URL('../src/diskfs.inc', import.meta.url), 'ascii');
const bootSectors = Number(bootSource.match(/^%define FD_BOOT_SECTORS (\d+)$/m)[1]);
const slots = [...saveSource.matchAll(/^%define SAVE_LBA_[AB] (\d+)$/gm)]
  .map(([, sector]) => (bootSectors + Number(sector)) * sectorBytes);
assert.equal(slots.length, 2);

async function boot(image, readonly, commands) {
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-display', 'none', '-monitor', 'none',
    '-serial', 'stdio', '-boot', 'a', '-no-reboot', '-drive',
    'file=' + image + ',if=floppy,format=raw,readonly=' + (readonly ? 'on' : 'off'),
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  const closed = new Promise(resolve => guest.once('close', resolve));
  let error;
  guest.on('error', failure => { error = failure; });
  guest.stdin.on('error', failure => { error ??= failure; });
  let output = '';
  guest.stdout.setEncoding('latin1').on('data', bytes => { output += bytes; });

  async function prompt(fragment) {
    const deadline = Date.now() + 45000;
    while (!(output.includes(fragment) && output.endsWith('at286% ')) && Date.now() < deadline) {
      if (error) throw error;
      if (guest.exitCode !== null || guest.signalCode !== null) break;
      await pause(25);
    }
    assert.ok(output.includes(fragment) && output.endsWith('at286% '), output.slice(-1600));
  }

  try {
    await prompt('fd0: read-only source catalog mounted');
    assert.ok(output.includes('fd0: floppy snapshots mounted on /tmp and homes'), output);
    assert.match(output, /real memory  = (639|640) KiB conventional \(BIOS\)/);
    assert.match(output, /extended memory = 0 KiB \(BIOS\)/);
    await commands(async (line, fragment = 'at286% ') => {
      output = '';
      guest.stdin.write(line + '\r');
      await prompt(fragment);
    });
  } finally {
    guest.kill();
    await closed;
  }
}

for (const input of images) {
  const scratch = mkdtempSync(join(tmpdir(), '286bsd-floppy-'));
  const image = join(scratch, 'snapshot.img');
  try {
    copyFileSync(input, image);
    const original = readFileSync(image);
    await boot(image, false, async command => {
      await command('man yes', 'yes - be repetitively affirmative');
      await command('cc -o /tmp/rot13 /usr/src/ports/rot13.c', 'cc: wrote /tmp/rot13');
      await command('echo 286BSD | /tmp/rot13', '\r\n286OFQ\r\n');
      await command('write /tmp/floppy-proof shared file from generation one');
      await command('write /root/floppy-proof private file from generation one');
      await pause(2200);
      await command('sync');
      await command('echo $?', '\r\n0\r\n');
      await command('diskctl', 'Shared /tmp backed by floppy snapshots. Disk generation 1');
    });
    await boot(image, false, async command => {
      await command('cat /tmp/floppy-proof', '\r\nshared file from generation one\r\n');
      await command('cat /root/floppy-proof', '\r\nprivate file from generation one\r\n');
      await command('write /tmp/floppy-proof shared file from generation two');
      await command('sync');
      await command('echo $?', '\r\n0\r\n');
      await command('diskctl', 'Disk generation 2');
    });
    const saved = readFileSync(image);
    const bootEnd = (bootSectors + 1) * sectorBytes;
    assert.ok(saved.subarray(0, bootEnd).equals(original.subarray(0, bootEnd)), 'The boot area changed');
    const catalogStart = (bootSectors + sourceLba) * sectorBytes;
    assert.ok(saved.subarray(catalogStart).equals(original.subarray(catalogStart)), 'The source catalog changed');
    await boot(image, true, async command => {
      await command('cat /tmp/floppy-proof', '\r\nshared file from generation two\r\n');
      await command('write /tmp/floppy-proof rejected write');
      await command('sync');
      await command('echo $?', '\r\n1\r\n');
      await command('diskctl', 'Disk generation 2');
    });
    assert.ok(readFileSync(image).equals(saved), 'The write-protected image changed');
    const latest = slots.find(offset => saved.readUInt16LE(offset + 20) === 2);
    assert.ok(latest, 'Expected a generation-two snapshot');
    saved[latest + sectorBytes] ^= 1;
    writeFileSync(image, saved);
    await boot(image, false, async command => {
      await command('diskctl', 'Disk generation 1');
      await command('cat /tmp/floppy-proof', '\r\nshared file from generation one\r\n');
      await command('cat /root/floppy-proof', '\r\nprivate file from generation one\r\n');
    });
    console.log('Passed floppy catalog reads, persistence, write protection, and snapshot fallback on ' + input);
  } finally {
    rmSync(scratch, { recursive: true, force: true });
  }
}
