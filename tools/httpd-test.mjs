import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createServer } from 'node:net';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386'] = process.argv;
assert.ok(disk, 'Pass a server CF image');

const reservation = createServer().listen(0, '127.0.0.1');
await once(reservation, 'listening');
const port = reservation.address().port;
const reservationClosed = once(reservation, 'close');
reservation.close();
await reservationClosed;

const guest = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-display', 'none',
  '-monitor', 'none', '-serial', 'stdio', '-drive', `file=${disk},if=ide,format=raw,snapshot=on`,
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9',
  '-netdev', `user,id=lan,hostfwd=tcp:127.0.0.1:${port}-:8080`,
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let serial = '';
guest.stdout.on('data', bytes => { serial += bytes.toString('latin1'); });

async function expect(mark) {
  const deadline = Date.now() + 18000;
  while (!(serial.includes(mark) && serial.endsWith('at286% '))) {
    assert.ok(Date.now() < deadline && guest.exitCode === null &&
      !(serial.endsWith('at286% ') && /\r\ncc: (?!wrote)/.test(serial)),
      'Missing ' + JSON.stringify(mark) + ': ' + serial.slice(-2400));
    await pause(25);
  }
  return serial;
}

async function command(line, mark) {
  serial = '';
  guest.stdin.write(line + '\r');
  return expect(mark);
}

function request(path, method = 'GET') {
  return fetch('http://127.0.0.1:' + port + path,
    { method, signal: AbortSignal.timeout(9000), headers: { Connection: 'close', 'User-Agent': 'Test browser '.repeat(13) } });
}

async function startHttpd() {
  const start = await command('/spool/httpd 8080 /root/atinfo &', 'started PID');
  const pid = start.match(/started PID (\d+)/)[1];
  const ready = /\*\.8080[^\r\n]*LISTEN/;
  for (let attempt = 0; attempt < 20; attempt++) {
    if (ready.test(await command('netstat', 'at286% '))) break;
    await pause(50);
  }
  assert.match(serial, ready);
  return pid;
}

try {
  await expect('at286% ');
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  await command('cc -o /root/atinfo /usr/src/ports/extra/atinfo.c', 'cc: wrote /root/atinfo');
  await command('cc -o /spool/httpd /usr/src/ports/extra/httpd.c', 'cc: wrote /spool/httpd');
  const first = await startHttpd();
  const info = await request('/cgi-bin/status');
  assert.equal(info.status, 200);
  assert.equal(info.headers.get('content-type'), 'text/plain');
  const report = await info.text();
  assert.match(report, /cpu0: 80286 instruction set/);
  assert.match(report, /wdc0: ATA PIO/);
  const slots = report.match(/\/spool: (\d+) used, (\d+) free slots/);
  assert.ok(slots, report);
  await command('write /spool/newfile live usage', 'at286% ');
  const now = await request('/cgi-bin/status?format=text');
  assert.equal(now.status, 200);
  assert.match(await now.text(), new RegExp('/spool: ' + (Number(slots[1]) + 1) + ' used, ' +
    (Number(slots[2]) - 1) + ' free slots'));
  const head = await request('/cgi-bin/status', 'HEAD');
  assert.equal(head.status, 200);
  assert.equal(head.headers.get('content-type'), 'text/plain');
  assert.equal(await head.text(), '');
  assert.equal((await request('/missing')).status, 404);
  assert.equal((await request('/cgi-bin/status', 'POST')).status, 501);

  await command('kill ' + first, 'at286% ');
  await command('wait ' + first + '; echo $?', '\r\n143\r\n');
  await startHttpd();
  const restarted = await request('/cgi-bin/status');
  assert.equal(restarted.status, 200);
  assert.match(await restarted.text(), /cpu0: 80286 instruction set/);

  await command('write /root/gateway.c int main(void) { puts("Invalid CGI header"); return 0; }', 'at286% ');
  await command('cc -o /root/atinfo /root/gateway.c', 'cc: wrote /root/atinfo');
  assert.equal((await request('/cgi-bin/status')).status, 502);
  await command('write /root/gateway.c int main(int argc, char **argv) { if (argc != 4) return 1;', 'at286% ');
  await command('append /root/gateway.c puts("Content-Type: text/plain"); puts("");', 'at286% ');
  await command('append /root/gateway.c puts(argv[1]); puts(argv[2]); puts(argv[3]); return 0; }', 'at286% ');
  await command('cc -o /root/atinfo /root/gateway.c', 'cc: wrote /root/atinfo');
  const params = await request('/cgi-bin/status?test=again%20now');
  assert.equal(params.status, 200);
  assert.equal(await params.text(), '-g\r\nGET\r\ntest=again%20now\r\n');
  console.log('Passed: HTTP runs the native status program, survives a daemon restart, and handles handler failures.');
} finally {
  guest.kill();
  await closed;
}
