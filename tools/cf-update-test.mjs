import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { copyFileSync, readFileSync, writeFileSync } from 'node:fs';
import { setTimeout as pause } from 'node:timers/promises';
import { bootLba, bootMagic, checksumWords, sectorBytes, updateSlotOffset } from './cf-layout.mjs';

const [qemu, stock, disk] = process.argv.slice(2);
assert.ok(qemu && stock && disk, 'Pass QEMU, a raw CF update image and a temporary disk path');
copyFileSync(stock, disk);
const image = readFileSync(stock);
const partition = image.readUInt32LE(454);
const block = lba => (partition + lba) * sectorBytes;

async function run(work) {
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-boot', 'c',
    '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-no-reboot',
    '-drive', 'file=' + disk + ',if=ide,format=raw',
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  const closed = once(guest, 'close');
  let output = '';
  guest.stdout.setEncoding('ascii').on('data', chunk => {
    output += chunk;
    process.stdout.write(chunk);
  });
  async function command(line, pattern, timeout = 15000) {
    if (line) {
      output = '';
      guest.stdin.write(line + '\r');
    }
    const until = Date.now() + timeout;
    while (!output.endsWith('at286% ') && guest.exitCode === null && Date.now() < until) {
      await pause(40);
    }
    assert.ok(output.endsWith('at286% '), output.slice(-500));
    if (pattern) assert.match(output, pattern);
    return output;
  }
  try {
    await command();
    await work(command);
  } finally {
    guest.kill();
    await closed;
  }
}

const checksum = /\r\n(\d+ \d+ \/usr\/src\/ports\/extra\/httpd\.c)\r\n/;
let source;
await run(async command => {
  await command('dmesg', /rootfs: CF slot A,/);
  await command('echo raw-user-state > /usr/raw-keep');
  await command('srcmount', /Mounted read-only/);
  source = (await command('cksum /usr/src/ports/extra/httpd.c', checksum)).match(checksum)[1];
  await command('cd /usr/src');
  await command('make installworld', /run buildworld first/);
  await command('echo $?', /\r\n1\r\n/);
  await command('time make buildworld', /as: wrote \/spool\/spoolget\.com/, 1500000);
  await command('echo $?', /\r\n0\r\n/);
  await command('test -s /usr/build/linked-kernel.com');
  await command('echo $?', /\r\n0\r\n/);
  await command('make installworld', /The alternate CF boot slot is ready/, 90000);
  await command('echo $?', /\r\n0\r\n/);
  await command('sync');
});

const saved = readFileSync(disk);
const updatedHeader = block(updateSlotOffset + bootLba);
assert.ok(saved.subarray(updatedHeader, updatedHeader + bootMagic.length).equals(bootMagic));
const end = updatedHeader + (1 + saved.readUInt16LE(updatedHeader + 16)) * sectorBytes;
assert.equal(checksumWords(saved.subarray(updatedHeader + sectorBytes, end)), saved.readUInt16LE(updatedHeader + 18));
assert.notDeepEqual(saved.subarray(updatedHeader + sectorBytes, end), image.subarray(block(bootLba + 1), block(bootLba + 1) + end - updatedHeader - sectorBytes));
assert.deepEqual(saved.subarray(block(128), block(837)), image.subarray(block(128), block(837)));
assert.deepEqual(saved.subarray(0, 512), image.subarray(0, 512));

await run(async command => {
  await command('dmesg', /rootfs: CF slot B,/);
  await command('cat /usr/raw-keep', /\r\nraw-user-state\r\n/);
  await command('srcmount', /Mounted read-only/);
  const after = await command('cksum /usr/src/ports/extra/httpd.c', checksum);
  assert.equal(after.match(checksum)[1], source);
  await command('write /tmp/slot.c int main(void){return 27;}');
  await command('cc -o /tmp/slot /tmp/slot.c', /cc: wrote/, 90000);
  await command('/tmp/slot');
  await command('echo $?', /\r\n27\r\n/);
  await command('date', /\r\n[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9:]{8}\r\n/);
  await command('cd /usr/src');
  await command('make installworld', /hold Shift/);
  await command('echo $?', /\r\n1\r\n/);
  await command('vmstat -s', /0 ATA transfer errors/);
});
assert.deepEqual(readFileSync(disk).subarray(block(updateSlotOffset)), saved.subarray(block(updateSlotOffset)));
const damaged = readFileSync(disk);
damaged[updatedHeader + sectorBytes + 300] ^= 1;
writeFileSync(disk, damaged);
await run(async command => {
  await command('dmesg', /rootfs: CF slot A,/);
  await command('cat /usr/raw-keep', /\r\nraw-user-state\r\n/);
});
console.log('Raw CF native update, preserved user files, and boot fallback passed.');
