import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createConnection, createServer } from 'node:net';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386'] = process.argv;
assert.ok(disk, 'Pass a server CF image');
const lua = process.env.BSD286_TEST_LUA === '1';

async function freePort() {
  const reservation = createServer().listen(0, '127.0.0.1');
  await once(reservation, 'listening');
  const port = reservation.address().port;
  const closed = once(reservation, 'close');
  reservation.close();
  await closed;
  return port;
}
const [port, webGuestPort, telnetPort, filePort] = await Promise.all(Array.from({length: 4}, freePort));

const guest = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', lua ? '8M' : '1M', '-boot', 'c', '-display', 'none',
  '-monitor', 'none', '-serial', 'stdio', '-drive', `file=${disk},if=ide,format=raw,snapshot=on`,
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9',
  '-netdev', `user,id=lan,hostfwd=tcp:127.0.0.1:${port}-:8080,hostfwd=tcp:127.0.0.1:${webGuestPort}-:8081,hostfwd=tcp:127.0.0.1:${telnetPort}-:23,hostfwd=tcp:127.0.0.1:${filePort}-:8082`,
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

function request(path, method = 'GET', targetPort = port, headers = {}) {
  return fetch('http://127.0.0.1:' + targetPort + path,
    { method, signal: AbortSignal.timeout(9000), headers: { Connection: 'close', 'User-Agent': 'Test browser '.repeat(13), ...headers } });
}

async function startHttpd() {
  const start = await command('/spool/bin/httpd 8080 /root/atinfo &', 'started PID');
  const pid = start.match(/started PID (\d+)/)[1];
  const ready = /\*\.8080[^\r\n]*LISTEN/;
  for (let attempt = 0; attempt < 20; attempt++) {
    if (ready.test(await command('netstat', 'at286% '))) break;
    await pause(50);
  }
  assert.match(serial, ready);
  return pid;
}

async function checkHttpFiles() {
  await command('cc -o /spool/bin/httpfiles /usr/src/ports/extra/httpfiles.c', 'cc: wrote /spool/bin/httpfiles');
  await command('mkdir /usr/http-test', 'at286% ');
  await command('head -c 65530 /dev/zero > /usr/http-test/image.bin', 'at286% ');
  await command('echo -n 286BS >> /usr/http-test/image.bin', 'at286% ');
  const start = await command('/spool/bin/httpfiles 8082 /usr/http-test &', 'started PID');
  const pid = start.match(/started PID (\d+)/)[1];
  const ready = /\*\.8082[^\r\n]*LISTEN/;
  for (let attempt = 0; attempt < 20; attempt++) {
    if (ready.test(await command('netstat', 'at286% '))) break;
    await pause(50);
  }
  assert.match(serial, ready);
  const payload = Buffer.concat([Buffer.alloc(65530), Buffer.from('286BS')]);
  const partial = await request('/image.bin', 'GET', filePort, { Range: 'bytes=32769-' });
  assert.equal(partial.status, 206);
  assert.equal(partial.headers.get('content-range'), 'bytes 32769-65534/65535');
  assert.deepEqual(Buffer.from(await partial.arrayBuffer()), payload.subarray(32769));
  const invalid = await request('/image.bin', 'GET', filePort, { Range: 'bytes=65535-' });
  assert.equal(invalid.status, 416);
  assert.equal(invalid.headers.get('content-range'), 'bytes */65535');
  const full = await request('/image.bin', 'GET', filePort, { Range: 'bytes=32769-', 'If-Range': '"unknown"' });
  assert.equal(full.status, 200);
  assert.deepEqual(Buffer.from(await full.arrayBuffer()), payload);
  const head = await request('/image.bin', 'HEAD', filePort, { Range: 'bytes=32769-' });
  assert.equal(head.status, 200);
  assert.equal(head.headers.get('content-length'), '65535');
  assert.equal(await head.text(), '');
  assert.equal((await request('/sub/image.bin', 'GET', filePort)).status, 404);
  await command('kill ' + pid + '; wait ' + pid + '; echo $?', '\r\n143\r\n');
  await command('rm -r /usr/http-test', 'at286% ');
  console.log('Passed: httpfiles serves exact 65,535-byte files, handles HEAD and open-ended byte ranges, and rejects invalid offsets.');
}

