import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {createSocket} from 'node:dgram';
import {once} from 'node:events';
import {createConnection, createServer} from 'node:net';
import {setTimeout as delay} from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386'] = process.argv;
assert.ok(disk, 'Pass a server CF image');

const timeService = createSocket('udp4');
timeService.bind(0, '127.0.0.1');
await once(timeService, 'listening');
const sourcePort = timeService.address().port;
const unsyncedService = createSocket('udp4');
unsyncedService.bind(0, '127.0.0.1');
await once(unsyncedService, 'listening');
const unsyncedQuery = '10.0.2.2 ' + unsyncedService.address().port;
let unsyncedQueries = 0;
unsyncedService.on('message', (request, origin) => {
  ++unsyncedQueries;
  const reply = Buffer.alloc(48);
  reply[0] = 0xe4;
  request.copy(reply, 24, 40);
  unsyncedService.send(reply, origin.port, origin.address);
});
let tcpTime = '2040-02-29T08:07:06Z';
let shortTime = false;
const tcpTimeService = createServer(async (peer) => {
  const reply = Buffer.alloc(4);
  reply.writeUInt32BE((Date.parse(tcpTime) / 1000 + 2208988800) >>> 0);
  peer.on('error', error => { fixtureError = error; });
  peer.write(reply.subarray(0, 1));
  await delay(70);
  peer.end(reply.subarray(1, shortTime ? 2 : 4));
}).listen(0, '127.0.0.1');
await once(tcpTimeService, 'listening');
const tcpTimePort = tcpTimeService.address().port;
const tcpAllocator = createServer().listen(0, '127.0.0.1');
const serviceAllocator = createServer().listen(0, '127.0.0.1');
const daytimeAllocator = createServer().listen(0, '127.0.0.1');
await Promise.all([once(tcpAllocator, 'listening'), once(serviceAllocator, 'listening'), once(daytimeAllocator, 'listening')]);
const telnetPort = tcpAllocator.address().port;
const serverPort = serviceAllocator.address().port;
const daytimePort = daytimeAllocator.address().port;
const closedAllocator = once(tcpAllocator, 'close');
const closedService = once(serviceAllocator, 'close');
const closedDaytime = once(daytimeAllocator, 'close');
tcpAllocator.close();
serviceAllocator.close();
daytimeAllocator.close();
await Promise.all([closedAllocator, closedService, closedDaytime]);
let time = '2037-04-05T06:07:08Z';
let mismatch = false;
let queries = 0;
let dropped = 0;
let delayedOrigin;
let fixtureError;
timeService.on('message', async (request, origin) => {
  try {
    assert.equal(request.length, 48);
    assert.equal(request[0], 0x23);
    assert.ok(request.subarray(40).some(Boolean));
    ++queries;
    if (dropped) {
      dropped--;
      delayedOrigin = Buffer.from(request.subarray(40));
      return;
    }
    const reply = Buffer.alloc(48);
    reply[0] = 0x24;
    reply[1] = 2;
    request.copy(reply, 24, 40);
    if (mismatch) reply[31] ^= 1;
    const stamp = Math.floor(Date.parse(time) / 1000) + 2208988800;
    reply.writeUInt32BE(stamp >>> 0, 32);
    reply.writeUInt32BE(stamp >>> 0, 40);
    reply[47] = 1;
    if (delayedOrigin) {
      assert.notDeepEqual(delayedOrigin, request.subarray(40));
      const stale = Buffer.from(reply);
      delayedOrigin.copy(stale, 24);
      stale.writeUInt32BE((stamp - 16) >>> 0, 40);
      delayedOrigin = undefined;
      timeService.send(stale, origin.port, origin.address);
      await delay(70);
    }
    timeService.send(reply, origin.port, origin.address);
  } catch (error) { fixtureError = error; }
});
const qemu = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-display', 'none',
  '-monitor', 'none', '-serial', 'stdio', '-drive', `file=${disk},if=ide,format=raw,snapshot=on`,
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9',
  '-netdev', `user,id=lan,hostfwd=tcp:127.0.0.1:${telnetPort}-:23,hostfwd=tcp:127.0.0.1:${serverPort}-:3737,hostfwd=tcp:127.0.0.1:${daytimePort}-:13`,
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closedQemu = once(qemu, 'close');
let serial = '';
let remote = '';
let socket;
let socketError;
qemu.stdout.on('data', bytes => { serial += bytes.toString('latin1'); });

async function until(read, mark, timeout = 18000) {
  const start = Date.now();
  while (!read().includes(mark)) {
    if (fixtureError) throw fixtureError;
    if (socketError) throw socketError;
    assert.ok(Date.now() - start < timeout && qemu.exitCode === null, 'Missing ' + JSON.stringify(mark) + ' in ' + read().slice(-2700));
    await delay(25);
  }
}
async function local(line, expected, timeout) {
  serial = '';
  qemu.stdin.write(line + '\r');
  await until(() => serial, expected, timeout);
  await until(() => serial, 'at286% ');
  return serial;
}

