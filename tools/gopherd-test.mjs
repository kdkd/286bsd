import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { createConnection, createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386'] = process.argv;
const reservation = createServer().listen(0, '127.0.0.1');
await once(reservation, 'listening');
const port = reservation.address().port;
const released = once(reservation, 'close');
reservation.close();
await released;

const scratch = mkdtempSync(join(tmpdir(), '286bsd-gopherd-'));
const binary = Buffer.from(Array.from({ length: 717 }, (_, i) => i * 59 & 255));
const menu = '0Notes\tnotes.txt\t127.0.0.1\t' + port;
for (const [name, data] of [['gophermap', menu], ['notes.txt', '.dot\nSecond line\r\nEnding'],
  ['bytes.bin', binary], ['outside', 'test-outside-export']]) {
  const file = join(scratch, name);
  writeFileSync(file, data);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, file]);
}

const guest = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9',
  '-netdev', 'user,id=lan,hostfwd=tcp:127.0.0.1:' + port + '-:7070',
  '-drive', 'file=' + disk + ',if=ide,format=raw,snapshot=on',
  '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
const open = new Set();
let serial = '';
guest.stdout.setEncoding('latin1').on('data', data => { serial += data; });

async function expect(start, pattern) {
  const end = Date.now() + 12000;
  while (guest.exitCode === null && guest.signalCode === null && Date.now() < end) {
    const output = serial.slice(start);
    if (pattern.test(output) && output.endsWith('at286% ')) return;
    await pause(20);
  }
  throw new Error('Missing ' + pattern + '\n' + serial.slice(-1800));
}

async function command(text, pattern = /at286% $/) {
  const start = serial.length;
  guest.stdin.write(text + '\r');
  await expect(start, pattern);
}

async function request(parts) {
  const socket = createConnection({ host: '127.0.0.1', port });
  open.add(socket);
  socket.once('close', () => open.delete(socket));
  socket.setTimeout(7000, () => socket.destroy(new Error('Gopher response timed out')));
  const connected = once(socket, 'connect');
  const ended = once(socket, 'end');
  ended.catch(() => {});
  const data = [];
  socket.on('data', part => data.push(part));
  await connected;
  socket.setNoDelay(true);
  for (const part of parts) {
    socket.write(part);
    await pause(45);
  }
  await ended;
  return Buffer.concat(data);
}

try {
  await expect(0, /at286% $/);
  await command('cc -o /usr/gopherd /usr/src/ports/extra/gopherd.c', /cc: wrote \/usr\/gopherd/);
  await command('mkdir /usr/site');
  await command('mkdir /usr/site/folder');
  for (const name of ['gophermap', 'notes.txt', 'bytes.bin'])
    await command('mv /usr/' + name + ' /usr/site/' + name);
  await command('/usr/gopherd /usr/site &', /started PID/);
  await command('netstat -an', /tcp   \*[.]7070.*LISTEN/);
  assert.deepEqual(await request(['\r', '\n']), Buffer.from(menu + '\r\n.\r\n'));
  assert.deepEqual(await request(['notes.', 'txt\r', '\n']), Buffer.from('..dot\r\nSecond line\r\nEnding\r\n.\r\n'));
  assert.deepEqual(await request(['bytes.bin\r\n']), binary);
  for (const selector of ['../outside\r\n', '.hidden\r\n', 'folder\r\n', 'missing\r\n', 'too\rlong\r\n', 'x'.repeat(64) + '\r\n']) {
    assert.match((await request([selector])).toString('ascii'), /^3File unavailable\t[^\r\n]*\r\n[.]\r\n$/);
  }
  assert.match((await request(['unclosed'])).toString('ascii'), /^3File unavailable/);
  assert.deepEqual(await request(['\r\n']), Buffer.from(menu + '\r\n.\r\n'));
  console.log('Passed: native gopherd serves a confined menu, text and binary files, and releases failed or idle clients.');
} finally {
  guest.kill();
  for (const socket of open) socket.destroy();
  await closed;
  rmSync(scratch, { recursive: true, force: true });
}
