import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386'] = process.argv;
const menu = '0Read this\tplain doc\t10.0.2.2\t70';
const raw = Buffer.concat([Buffer.from(Array.from({ length: 1024 }, (_, i) => i & 255)), Buffer.from('.\r\n')]);
const line = 'x'.repeat(577);
const responses = new Map([
  ['', [menu + '\r', '\n.\r', '\n']],
  ['plain doc', ['First\r', '\n.', '.dots\r\n' + line + '\r\n\x1btab\ttext\r\n', '.', '\r', '\n']],
  ['raw', [raw]],
  ['partial', ['Partial line\r\n']],
]);
const requests = [], sockets = new Set();
let failure;
const server = createServer(socket => {
  sockets.add(socket);
  socket.once('close', () => sockets.delete(socket));
  socket.on('error', error => { failure ??= error; });
  socket.setNoDelay(true);
  let request = '';
  socket.on('data', async bytes => {
    request += bytes.toString('latin1');
    if (!request.endsWith('\r\n') || request.length > 257) return;
    const selector = request.slice(0, -2);
    requests.push(selector);
    const parts = responses.get(selector);
    if (!parts) {
      failure ??= new Error('Unexpected selector ' + JSON.stringify(selector));
      socket.destroy();
      return;
    }
    for (const chunk of parts) {
      socket.write(chunk);
      await pause(35);
    }
    socket.end();
  });
}).listen(0, '127.0.0.1');
await once(server, 'listening');

const guest = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9', '-netdev', 'user,id=lan',
  '-drive', 'file=' + disk + ',if=ide,format=raw', '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
const scratch = mkdtempSync(join(tmpdir(), '286bsd-gopher-'));
let serial = '';
guest.stdout.setEncoding('latin1').on('data', bytes => { serial += bytes; });

async function expect(start, pattern, prompt = true) {
  const deadline = Date.now() + 12000;
  while (!failure && guest.exitCode === null && guest.signalCode === null && Date.now() < deadline) {
    const output = serial.slice(start);
    if (pattern.test(output) && (!prompt || output.endsWith('at286% '))) return;
    await pause(20);
  }
  throw failure ?? new Error('Missing ' + pattern + '\n' + serial.slice(-1500));
}

async function command(line, pattern = /at286% $/, prompt = true) {
  const start = serial.length;
  guest.stdin.write(line + '\r');
  await expect(start, pattern, prompt);
}

try {
  await expect(0, /at286% $/);
  await command('cc -o /usr/gopher /usr/src/ports/extra/gopher.c', /cc: wrote \/usr\/gopher/);
  const gopher = '/usr/gopher -p ' + server.address().port + ' 10.0.2.2';
  await command(gopher + ' > /usr/menu');
  await command('echo $?', /\r\n0\r\n/);
  await command(gopher + ' "plain doc" > /usr/text');
  await command('echo $?', /\r\n0\r\n/);
  await command('/usr/gopher -b' + gopher.slice('/usr/gopher'.length) + ' raw > /usr/raw');
  await command('echo $?', /\r\n0\r\n/);
  await command(gopher + ' partial > /usr/partial', /gopher: incomplete response or I\/O error/);
  await command('echo $?', /\r\n1\r\n/);
  await command('/usr/gopher -p 65536 10.0.2.2', /usage: gopher/);
  await command('echo $?', /\r\n2\r\n/);
  assert.deepEqual(requests, ['', 'plain doc', 'raw', 'partial']);
  await command('halt', /System halted/, false);
  for (const [name, expected] of [['menu', Buffer.from(menu + '\n')],
    ['text', Buffer.from('First\n.dots\n' + line + '\n?tab\ttext\n')],
    ['raw', raw], ['partial', Buffer.from('Partial line\n')]]) {
    const path = join(scratch, name);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, name, path]);
    assert.deepEqual(readFileSync(path), expected, name);
  }
  console.log('Passed: native Gopher menus, fragmented text framing, exact binary data, and truncated response handling.');
} finally {
  guest.kill();
  for (const socket of sockets) socket.destroy();
  server.close();
  await closed;
  rmSync(scratch, { recursive: true, force: true });
}
