import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createSocket } from 'node:dgram';
import { once } from 'node:events';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, emulator = 'qemu-system-i386'] = process.argv;
assert.ok(disk, 'Pass a server CF image');
const server = createSocket('udp4');
server.bind(0, '127.0.0.1');
await once(server, 'listening');
const port = server.address().port;
let issue;
const namePointer = Buffer.from([192, 12]);
const hostName = Buffer.concat([Buffer.from([4]), Buffer.from('mail'), namePointer]);
const samples = new Map([
  [1, Buffer.from([192, 0, 2, 42])],
  [2, hostName],
  [5, hostName],
  [12, hostName],
  [15, Buffer.concat([Buffer.from([0, 10]), hostName])],
  [16, Buffer.from([3, 102, 111, 111, 3, 98, 97, 114])],
  [28, Buffer.from('20010db8000000000000000000000042', 'hex')],
]);
server.on('message', (request, peer) => {
  try {
    assert.equal(request.readUInt16BE(4), 1);
    assert.equal(request.readUInt16BE(request.length - 2), 1);
    const qtype = request.readUInt16BE(request.length - 4);
    const label = request.subarray(13, 13 + request[12]).toString('ascii');
    const header = Buffer.from(request);
    header[2] = label === 'truncated' ? 0x83 : 0x81;
    header[3] = label === 'absent' ? 0x83 : 0x80;
    if (label === 'uppercase') header[13] = 'U'.charCodeAt(0);
    if (label === 'wrong-question') header[13] = 'x'.charCodeAt(0);
    const rr = Buffer.alloc(12);
    namePointer.copy(rr);
    rr.writeUInt16BE(qtype, 2);
    rr.writeUInt16BE(1, 4);
    rr.writeUInt32BE(60, 6);
    let data = samples.get(qtype);
    if (label === 'full') {
      const second = 512 - header.length - rr.length - 257;
      data = Buffer.concat([Buffer.from([255]), Buffer.alloc(255, 'a'),
        Buffer.from([second]), Buffer.alloc(second, 'b')]);
    }
    assert.ok(data);
    rr.writeUInt16BE(data.length + (label === 'short-record' ? 1 : 0), 10);
    header.writeUInt16BE(1, 6);
    server.send(Buffer.concat([header, rr, data]), peer.port, peer.address);
  } catch (error) { issue = error; }
});
const guest = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', '4M', '-boot', 'c', '-display', 'none',
  '-monitor', 'none', '-serial', 'stdio', '-no-reboot',
  '-drive', 'file=' + disk + ',if=ide,format=raw,snapshot=on',
  '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9', '-netdev', 'user,id=lan',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let text = '';
guest.stdout.on('data', bytes => {
  text += bytes.toString('latin1');
});
async function prompt(timeout = 45000) {
  const deadline = Date.now() + timeout;
  while (!text.endsWith('at286% ')) {
    if (issue) throw issue;
    assert.ok(Date.now() < deadline && guest.exitCode === null, text.slice(-2600));
    await pause(30);
  }
}
async function command(line, expected, status) {
  text = '';
  guest.stdin.write(line + '\r');
  await prompt();
  assert.match(text, expected);
  if (status === undefined) return;
  text = '';
  guest.stdin.write('echo $?\r');
  await prompt();
  assert.match(text, new RegExp('\\r\\n' + status + '\\r\\n'));
}
try {
  await prompt();
  await command('srcmount', /Mounted read-only \/usr\/src overlay/);
  await command('mkdir -p /spool/bin', /at286% /, 0);
  await command('make -f /usr/src/ports/extra/Makefile.dig',
    /cc: wrote \/spool\/bin\/dig-response/, 0);
  await command('man 1 dig', /DIG\(1\)/);
  const dig = '/spool/bin/dig @10.0.2.2 -p ' + port + ' ';
  await command(dig + 'example.test', /example\.test\.\s+IN\s+A\s+192\.0\.2\.42/, 0);
  await command(dig + '+short example.test AAAA', /2001:db8:0:0:0:0:0:42/, 0);
  await command(dig + '+short example.test MX', /10 mail\.example\.test\./, 0);
  await command(dig + '+short example.test CNAME', /mail\.example\.test\./, 0);
  await command(dig + '+short example.test NS', /mail\.example\.test\./, 0);
  await command(dig + '+short 1.2.0.192.in-addr.arpa PTR', /mail\.1\.2\.0\.192\.in-addr\.arpa\./, 0);
  await command(dig + '+short example.test TXT', /"foo" "bar"/, 0);
  await command(dig + '+short full.test TXT', /"a{255}" "b{100,}"/, 0);
  await command(dig + '+short uppercase.test', /192\.0\.2\.42/, 0);
  await command(dig + 'absent.test', /dig: NXDOMAIN/, 1);
  await command(dig + 'truncated.test', /dig: truncated UDP response/, 1);
  await command(dig + 'wrong-question.test', /dig: question mismatch/, 1);
  await command(dig + 'short-record.test', /dig: invalid record length/, 1);
  await command(dig + 'example.test UNSUPPORTED', /usage: dig/, 2);
  await command('/spool/bin/dig @10.0.2.2 -p 12x example.test', /usage: dig/, 2);
  console.log('Passed: native UDP DNS queries, common answer types, and response checks.');
} finally {
  server.close();
  guest.kill();
  await closed;
}
