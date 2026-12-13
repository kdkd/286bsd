import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { createConnection, createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386', mode] = process.argv;
const finger = mode === 'finger';
const daemon = finger ? 'fingerd' : 'gopherd';
const servicePort = finger ? 79 : 7070;
const reservation = createServer().listen(0, '127.0.0.1');
await once(reservation, 'listening');
const port = reservation.address().port;
const released = once(reservation, 'close');
reservation.close();
await released;

const scratch = mkdtempSync(join(tmpdir(), '286bsd-' + daemon + '-'));
const binary = Buffer.from(Array.from({ length: 717 }, (_, i) => i * 59 & 255));
const menu = '0Notes\tnotes.txt\t127.0.0.1\t' + port;
const profile = 'Login: guest\nPlan:\r\n.Read the help\x1b file';
const exported = finger ? [['index', 'guest\n'], ['guest', profile]] :
  [['gophermap', menu], ['notes.txt', '.dot\nSecond line\r\nEnding'], ['bytes.bin', binary]];
for (const [name, data] of [...exported, ['outside', 'test-outside-export']]) {
  const file = join(scratch, name);
  writeFileSync(file, data);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, file]);
}

const guest = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9',
  '-netdev', 'user,id=lan,hostfwd=tcp:127.0.0.1:' + port + '-:' + servicePort,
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
  socket.setTimeout(7000, () => socket.destroy(new Error(daemon + ' response timed out')));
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
  await command('cc ' + (finger ? '-DFINGERD=1 ' : '') +
    '-o /usr/' + daemon + ' /usr/src/ports/extra/gopherd.c', new RegExp('cc: wrote /usr/' + daemon));
  await command('mkdir /usr/site');
  await command('mkdir /usr/site/folder');
  for (const [name] of exported)
    await command('mv /usr/' + name + ' /usr/site/' + name);
  await command('/usr/' + daemon + ' /usr/site &', /started PID/);
  await command('netstat -an', new RegExp('tcp   \\*[.]' + servicePort + '.*LISTEN'));
  if (finger) {
    assert.deepEqual(await request(['\r', '\n']), Buffer.from('guest\r\n'));
    assert.deepEqual(await request(['/W\r\n']), Buffer.from('guest\r\n'));
    const answer = Buffer.from('Login: guest\r\nPlan:\r\n.Read the help? file\r\n');
    assert.deepEqual(await request(['guest\r\n']), answer);
    assert.deepEqual(await request(['/w ', 'guest\r', '\n']), answer);
    for (const query of ['missing\r\n', 'folder\r\n', '../outside\r\n', 'x'.repeat(64) + '\r\n', 'unclosed'])
      assert.deepEqual(await request([query]), Buffer.from('No such public profile.\r\n'));
    assert.deepEqual(await request(['guest@elsewhere\r\n']), Buffer.from('Forwarding is unavailable.\r\n'));
    assert.deepEqual(await request(['guest\r\n']), answer);
    console.log('Passed: native fingerd serves public profiles with CRLF text and handles invalid or idle queries.');
  } else {
    assert.deepEqual(await request(['\r', '\n']), Buffer.from(menu + '\r\n.\r\n'));
    assert.deepEqual(await request(['notes.', 'txt\r', '\n']), Buffer.from('..dot\r\nSecond line\r\nEnding\r\n.\r\n'));
    assert.deepEqual(await request(['bytes.bin\r\n']), binary);
    for (const selector of ['../outside\r\n', '.hidden\r\n', 'folder\r\n', 'missing\r\n', 'too\rlong\r\n', 'x'.repeat(64) + '\r\n']) {
      assert.match((await request([selector])).toString('ascii'), /^3File unavailable\t[^\r\n]*\r\n[.]\r\n$/);
    }
    assert.match((await request(['unclosed'])).toString('ascii'), /^3File unavailable/);
    assert.deepEqual(await request(['\r\n']), Buffer.from(menu + '\r\n.\r\n'));
    console.log('Passed: native gopherd serves a confined menu, text and binary files, and releases failed or idle clients.');
  }
} finally {
  guest.kill();
  for (const socket of open) socket.destroy();
  await closed;
  rmSync(scratch, { recursive: true, force: true });
}