async function readTimeService(port = serverPort) {
  const client = createConnection({ host: '127.0.0.1', port });
  client.setTimeout(8000, () => client.destroy(new Error('Time server did not close the connection')));
  try {
    const chunks = [];
    for await (const chunk of client) chunks.push(chunk);
    return Buffer.concat(chunks);
  } finally {
    client.destroy();
  }
}
try {
  await until(() => serial, 'at286% ');
  await local('srcmount', 'Mounted read-only /usr/src overlay');
  await local('cc -o /spool/ntpdate /usr/src/ports/extra/ntpdate.c', 'cc: wrote /spool/ntpdate');
  const query = ' 10.0.2.2 ' + sourcePort;
  await local('date -u 2401010000.00', '2024');
  await local('/spool/ntpdate -q' + query, '2037-04-05 06:07:08 UTC');
  await local('date -u +%Y', '\r\n2024\r\n');
  dropped = 1;
  await local('/spool/ntpdate' + query, '2037-04-05 06:07:08 UTC', 30000);
  assert.equal(queries, 3);
  await local('date -u +%Y-%m-%d', '\r\n2037-04-05\r\n');
  mismatch = true;
  time = '2000-02-29T03:04:05Z';
  await local('/spool/ntpdate' + query, 'ntpdate: no valid reply');
  await local('date -u +%Y-%m-%d', '\r\n2037-04-05\r\n');
  mismatch = false;
  for (const outside of ['1979-12-31T23:59:59Z', '2080-01-01T00:00:00Z']) {
    time = outside;
    await local('/spool/ntpdate' + query, 'ntpdate: time outside the RTC range');
    await local('date -u +%Y-%m-%d', '\r\n2037-04-05\r\n');
  }
  time = '2000-02-29T03:04:05Z';
  await local('/spool/ntpdate -q' + query, '2000-02-29 03:04:05 UTC');
  socket = createConnection({ host: '127.0.0.1', port: telnetPort });
  socket.on('data', bytes => { remote += bytes.toString('latin1'); });
  socket.on('error', error => { socketError = error; });
  await until(() => remote, 'login: ');
  socket.write('guest\r\n');
  await until(() => remote, 'at286% ');
  remote = '';
  socket.write('/spool/ntpdate' + query + '\r\n');
  await until(() => remote, 'ntpdate: cannot set the clock');
  await local('date -u +%Y-%m-%d', '\r\n2037-04-05\r\n');
  assert.equal(queries, 8);
  console.log('Passed: the native SNTP client retries dropped requests, rejects late replies to expired requests, handles the 2036 rollover and leap dates, and denies a guest setter.');
  socket.destroy();
  await local('cc -DRDATE -o /spool/rdate /usr/src/ports/extra/ntpdate.c', 'cc: wrote /spool/rdate');
  const tcpQuery = ' 10.0.2.2 ' + tcpTimePort;
  await local('/spool/rdate' + tcpQuery, '2040-02-29 08:07:06 UTC');
  await local('date -u +%Y-%m-%d', '\r\n2037-04-05\r\n');
  shortTime = true;
  await local('/spool/rdate' + tcpQuery, 'rdate: unable to read the time');
  await local('echo $?', '\r\n1\r\n');
  shortTime = false;
  tcpTime = '2026-12-12T08:59:11Z';
  await local('/spool/rdate -s' + tcpQuery, '2026-12-12 08:59:11 UTC');
  await local('date -u +%Y-%m-%d', '\r\n2026-12-12\r\n');
  console.log('Passed: the native TCP time client handles split replies, clock setting, rollover and incomplete replies.');
  await local('cc -o /spool/timeserver /usr/src/ports/extra/timeserver.c', 'cc: wrote /spool/timeserver');
  await local('/spool/timeserver 65536', 'usage: timeserver');
  await local('echo $?', '\r\n2\r\n');
  await local('date -u 4002290807.06', '2040');
  const seconds = Date.parse('2040-02-29T08:07:06Z') / 1000;
  const started = await local('/spool/timeserver 3737 &', 'started PID');
  const pid = started.match(/started PID (\d+)/)?.[1];
  assert.ok(pid, started);
  try {
    await local('netstat', '*.3737');
    for (let attempt = 0; attempt < 2; attempt++) {
      const binaryTime = await readTimeService();
      assert.equal(binaryTime.length, 4);
      const elapsed = binaryTime.readUInt32BE() - ((seconds + 2208988800) >>> 0);
      assert.ok(elapsed >= 0 && elapsed <= 60, String(elapsed));
    }
  } finally {
    await local('kill ' + pid, 'at286% ');
  }
  console.log('Passed: the native TCP Time service returns the guest RTC and closes each connection.');
  await local('/spool/timeserver -d 65536', 'usage: timeserver');
  await local('echo $?', '\r\n2\r\n');
  const daytimeStarted = await local('/spool/timeserver -d &', 'started PID');
  const daytimePid = daytimeStarted.match(/started PID (\d+)/)?.[1];
  assert.ok(daytimePid, daytimeStarted);
  try {
    await local('netstat', '*.13');
    for (let attempt = 0; attempt < 2; attempt++) {
      const line = (await readTimeService(daytimePort)).toString('ascii');
      assert.match(line, /^2040-02-29 08:0[78]:[0-5][0-9] UTC\r\n$/);
      const elapsed = Date.parse(line.slice(0, 19).replace(' ', 'T') + 'Z') / 1000 - seconds;
      assert.ok(elapsed >= 0 && elapsed <= 60, String(elapsed));
    }
  } finally {
    await local('kill ' + daytimePid, 'at286% ');
  }
  console.log('Passed: the native TCP Daytime service sends one UTC line and closes each connection.');
  await local('write /root/rc.local /spool/ntpdate' + query, 'at286% ');
  await local('reboot', '2000-02-29 03:04:05 UTC', 30000);
  await local('date -u +%Y-%m-%d', '\r\n2000-02-29\r\n');
  assert.equal(queries, 9);
  console.log('Passed: rc.local runs ntpdate once after reboot and sets the RTC before the login prompt.');
  await local('rm /root/rc.local', 'at286% ');
  await local('mkdir -p /spool/bin', 'at286% ');
  await local('mv /spool/ntpdate /spool/bin/ntpdate', 'at286% ');
  await local('write /root/rc.conf ntpdate_flags="' + query.trim() + '"', 'at286% ');
  await local('append /root/rc.conf ntpdate_fallback="' + unsyncedQuery + '"', 'at286% ');
  time = '2038-01-14T03:02:01Z';
  dropped = 1;
  await local('reboot', '2038-01-14 03:02:01 UTC', 30000);
  const serialAtBoot = serial;
  await local('date -u +%Y-%m-%d', '\r\n2038-01-14\r\n');
  assert.equal(queries, 11);
  assert.equal(unsyncedQueries, 0);
  assert.match(serialAtBoot, /inet 10[.]0[.]2[.]15[\s\S]*2038-01-14 03:02:01 UTC/);
  await local('write /root/rc.conf ntpdate_flags="' + unsyncedQuery + '"', 'at286% ');
  await local('append /root/rc.conf ntpdate_fallback="' + query.trim() + '"', 'at286% ');
  time = '2039-02-03T04:05:06Z';
  const fallbackBoot = await local('reboot', '2039-02-03 04:05:06 UTC', 30000);
  assert.match(fallbackBoot, /ntpdate: no valid reply[\s\S]*2039-02-03 04:05:06 UTC/);
  await local('date -u +%Y-%m-%d', '\r\n2039-02-03\r\n');
  assert.equal(queries, 12);
  assert.equal(unsyncedQueries, 1);
  await local('append /root/rc.conf ntpdate_enable=NO', 'at286% ');
  await local('reboot', '286BSD', 30000);
  assert.equal(queries, 12);
  assert.equal(unsyncedQueries, 1);
  console.log('Passed: startup retries dropped requests, uses the fallback only after failure, and honors the site opt-out.');
  await local('append /root/rc.conf inetd_services="telnet http"', 'at286% ');
  await local('reboot', '286BSD', 30000);
  await local('inetd', 'telnet on\r\nftp off\r\nhttp on\r\ntftp off\r\n');
  await local('append /root/rc.conf inetd_enable=NO', 'at286% ');
  await local('sh /etc/rc', 'at286% ');
  await local('inetd', 'telnet off\r\nftp off\r\nhttp off\r\ntftp off\r\n');
  await local('append /root/rc.conf inetd_enable=YES', 'at286% ');
  console.log('Passed: rc.conf selects built-in listeners across reboot and can stop them from the console.');
  await local('write /root/fstab rootfs / cfroot ro 1 1', 'at286% ');
  await local('append /root/fstab missing /not-mounted ufs rw 0 0', 'at286% ');
  await local('reboot', 'Required filesystems unavailable. Single-user mode.', 30000);
  await local('inetd', 'telnet off\r\nftp off\r\nhttp off\r\ntftp off\r\n');
  const blocked = createConnection({ host: '127.0.0.1', port: telnetPort });
  let blockedGreeting = '';
  blocked.on('data', bytes => { blockedGreeting += bytes.toString('latin1'); });
  blocked.on('error', () => {});
  await delay(500);
  blocked.destroy();
  assert.doesNotMatch(blockedGreeting, /login: /);
  await local('rm /root/fstab', 'at286% ');
  await local('sh /etc/rc', 'at286% ');
  await local('inetd telnet', 'telnet on');
  remote = '';
  socketError = null;
  socket = createConnection({ host: '127.0.0.1', port: telnetPort });
  socket.on('data', bytes => { remote += bytes.toString('latin1'); });
  socket.on('error', error => { socketError = error; });
  await until(() => remote, 'login: ');
  console.log('Passed: a required mount failure holds network services until the console repairs fstab and reruns rc.');
} finally {
  socket?.destroy();
  timeService.close();
  unsyncedService.close();
  tcpTimeService.close();
  qemu.kill();
  await closedQemu;
}