try {
  await expect('at286% ');
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  await command('cc -o /spool/atinfo /usr/src/ports/extra/atinfo.c', 'cc: wrote /spool/atinfo');
  await command('cp /spool/atinfo /root/atinfo', 'at286% ');
  await command('file /root/atinfo', '/root/atinfo: 286BSD native i286 executable');
  await command('mkdir /spool/bin', 'at286% ');
  await checkHttpFiles();
  if (lua) {
    await command('mkdir -p /usr/local/bin', 'at286% ');
    await command('mv /usr/lua-test /usr/local/bin/lua10', 'at286% ');
    await command('chmod +x /usr/local/bin/lua10', 'at286% ');
    await command('command -v lua10', '\r\n/usr/local/bin/lua10\r\n');
    await command('lua10', 'usage: lua10');
    await command('echo test input | lua10 /usr/src/examples/lua/filter.lua',
      '\r\ninput: test input\r\n');
  }
  await command('cc -o /spool/bin/httpd /usr/src/ports/extra/httpd.c', 'cc: wrote /spool/bin/httpd');
  await command('cc -o /spool/bin/atinfo-json /usr/src/ports/extra/atinfo-json.c', 'cc: wrote /spool/bin/atinfo-json');
  const hardware = await command('dmesg', 'cpu0: ');
  const cpu = hardware.split('\r\n').find(line => line.startsWith('cpu0: '));
  assert.ok(cpu, hardware);
  const first = await startHttpd();
  const info = await request('/cgi-bin/status');
  assert.equal(info.status, 200);
  assert.equal(info.headers.get('content-type'), 'text/plain');
  const report = await info.text();
  assert.ok(report.includes(cpu), report);
  assert.match(report, /wdc0: ATA PIO/);
  const slots = report.match(/\/spool: (\d+) used, (\d+) free slots/);
  assert.ok(slots, report);
  assert.match(report, /KiB total=\d+ resident=\d+ free=\d+ kernel=\d+ reserved=\d+ unmanaged=\d+/);
  const html = await request('/cgi-bin/status?format=html');
  assert.equal(html.status, 200);
  assert.equal(html.headers.get('content-type'), 'text/html');
  const page = await html.text();
  assert.match(page, /<h1>286BSD system status<\/h1>/);
  assert.match(page, /<pre>[\s\S]*KiB total=\d+[\s\S]*<\/pre>/);
  assert.match(page, /&lt;QEMU HARDDISK&gt;/);
  assert.doesNotMatch(page, /<QEMU HARDDISK>/);
  await command('write /spool/newfile live usage', 'at286% ');
  const now = await request('/cgi-bin/status?format=text');
  assert.equal(now.status, 200);
  assert.match(await now.text(), new RegExp('/spool: ' + (Number(slots[1]) + 1) + ' used, ' +
    (Number(slots[2]) - 1) + ' free slots'));
  const jsonConsole = await command('/spool/bin/atinfo-json', '\r\n{"hardware":');
  const status = JSON.parse(jsonConsole.split('\r\n')[1]);
  assert.ok(status.hardware.includes(cpu), status.hardware.join('\n'));
  assert.ok(status.hardware.some(line => /^wdc0: ATA PIO/.test(line)));
  assert.ok(status.hardware.every(line => !/[\r\n]/.test(line)));
  assert.deepEqual(status.spool, { usedSlots: Number(slots[1]) + 1, freeSlots: Number(slots[2]) - 1 });
  assert.equal(status.memoryKiB.total, Number(report.match(/KiB total=(\d+)/)[1]));
  assert.ok(Object.values(status.memoryKiB).every(value => Number.isInteger(value) && value >= 0));
  const head = await request('/cgi-bin/status', 'HEAD');
  assert.equal(head.status, 200);
  assert.equal(head.headers.get('content-type'), 'text/plain');
  assert.equal(await head.text(), '');
  const htmlHead = await request('/cgi-bin/status?format=html', 'HEAD');
  assert.equal(htmlHead.status, 200);
  assert.equal(htmlHead.headers.get('content-type'), 'text/html');
  assert.equal(await htmlHead.text(), '');
  assert.equal((await request('/missing')).status, 404);
  assert.equal((await request('/cgi-bin/status', 'POST')).status, 501);

  await command('kill ' + first, 'at286% ');
  await command('wait ' + first + '; echo $?', '\r\n143\r\n');
  await startHttpd();
  const restarted = await request('/cgi-bin/status');
  assert.equal(restarted.status, 200);
  const restartedReport = await restarted.text();
  assert.ok(restartedReport.includes(cpu), restartedReport);

  await command('write /root/gateway.c int main(void) { puts("Invalid CGI header"); return 0; }', 'at286% ');
  await command('cc -o /root/atinfo /root/gateway.c', 'cc: wrote /root/atinfo');
  assert.equal((await request('/cgi-bin/status')).status, 502);
  await command('write /root/gateway.c int main(int argc, char **argv) { if (argc != 4) return 1;', 'at286% ');
  await command('append /root/gateway.c puts("Content-Type: text/plain"); puts("");', 'at286% ');
  await command('append /root/gateway.c puts(argv[1]); puts(argv[2]); puts(argv[3]); return 0; }', 'at286% ');
  await command('cc -o /root/atinfo /root/gateway.c', 'cc: wrote /root/atinfo');
  const params = await request('/cgi-bin/status?test=again%20now');
  assert.equal(params.status, 200);
  assert.equal(await params.text(), '-g\nGET\ntest=again%20now\n');
  await command('write /root/gateway.c int main(void){puts("Content-Type: application/json"); puts("");', 'at286% ');
  await command('append /root/gateway.c puts("{\\"ok\\":true}"); return 0;}', 'at286% ');
  await command('cc -o /root/atinfo /root/gateway.c', 'cc: wrote /root/atinfo');
  const json = await request('/cgi-bin/status');
  assert.equal(json.status, 200);
  assert.equal(json.headers.get('content-type'), 'application/json');
  assert.deepEqual(await json.json(), { ok: true });
  const jsonHead = await request('/cgi-bin/status', 'HEAD');
  assert.equal(jsonHead.status, 200);
  assert.equal(jsonHead.headers.get('content-type'), 'application/json');
  assert.equal(await jsonHead.text(), '');
  await command('cp /spool/atinfo /root/atinfo', 'at286% ');
  await command('write /root/rc.conf httpd_enable=YES', 'at286% ');
  await command('reboot', 'started PID');
  const automatic = await request('/cgi-bin/status');
  assert.equal(automatic.status, 200);
  assert.match(await automatic.text(), /\/spool: \d+ used, \d+ free slots/);
  console.log('Passed: HTTP runs the copied native status program and restarts from rc.conf after reboot.');
  console.log('Passed: atinfo-json reports live hardware, memory and spool counts, and HTTP serves JSON CGI output.');
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  await command('cc -DGUEST_CGI -o /spool/bin/guesthttpd /usr/src/ports/extra/httpd.c', 'cc: wrote /spool/bin/guesthttpd');
  await command('cc -o /spool/bin/m4 /usr/src/ports/extra/m4.c', 'cc: wrote /spool/bin/m4');
  await command('/spool/bin/guesthttpd 8081', 'usage: guesthttpd');
  await command('echo $?', '\r\n2\r\n');
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  const client = createConnection({ host: '127.0.0.1', port: telnetPort });
  let remote = '';
  let failure;
  client.on('data', bytes => { remote += bytes.toString('latin1'); });
  client.on('error', error => { failure = error; });
  async function remoteExpect(mark) {
    const deadline = Date.now() + 18000;
    while (!remote.includes(mark)) {
      if (failure) throw failure;
      assert.ok(Date.now() < deadline && guest.exitCode === null, 'Missing ' + JSON.stringify(mark) + ': ' + remote.slice(-1400));
      await pause(25);
    }
  }
  async function remoteCommand(line, marker = 'at286% ') {
    remote = '';
    client.write(line + '\r\n');
    await remoteExpect(marker);
    await remoteExpect('at286% ');
  }
  try {
    await remoteExpect('login: ');
    await remoteCommand('guest');
    await remoteCommand('id -u', '\r\n1000\r\n');
    await remoteCommand('mkdir -p public_html/cgi-bin');
    await remoteCommand('cc -o public_html/cgi-bin/hello /usr/src/examples/cgi/hello.c', 'cc: wrote public_html/cgi-bin/hello');
    await remoteCommand('cp /usr/src/examples/cgi/hello.m4 public_html/cgi-bin/hello.m4');
    await remoteCommand('echo $?', '\r\n0\r\n');
    if (lua) {
      await remoteCommand('cc -o public_html/cgi-bin/luademo /usr/src/examples/cgi/lua.c',
        'cc: wrote public_html/cgi-bin/luademo');
      await remoteCommand('cp /usr/src/examples/cgi/lua.lua public_html/cgi-bin/luademo.lua');
      await remoteCommand('cp public_html/cgi-bin/luademo public_html/cgi-bin/luastop');
      await remoteCommand("echo -n 'while 1 do end' > public_html/cgi-bin/luastop.lua");
      await remoteCommand('echo $?', '\r\n0\r\n');
    }
    await remoteCommand('/spool/bin/guesthttpd 8081 &', 'started PID');
    for (let attempt = 0; attempt < 12; attempt++) {
      if (/\*\.8081[^\r\n]*LISTEN/.test(await command('netstat', 'at286% '))) break;
      await pause(50);
    }
    assert.match(serial, /\*\.8081[^\r\n]*LISTEN/);
    const result = await request('/~guest/cgi-bin/hello?name=286', 'GET', webGuestPort);
    assert.equal(result.status, 200);
    assert.equal(await result.text(), 'uid=1000 method=GET\nquery=name=286\n');
    const guestHead = await request('/~guest/cgi-bin/hello', 'HEAD', webGuestPort);
    assert.equal(guestHead.status, 200);
    assert.equal(await guestHead.text(), '');
    const script = await request('/~guest/cgi-bin/hello.m4', 'GET', webGuestPort);
    assert.equal(script.status, 200);
    assert.equal(await script.text(), 'Hello from 286BSD.\n');
    if (lua) {
      const luaPath = '/~guest/cgi-bin/luademo?name=286%20AT';
      const response = await request(luaPath, 'GET', webGuestPort);
      assert.equal(response.status, 200);
      assert.equal(response.headers.get('content-type'), 'text/plain');
      assert.equal(await response.text(), 'Lua 1.0 CGI on 286BSD\nMethod: GET\nQuery: name=286%20AT\n');
      const head = await request(luaPath, 'HEAD', webGuestPort);
      assert.equal(head.status, 200);
      assert.equal(await head.text(), '');
      assert.equal((await request('/~guest/cgi-bin/luastop', 'GET', webGuestPort)).status, 502);
      assert.equal((await request(luaPath, 'GET', webGuestPort)).status, 200);
      console.log('Passed: a guest-built CGI launcher runs Lua, and the instruction budget ends a looping script.');
    }
    assert.equal((await request('/~guest/cgi-bin/no-such-program', 'GET', webGuestPort)).status, 404);
    assert.equal((await request('/~guest/cgi-bin/example/item', 'GET', webGuestPort)).status, 404);
    console.log('Passed: guest CGI serves compiled programs and m4 files under uid 1000.');
  } finally {
    client.destroy();
  }
} finally {
  guest.kill();
  await closed;
}
