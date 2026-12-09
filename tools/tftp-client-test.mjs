import assert from 'node:assert/strict';
import { maxFileBytes, sectorBytes } from './cf-layout.mjs';
import { decodeUu } from './uu.mjs';

export function tftpClientTest(sendUdp, clientIp, waitFor) {
  const serverIp = Buffer.from([192, 0, 2, 81]);
  const serverPort = 32270;
  const small = Buffer.from('fetched over TFTP\r\n');
  const large = Buffer.from(Array.from({ length: maxFileBytes }, (_, index) => (index * 23 + Math.floor(index / 257)) & 255));
  const overflow = Buffer.concat([large, Buffer.from([0])]);
  const files = new Map([['large', large], ['exact', large.subarray(0, 1024)], ['broken', large.subarray(0, 512)]]);
  let requests = 0;
  let smallAcks = 0;
  let active;

  function data(port, block, bytes, source = serverIp) {
    const header = Buffer.from([0, 3, 0, 0]);
    header.writeUInt16BE(block, 2);
    sendUdp(Buffer.concat([header, bytes]), port, serverPort, source);
  }

  function sendBlock() {
    const offset = (active.block - 1) * 512;
    data(active.port, active.block, active.bytes.subarray(offset, offset + 512));
  }

  function acknowledge(port, block) {
    if (active?.port !== port) {
      assert.equal(block, 1);
      if (++smallAcks === 1) data(port, block, small);
      return;
    }
    if (block < active.block || active.finished) return;
    assert.equal(block, active.block);
    if (active.name === 'large' && block === 1 && !active.repeated) {
      active.repeated = true;
      sendBlock();
      return;
    }
    if (active.name === 'broken') {
      sendUdp(Buffer.from('\0\u0005\0\0test failure\0', 'ascii'), port, serverPort, serverIp);
      active.finished = true;
      return;
    }
    if (block * 512 > active.bytes.length) {
      active.finished = true;
      return;
    }
    active.block++;
    sendBlock();
  }

  function receive(frame, segment) {
    const port = segment.readUInt16BE(0);
    assert.deepEqual(frame.subarray(30, 34), serverIp);
    assert.equal(segment.readUInt16BE(4), segment.length);
    if (segment.readUInt16BE(2) === serverPort) {
      assert.equal(segment.length, 12);
      assert.equal(segment.readUInt16BE(8), 4);
      acknowledge(port, segment.readUInt16BE(10));
      return;
    }
    assert.equal(segment.readUInt16BE(2), 69);
    assert.equal(segment.readUInt16BE(8), 1);
    const [name, mode, end] = segment.subarray(10).toString('ascii').split('\0');
    assert.equal(mode, 'octet');
    assert.equal(end, '');
    if (files.has(name) || name === 'overflow') {
      if (active?.port !== port) active = { name, port, bytes: files.get(name) ?? overflow, block: 1 };
      sendBlock();
    } else if (name === 'missing') {
      sendUdp(Buffer.from('\0\u0005\0\u0001file missing\0', 'ascii'), port, serverPort, serverIp);
    } else if (name === 'oversize') {
      data(port, 1, Buffer.alloc(512));
    } else if (name === 'demo.c') {
      data(port, 1, Buffer.from('int main(void) { return 29; }\r\n'));
    } else {
      assert.equal(name, 'readme');
      data(port, 1, small, ++requests === 1 ? clientIp : serverIp);
    }
  }

  async function check(command, guest, splitShell) {
    const prompt = 'at286% ';
    await command('tftp 192.0.2.81 get readme /tmp/fetched', small.length + ' bytes received');
    await waitFor('TFTP client duplicate DATA acknowledgement', () => smallAcks === 2);
    assert.equal(requests, 2);
    await command('cat /tmp/fetched', '\r\nfetched over TFTP\r\n');
    await command('tftp 192.0.2.81 get oversize /tmp/fetched', 'file exceeds 511 bytes');
    await command('cat /tmp/fetched', '\r\nfetched over TFTP\r\n');
    await command('rm /tmp/fetched', prompt);
    await command('tftp 192.0.2.81 get demo.c - | cc -o fetched -', 'cc: wrote fetched');
    await command('./fetched', prompt);
    await command('echo $?', '\r\n29\r\n');
    await command('rm fetched', prompt);
    if (!splitShell) return;

    for (const [file, fixture] of files) {
      const destination = file === 'exact' ? '- > /spool/download' : '/spool/download';
      let expected = prompt;
      if (file === 'large') expected = maxFileBytes + ' bytes received';
      if (file === 'broken') expected = 'tftp: transfer failed or busy';
      await command(`tftp 192.0.2.81 get ${file} ${destination}`, expected, guest, 15000);
      await command('echo $?', `\r\n${file === 'broken' ? 1 : 0}\r\n`);
      await waitFor('TFTP final block or error', () => active?.finished);
      const encoded = await command('uuencode /spool/download DOWNLOAD.BIN', '\r\nend\r\n', guest, 15000);
      assert.deepEqual(decodeUu(encoded, 'DOWNLOAD.BIN'), fixture);
    }
    await command('tftp 192.0.2.81 get missing /spool/download', 'tftp: transfer failed or busy');
    await command('echo $?', '\r\n1\r\n');
    const kept = await command('uuencode /spool/download DOWNLOAD.BIN', '\r\nend\r\n', guest, 15000);
    assert.deepEqual(decodeUu(kept, 'DOWNLOAD.BIN'), files.get('broken'));
    await command('tftp 192.0.2.81 get overflow /spool/download', 'tftp: spool limit 65535', guest, 15000);
    await command('echo $?', '\r\n1\r\n');
    assert.equal(active.block, Math.ceil(overflow.length / sectorBytes));
    assert.ok(!active.finished);
    const clipped = await command('uuencode /spool/download DOWNLOAD.BIN', '\r\nend\r\n', guest, 15000);
    assert.deepEqual(decodeUu(clipped, 'DOWNLOAD.BIN'), large);
    await command('rm /spool/download', prompt);
    console.log('Passed: TFTP streamed a 65,535-byte file to CF, handled duplicate and empty final blocks, and retained an exact prefix after a server error.');
  }

  return { receive, check };
}
