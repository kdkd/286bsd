import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { checkScreenEditor, checkEditorCapacity } from './editor-test.mjs';
import { decodeUu } from './uu.mjs';
import { checkFtpCf, checkRoot, checkSpoolSessions, checkSwap } from './storage-test.mjs';
import { checkDescriptors, checkFileStatus, checkForLoops, checkLocalArrays, checkNameMutation,
  checkWorkingDirectory, checkWritableFiles, startJob } from './native-test.mjs';
import { checkLoginProfile, checkNativeTerminal } from './terminal-test.mjs';
import { checkSeek } from './seek-test.mjs';
import { tftpClientTest } from './tftp-client-test.mjs';
import { makeZStory, storyTitle, storyLine } from './z-story.mjs';

const [, , emulator = 'qemu-system-i386', image = 'build/boot-test.img'] = process.argv;
const cfDisk = process.env.BSD286_CF;
const cfBoot = process.env.BSD286_CF_BOOT === '1';
const splitShell = process.env.BSD286_CF_SPLIT === '1';
const testDhcpLease = process.env.BSD286_TEST_DHCP_LEASE === '1';
const testNetmask = process.env.BSD286_TEST_NETMASK === '1';
const testUdpSocket = process.env.BSD286_TEST_UDP_SOCKET === '1';
const testTftpPut = process.env.BSD286_TEST_TFTP_PUT === '1';
const testTftpd = process.env.BSD286_TEST_TFTPD;
const testSyslog = process.env.BSD286_TEST_SYSLOG;
const testTcpConnect = process.env.BSD286_TEST_TCP_CONNECT === '1';
const testFetch = process.env.BSD286_TEST_FETCH;
const testFtpGet = process.env.BSD286_TEST_FTPGET;
const testFinger = process.env.BSD286_TEST_FINGER === '1';
const testPoll = process.env.BSD286_TEST_POLL === '1';
const testNc = process.env.BSD286_TEST_NC;
const testTelnetClient = process.env.BSD286_TEST_TELNET_CLIENT;
const testTraceroute = process.env.BSD286_TEST_TRACEROUTE === '1';
const testTcpListen = process.env.BSD286_TEST_TCP_LISTEN === '1';
const tcpLoopbackTest = process.env.BSD286_TEST_TCP_LOOPBACK;
const noNic = tcpLoopbackTest === 'nonic';
const testInetd = process.env.BSD286_TEST_INETD;
const useNativeDns = testFetch || testFtpGet || testFinger || testTelnetClient || testTraceroute || testNc;
if (cfBoot && !cfDisk) throw new Error('BSD286_CF_BOOT requires a CF disk image');
const qemu = spawn(emulator, [
  '-machine', 'isapc', '-cpu', '486', '-m', process.env.BSD286_RAM || '9M', '-boot', cfBoot ? 'c' : 'a',
  ...(cfBoot ? [] : ['-drive', `file=${image},if=floppy,format=raw,readonly=on`]),
  '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-no-reboot',
  ...(noNic ? ['-nic', 'none'] : [
    '-device', `ne2k_isa,netdev=lan,iobase=${process.env.NE2K_BASE || '0x300'},irq=${process.env.NE2K_IRQ || '9'}`,
    '-netdev', 'socket,id=lan,fd=3',
  ]),
  ...(process.env.BSD286_SWAP ? ['-drive', 'file=' + process.env.BSD286_SWAP + ',if=ide,index=2,format=raw'] : []),
  ...(cfDisk ? ['-drive', 'file=' + cfDisk + ',if=ide,index=0,format=raw'] : []),
], { stdio: ['pipe', 'pipe', 'inherit', 'pipe'] });

const wire = qemu.stdio[3];
const clientMac = Buffer.from('525400aabbcc', 'hex');
const clientIp = Buffer.from([10, 0, 2, 2]);
const resolverIp = Buffer.from([10, 0, 2, 3]);
const partialPingPeer = Buffer.from([192, 0, 2, 41]);
const silentPingPeer = Buffer.from([192, 0, 2, 42]);
const nativeDnsNames = [];
const guestIp = Buffer.from([10, 0, 2, 15]);
let guestMac;
let echoReply = false;
let traceMode = 'hops';
const traceTtls = [];
let tftpBytes;
let tftpNext;
let tftpDone;
let tftpRetried;
const tftpClient = tftpClientTest(sendUdp, clientIp, waitFor);
let dnsQueries = 0;
let dhcpMessages = 0;
let dhcpRecoverySeen = false;
let dhcpRecoveryReady = false;
const subnetPeer = Buffer.from([10, 0, 5, 2]);
const subnetArp = [];
const nativeUdpPort = 24000;
const nativeUdpPeer = 40000;
const nativeUdpOutput = [];
let nativeUdpArp = 0;
const tftpPutPort = 41069;
const tftpPutData = 41070;
const tftpPutTransfers = new Map();
const tftpdReplies = [];
const tftpdClientPort = 39300;
const tftpdWrongPort = 39301;
const nativeTcpPort = 49000;
const nativeTcpClosedPort = 49001;
const nativeTcpClosingPort = 49002;
const unansweredTcpAddress = Buffer.from([10, 0, 2, 99]);
let unansweredTcpRequests = 0;
let nativeTcp;
let nativeTcpClosing;
let nativeTcpSyns = 0;
let nativeTcpRefused = false;
let nativeTcpRetransmit;
let nativeTcpRetrySeen = false;
const nativeTcpOutput = [];
const fetchPort = 48080;
const fetchSessions = new Map();
const fetchBody = Buffer.from(Array.from({ length: 2051 }, (_, i) => i * 71 & 255));
const fetchLarge = Buffer.from(Array.from({ length: 65540 }, (_, i) => 33 + i % 90));
const fetchResumeWide = Buffer.concat([Buffer.alloc(32769), fetchLarge.subarray(0, 32766)]);
const ftpGetPort = 46021;
const ftpGetData = 46212;
const fingerServicePort = 79;
const fingerTestPort = 49079;
const whoisServicePort = 43;
const whoisTestPort = 49043;
const outboundPeers = new Map();
const outboundConnections = new Map();
const ncPort = 47000;
const ncSessions = new Map();
const ncBody = Buffer.from(Array.from({ length: 1537 }, (_, i) => i % 253));
const ncGreeting = Buffer.from(Array.from({ length: 512 }, (_, i) => i * 23 & 255));
const telnetPeerPort = 47023;
let telnetPeer;
const clients = new Map();
const guest = newClient(32000);
const games = newClient(32001);
const operator = newClient(32002);
let serial = '';
let frames = Buffer.alloc(0);
let failure;
const closed = new Promise((resolve) => qemu.once('close', resolve));
qemu.on('error', (error) => { failure ??= error; });
qemu.stdout.setEncoding('ascii');
qemu.stdout.on('data', (data) => { serial += data; });
qemu.stdin.on('error', (error) => { failure ??= error; });
wire.on('error', (error) => { failure ??= error; });

function checksum(...buffers) {
  const data = Buffer.concat(buffers);
  let sum = 0;
  for (let offset = 0; offset < data.length; offset += 2) {
    sum += (data[offset] << 8) | (data[offset + 1] ?? 0);
    sum = (sum & 0xffff) + (sum >>> 16);
  }
  return sum ^ 0xffff;
}

function tcpPseudo(source, destination, length) {
  return Buffer.concat([source, destination, Buffer.from([0, 6, length >> 8, length & 255])]);
}

function sendFrame(destination, type, body) {
  const header = Buffer.alloc(14);
  destination.copy(header);
  clientMac.copy(header, 6);
  header.writeUInt16BE(type, 12);
  const length = Buffer.alloc(4);
  length.writeUInt32BE(Math.max(60, header.length + body.length));
  const padding = Buffer.alloc(length.readUInt32BE() - header.length - body.length);
  wire.write(Buffer.concat([length, header, body, padding]));
}

function arp() {
  const packet = Buffer.from('00010800060400010000000000000000000000000000000000000000', 'hex');
  clientMac.copy(packet, 8);
  clientIp.copy(packet, 14);
  guestIp.copy(packet, 24);
  sendFrame(Buffer.alloc(6, 255), 0x0806, packet);
}

function newClient(port, serverPort = 23) {
  const client = { port, serverPort, sequence: 123456 + port, guestSequence: undefined, terminal: '', finished: false };
  clients.set(port, client);
  return client;
}

function tcp(client, flags, payload = Buffer.alloc(0)) {
  const ip = Buffer.alloc(20);
  const segment = Buffer.alloc(20);
  ip.set([0x45, 0]);
  ip.writeUInt16BE(40 + payload.length, 2);
  ip.set([64, 6], 8);
  clientIp.copy(ip, 12);
  guestIp.copy(ip, 16);
  ip.writeUInt16BE(checksum(ip), 10);
  segment.writeUInt16BE(client.port);
  segment.writeUInt16BE(client.serverPort, 2);
  segment.writeUInt32BE(client.sequence, 4);
  segment.writeUInt32BE(client.guestSequence ?? 0, 8);
  segment.set([0x50, flags, 0x08, 0x00], 12);
  if (client.receiveWindow !== undefined) segment.writeUInt16BE(client.receiveWindow, 14);
  segment.writeUInt16BE(checksum(tcpPseudo(clientIp, guestIp, 20 + payload.length), segment, payload), 16);
  sendFrame(guestMac, 0x0800, Buffer.concat([ip, segment, payload]));
  client.sequence += payload.length + Number(Boolean(flags & 3));
}

function sendIcmp(message, source = clientIp) {
  const ip = Buffer.alloc(20);
  ip[0] = 0x45;
  ip.writeUInt16BE(20 + message.length, 2);
  ip.set([64, 1], 8);
  source.copy(ip, 12);
  guestIp.copy(ip, 16);
  ip.writeUInt16BE(checksum(ip), 10);
  message.writeUInt16BE(0, 2);
  message.writeUInt16BE(checksum(message), 2);
  sendFrame(guestMac, 0x0800, Buffer.concat([ip, message]));
}

function readFrame(frame) {
  const type = frame.readUInt16BE(12);
  if (type === 0x0806) {
    if (frame.readUInt16BE(20) === 1) {
      const packet = Buffer.from(frame.subarray(14, 42));
      const mac = Buffer.from(packet.subarray(8, 14));
      const source = Buffer.from(packet.subarray(24, 28));
      const target = Buffer.from(packet.subarray(14, 18));
      if (testTcpConnect && source.equals(unansweredTcpAddress)) {
        unansweredTcpRequests++;
        return;
      }
      assert.ok(source.equals(clientIp) || (testDhcpLease && source.equals(secondDhcpServer)) ||
        (useNativeDns && source.equals(resolverIp)) ||
        (testNetmask && source.equals(subnetPeer)), 'unexpected ARP destination: ' + [...source].join('.'));
      if (testNetmask) subnetArp.push(source);
      if (testUdpSocket) nativeUdpArp++;
      packet.writeUInt16BE(2, 6);
      clientMac.copy(packet, 8);
      source.copy(packet, 14);
      mac.copy(packet, 18);
      target.copy(packet, 24);
      sendFrame(mac, 0x0806, packet);
      return;
    }
    assert.equal(frame.readUInt16BE(20), 2);
    assert.deepEqual(frame.subarray(28, 32), guestIp);
    guestMac = Buffer.from(frame.subarray(22, 28));
    return;
  }
  assert.equal(type, 0x0800);
  assert.equal(checksum(frame.subarray(14, 34)), 0,
    'Invalid guest IPv4 checksum: ' + frame.subarray(0, 60).toString('hex'));
  const segment = frame.subarray(34, 14 + frame.readUInt16BE(16));
  if (frame[23] === 1) {
    assert.equal(checksum(segment), 0);
    if (segment[0] === 0) {
      assert.equal(segment.readUInt16BE(4), 0x1234);
      echoReply = true;
    } else {
      assert.equal(segment[0], 8);
      if (testTraceroute && traceMode !== 'ping' && traceIcmp(frame)) return;
      const target = frame.subarray(30, 34);
      if (target.equals(silentPingPeer) ||
          (target.equals(partialPingPeer) && segment.readUInt16BE(6) === 2)) return;
      const response = Buffer.from(segment);
      response[0] = 0;
      sendIcmp(response, target);
    }
    return;
  }
  if (frame[23] === 17) {
    if (testUdpSocket && segment.readUInt16BE(2) === nativeUdpPeer) {
      assert.equal(segment.readUInt16BE(0), nativeUdpPort);
      assert.equal(segment.readUInt16BE(4), segment.length);
      const pseudo = Buffer.from([0, 17, segment.length >> 8, segment.length & 255]);
      assert.notEqual(segment.readUInt16BE(6), 0);
      assert.equal(checksum(frame.subarray(26, 34), pseudo, segment), 0);
      nativeUdpOutput.push(Buffer.from(segment.subarray(8)));
    } else if (testTftpPut && [tftpPutPort, tftpPutData].includes(segment.readUInt16BE(2))) {
      readTftpPut(frame, segment);
    } else if (testTftpd && [tftpdClientPort, tftpdWrongPort].includes(segment.readUInt16BE(2))) {
      const length = segment.length;
      const pseudo = Buffer.from([0, 17, length >> 8, length & 255]);
      assert.equal(checksum(frame.subarray(26, 34), pseudo, segment), 0);
      assert.equal(segment.readUInt16BE(4), length);
      tftpdReplies.push({
        from: segment.readUInt16BE(0), to: segment.readUInt16BE(2),
        data: Buffer.from(segment.subarray(8)),
      });
    } else if (segment.readUInt16BE(2) === 67) readDhcpQuery(frame, segment);
    else if (segment.readUInt16BE(2) === 53) readDnsQuery(frame, segment);
    else if (segment.readUInt16BE(0) >= 55000) tftpClient.receive(frame, segment);
    else readTftp(segment);
    return;
  }
  assert.equal(frame[23], 6);
  assert.equal(checksum(tcpPseudo(guestIp, clientIp, segment.length), segment), 0);
  const port = segment.readUInt16BE(2);
  if (testTcpConnect && port >= nativeTcpPort && port <= nativeTcpClosingPort) {
    readNativeTcp(segment, port);
    return;
  }
  if (testFetch && port === fetchPort) {
    readFetchPeer(segment);
    return;
  }
  if ((testFtpGet && (port === ftpGetPort || port === ftpGetData)) ||
      (testFinger && [fingerServicePort, fingerTestPort, whoisServicePort, whoisTestPort].includes(port))) {
    readOutboundPeer(segment, port);
    return;
  }
  if (testNc && port === ncPort) {
    readNcPeer(segment);
    return;
  }
  if (testTelnetClient && port === telnetPeerPort) {
    readTelnetPeer(segment);
    return;
  }
  const client = clients.get(segment.readUInt16BE(2));
  assert.ok(client, "guest responded to an unknown connection");
  assert.equal(segment.readUInt16BE(0), client.serverPort);
  const sequence = segment.readUInt32BE(4);
  const flags = segment[13];
  const payload = segment.subarray((segment[12] >> 4) * 4);
  if (flags & 16) {
    client.acknowledged = segment.readUInt32BE(8);
    client.window = segment.readUInt16BE(14);
  }
  if (flags & 2) {
    assert.equal(flags & 16, 16);
    assert.deepEqual(segment.subarray(20, 24), Buffer.from([2, 4, 2, 0]));
    assert.equal(segment.readUInt32BE(8), client.sequence);
    client.guestSequence = sequence + 1;
    if (!client.holdSynAck) tcp(client, 16);
    return;
  }
  if (payload.length || (flags & 1)) {
    if (sequence === client.guestSequence) {
      client.terminal += payload.toString('latin1');
      client.guestSequence += payload.length + Number(Boolean(flags & 1));
      if (payload.length && client.pauseOnData) client.receiveWindow = 0;
      if (flags & 1) client.finished = true;
    }
    tcp(client, 16);
  }
}

function traceIcmp(frame) {
  const ttl = frame[22];
  traceTtls.push(ttl);
  if (traceMode === 'hops' && ttl === 2) return true;
  if (traceMode === 'hops' && ttl === 3) return false;
  assert.equal(ttl, 1);
  const error = Buffer.alloc(36);
  error[0] = traceMode === 'hops' ? 11 : 3;
  error[1] = traceMode === 'hops' ? 0 : 1;
  frame.copy(error, 8, 14, 42);
  if (traceMode === 'hops') {
    const wrong = Buffer.from(error);
    wrong[35] ^= 1;
    sendIcmp(wrong, Buffer.from([192, 0, 2, 99]));
  }
  sendIcmp(error, Buffer.from([192, 0, 2, 1]));
  return true;
}

function readNativeTcp(segment, port) {
  const from = segment.readUInt16BE(0);
  const sequence = segment.readUInt32BE(4);
  const acknowledgement = segment.readUInt32BE(8);
  const flags = segment[13];
  assert.ok(from >= 49152 && from < 50176);
  if (port === nativeTcpClosingPort) {
    if (flags === 2) {
      nativeTcpClosing = newClient(port, from);
      nativeTcpClosing.guestSequence = sequence + 1;
      tcp(nativeTcpClosing, 18);
    } else if (flags === 17) {
      assert.equal(sequence, nativeTcpClosing.guestSequence);
      nativeTcpClosing.guestSequence++;
      tcp(nativeTcpClosing, 25, Buffer.from('reply'));
      nativeTcpClosing.finished = true;
    } else if (nativeTcpClosing.finished) {
      assert.equal(flags, 16);
      assert.equal(acknowledgement, nativeTcpClosing.sequence);
      nativeTcpClosing.complete = true;
    }
    return;
  }
  if (flags & 2) {
    assert.equal(flags, 2);
    assert.deepEqual(segment.subarray(20, 24), Buffer.from([2, 4, 2, 0]));
    if (port === nativeTcpClosedPort) {
      const closed = newClient(port, from);
      closed.guestSequence = sequence + 1;
      tcp(closed, 20);
      nativeTcpRefused = true;
      return;
    }
    nativeTcpSyns++;
    if (nativeTcp) {
      assert.equal(nativeTcp.serverPort, from);
      assert.equal(nativeTcp.guestSequence, sequence + 1);
    } else {
      nativeTcp = newClient(port, from);
      nativeTcp.guestSequence = sequence + 1;
    }
    if (nativeTcpSyns === 2) {
      nativeTcp.guestSequence++;
      tcp(nativeTcp, 18);
      nativeTcp.sequence--;
      nativeTcp.guestSequence--;
      tcp(nativeTcp, 18);
    }
    return;
  }
  assert.equal(from, nativeTcp.serverPort);
  assert.ok(flags & 16);
  nativeTcp.acknowledged = acknowledgement;
  nativeTcp.window = segment.readUInt16BE(14);
  const payload = segment.subarray((segment[12] >> 4) * 4);
  if (payload.length && !nativeTcpRetrySeen) {
    if (!nativeTcpRetransmit) {
      nativeTcpRetransmit = Buffer.from(payload);
      return;
    }
    assert.deepEqual(payload, nativeTcpRetransmit);
    nativeTcpRetrySeen = true;
  }
  if (payload.length || flags & 1) {
    if (sequence === nativeTcp.guestSequence) {
      nativeTcpOutput.push(Buffer.from(payload));
      if (flags & 1) nativeTcp.finished = true;
      nativeTcp.guestSequence += payload.length + Number(Boolean(flags & 1));
    }
    tcp(nativeTcp, 16);
  }
}

function readFetchPeer(segment) {
  const from = segment.readUInt16BE(0);
  const sequence = segment.readUInt32BE(4);
  const acknowledgement = segment.readUInt32BE(8);
  const flags = segment[13];
  if (flags === 2) {
    const peer = newClient(fetchPort, from);
    peer.guestSequence = sequence + 1;
    peer.request = '';
    fetchSessions.set(from, peer);
    tcp(peer, 18);
    return;
  }
  const peer = fetchSessions.get(from);
  const payload = segment.subarray((segment[12] >> 4) * 4);
  if (payload.length && sequence === peer.guestSequence) {
    peer.guestSequence += payload.length;
    peer.request += payload.toString('ascii');
  }
  if (!peer.response && peer.request.endsWith('\r\n\r\n')) {
    const request = peer.request.match(/^(GET|HEAD) (\S+) HTTP\/1\.1/);
    assert.ok(request, peer.request);
    const [, method, path] = request;
    const host = ['/body?q=286', '/redirect', '/Final?Case=Mixed'].includes(path) ? 'Archive.Test' : '10.0.2.2';
    assert.equal(method, path.startsWith('/size') ? 'HEAD' : 'GET');
    const resume = path.startsWith('/resume-');
    const wide = path === '/resume-wide';
    const startAt = wide ? 32769 : path === '/resume-ram' ? 128 : 513;
    const rangeHeader = resume ? 'Range: bytes=' + startAt + '-\r\nAccept-Encoding: identity\r\n' : '';
    assert.equal(peer.request, method + ' ' + path + ' HTTP/1.1\r\nHost: ' + host + ':' + fetchPort +
      '\r\nConnection: close\r\n' + rangeHeader + '\r\n');
    if (path === '/resume-redirect') {
      peer.response = [Buffer.from('HTTP/1.1 307 Redirect\r\nLocation: /resume-tail\r\n\r\n')];
    } else if (resume && path !== '/resume-whole') {
      const full = wide ? fetchResumeWide : fetchBody;
      const start = path === '/resume-mismatch' ? startAt + 1 : startAt;
      const end = full.length - 1;
      const size = end - start + 1;
      const header = 'HTTP/1.1 206 Partial Content\r\nContent-Range: bytes ' + start + '-' + end +
        '/' + full.length + '\r\nContent-Length: ' + size + '\r\n\r\n';
      const body = full.subarray(start, path === '/resume-short' ? start + 5 : full.length);
      peer.response = [Buffer.from(header)];
      for (let offset = 0; offset < body.length; offset += 512) peer.response.push(body.subarray(offset, offset + 512));
      peer.sendFin = true;
    } else if (['/body?q=286', '/Final?Case=Mixed', '/resume-whole', '/ram-output'].includes(path)) {
      peer.response = [
        Buffer.from('HTTP/1.0 200 OK\r\nContent-Len'),
        Buffer.from('gth: 2051\r\n\r'),
        Buffer.concat([Buffer.from('\n'), fetchBody.subarray(0, 511)]),
        fetchBody.subarray(511, 1023),
        fetchBody.subarray(1023, 1535),
        fetchBody.subarray(1535, 2047),
        fetchBody.subarray(2047),
      ];
    } else if (path === '/redirect') {
      peer.response = [Buffer.from('HTTP/1.0 302 Found\r\nLoCaTiOn: \t/Final?Case=Mixed \t\r\n\r\n')];
    } else if (path === '/size-redirect') {
      peer.response = [Buffer.from('HTTP/1.0 301 Moved\r\nLocation: http://10.0.2.2:' + fetchPort + '/size-zero\r\n\r\n')];
    } else if (/^\/size-(303|307|308)$/.test(path)) {
      peer.response = [Buffer.from('HTTP/1.0 ' + path.slice(-3) + ' Redirect\r\nLocation: /size-zero\r\n\r\n')];
    } else if (path === '/dir/start?next=/decoy') {
      peer.response = [Buffer.from('HTTP/1.0 302 Found\r\nLocation: ../other/./saved?Case=A#anchor\r\n\r\n')];
    } else if (path === '/dir/query?prev=/other') {
      peer.response = [Buffer.from('HTTP/1.0 307 Redirect\r\nLocation: ?new=/tail\r\n\r\n')];
    } else if (path === '/size-relative/start') {
      peer.response = [Buffer.from('HTTP/1.0 308 Redirect\r\nLocation: done\r\n\r\n')];
    } else if (path === '/base-relative') {
      peer.response = [Buffer.from('HTTP/1.0 301 Moved\r\nLocation: //10.0.2.2:' + fetchPort + '/new-root#part\r\n\r\n')];
    } else if (path === '/size-relative/done') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\nContent-Length: 17\r\n\r\n')];
    } else if (['/other/saved?Case=A', '/dir/query?new=/tail', '/new-root', '/?root=/'].includes(path)) {
      const body = 'relative OK\r\n';
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\nContent-Length: ' + body.length + '\r\n\r\n' + body)];
    } else if (path === '/redirect-loop') {
      peer.response = [Buffer.from('HTTP/1.0 302 Found\r\nLocation: /redirect-loop\r\n\r\n')];
    } else if (path === '/large') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\nContent-Length: ' + fetchLarge.length + '\r\n\r\n')];
      for (let offset = 0; offset < fetchLarge.length; offset += 512) {
        peer.response.push(fetchLarge.subarray(offset, offset + 512));
      }
    } else if (path === '/chunked') {
      peer.response = [
        Buffer.from('HTTP/1.1 200 OK\r\nTransfer-Encoding: \tChUnKeD \t\r\n\r\nF'),
        Buffer.from('F \t; flavor="a;b"\r'),
        Buffer.concat([Buffer.from('\n'), fetchBody.subarray(0, 255)]),
        Buffer.from('\r\n704\r\n'),
      ];
      for (let offset = 255; offset < fetchBody.length; offset += 512) {
        peer.response.push(fetchBody.subarray(offset, offset + 512));
      }
      peer.response.push(Buffer.from('\r\n0\r\nExtra: ignored\r'), Buffer.from('\n\r\n'));
    } else if (path === '/chunk-large') {
      peer.response = [Buffer.from('HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10004\r\n')];
      for (let offset = 0; offset < fetchLarge.length; offset += 512) {
        peer.response.push(fetchLarge.subarray(offset, offset + 512));
      }
      peer.response.push(Buffer.from('\r\n0\r\n\r\n'));
    } else if (path === '/chunk-empty') {
      peer.response = [Buffer.from('HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n')];
    } else if (path === '/close') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\n\r\nclosed\r\n')];
      peer.sendFin = true;
    } else if (path.startsWith('/bad-chunk-') || path === '/size-chunked') {
      const frames = {
        '/bad-chunk-short': '\r\n5\r\ncut',
        '/bad-chunk-trailer': '\r\n1\r\nx\r\n0\r\nX: missing end\r\n',
        '/bad-chunk-overflow': '\r\n100000000\r\n',
        '/bad-chunk-conflict': 'Content-Length: 4\r\n\r\n0\r\n\r\n',
        '/bad-chunk-legacy': '\r\n0\r\n\r\n',
        '/bad-chunk-terminator': '\r\n1\r\nx\n0\r\n\r\n',
        '/size-chunked': '\r\n',
      };
      const minor = path === '/bad-chunk-legacy' ? 0 : 1;
      peer.response = [Buffer.from(`HTTP/1.${minor} 200 OK\r\nTransfer-Encoding: chunked\r\n` + frames[path])];
      peer.sendFin = path !== '/size-chunked';
    } else if (path === '/overflow') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\nContent-Length: 4294967296\r\n\r\n')];
      peer.sendFin = true;
    } else if (path === '/short') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\ncontent-length: 20\r\n\r\nshort')];
      peer.sendFin = true;
    } else if (path === '/size-max') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\nContent-Length: \t00004294967295\t\r\n\r\n')];
    } else if (path === '/size-zero' || path === '/empty') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\nContent-Length: 000\r\n\r\n')];
    } else if (path === '/size-unknown') {
      peer.response = [Buffer.from('HTTP/1.0 200 OK\r\n\r\n')];
    } else if (path === '/informational' || path === '/size-informational') {
      const body = 'received\r\n';
      peer.response = [
        Buffer.from('HTTP/1.1 103 Early Hints\r\nLink: </style.css>; rel=preload\r\n\r'),
        Buffer.from('\nHTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: ' +
          body.length + '\r\n\r\n' + (method === 'GET' ? body : '')),
      ];
    } else if (path === '/no-content') {
      peer.response = [Buffer.from('HTTP/1.1 204 No Content\r\nETag: "empty"\r\n\r\n')];
    } else if (path === '/bad-status') {
      peer.response = [Buffer.from('HTTP/1.1 20X Invalid\r\n\r\n')];
    } else {
      assert.equal(path, '/missing');
      peer.response = [Buffer.from('HTTP/1.0 404 File not found\r\n\r\nmissing')];
      peer.sendFin = true;
    }
  }
  if (flags & 1) {
    if (sequence === peer.guestSequence) peer.guestSequence++;
    tcp(peer, peer.sentFin ? 16 : 17);
    peer.sentFin = true;
    peer.finished = true;
    return;
  }
  if (peer.response?.length && acknowledgement === peer.sequence &&
      peer.response[0].length <= segment.readUInt16BE(14)) {
    const chunk = peer.response.shift();
    peer.sentFin = Boolean(peer.sendFin && !peer.response.length);
    tcp(peer, peer.sentFin ? 25 : 24, chunk);
  } else if (payload.length) tcp(peer, 16);
}

function readOutboundPeer(segment, port) {
  const from = segment.readUInt16BE(0);
  const sequence = segment.readUInt32BE(4);
  const flags = segment[13];
  const tuple = `${port}:${from}`;
  if (flags === 2) {
    const existing = outboundConnections.get(tuple);
    if (existing) {
      if (existing.window === undefined) tcp({ ...existing, sequence: existing.sequence - 1 }, 18);
      return;
    }
    const peer = newClient(port, from);
    peer.guestSequence = sequence + 1;
    outboundConnections.set(tuple, peer);
    outboundPeers.set(port, peer);
    tcp(peer, 18);
    return;
  }
  const peer = outboundConnections.get(tuple);
  if (!peer) return;
  peer.acknowledged = segment.readUInt32BE(8);
  peer.window = segment.readUInt16BE(14);
  const payload = segment.subarray((segment[12] >> 4) * 4);
  if (payload.length || (flags & 1)) {
    if (sequence === peer.guestSequence) {
      peer.terminal += payload.toString('latin1');
      peer.guestSequence += payload.length + Number(Boolean(flags & 1));
      if (flags & 1) peer.finished = true;
    }
    tcp(peer, peer.finished && !peer.sentFin ? 17 : 16);
    if (peer.finished) peer.sentFin = true;
  }
}

function readNcPeer(segment) {
  const from = segment.readUInt16BE(0);
  const sequence = segment.readUInt32BE(4);
  const acknowledgement = segment.readUInt32BE(8);
  const flags = segment[13];
  if (flags === 2) {
    const peer = newClient(ncPort, from);
    peer.guestSequence = sequence + 1;
    peer.input = [];
    peer.binary = ncSessions.size === 0;
    peer.halfClosed = ncSessions.size === 2;
    peer.idle = ncSessions.size === 3;
    peer.receiveWindow = peer.binary ? 0 : 2048;
    ncSessions.set(from, peer);
    tcp(peer, 18);
    return;
  }
  const peer = ncSessions.get(from);
  const payload = segment.subarray((segment[12] >> 4) * 4);
  if ((payload.length || flags & 1) && sequence === peer.guestSequence) {
    peer.input.push(Buffer.from(payload));
    peer.guestSequence += payload.length + Number(Boolean(flags & 1));
    if ((flags & 1) && !peer.halfClosed && !peer.idle) {
      const input = Buffer.concat(peer.input);
      const reply = peer.binary ? input : Buffer.concat([Buffer.from('peer: '), input, Buffer.from('\r\n')]);
      peer.reply = [];
      for (let i = 0; i < reply.length; i += 512) peer.reply.push(reply.subarray(i, i + 512));
    }
  }
  if (acknowledgement === peer.sequence) {
    if (!peer.greeted) {
      peer.greeted = true;
      if (!peer.idle) {
        const greeting = peer.halfClosed ? Buffer.from('nc peer finished sending\r\n') :
          peer.binary ? ncGreeting : Buffer.from('nc peer ready\r\n');
        peer.sentFinal = peer.halfClosed;
        tcp(peer, peer.sentFinal ? 25 : 24, greeting);
        return;
      }
    }
    if (peer.receiveWindow === 0) {
      peer.receiveWindow = 2048;
      tcp(peer, 16);
      return;
    }
    if (peer.reply && !peer.sentFinal) {
      const chunk = peer.reply[0];
      if (!chunk || chunk.length <= segment.readUInt16BE(14)) {
        peer.reply.shift();
        peer.sentFinal = peer.reply.length === 0;
        tcp(peer, peer.sentFinal ? 25 : 24, chunk);
        return;
      }
    } else if (peer.sentFinal) peer.finished = true;
  }
  if (payload.length || flags & 1) tcp(peer, 16);
}

function readTelnetPeer(segment) {
  const from = segment.readUInt16BE(0);
  const sequence = segment.readUInt32BE(4);
  const acknowledgement = segment.readUInt32BE(8);
  const flags = segment[13];
  if (flags === 2) {
    telnetPeer = newClient(telnetPeerPort, from);
    telnetPeer.guestSequence = sequence + 1;
    telnetPeer.input = [];
    telnetPeer.frames = [
      Buffer.from([255]),
      Buffer.from([251, 1, 255, 251]),
      Buffer.from([3, 255, 253, 3, 255, 251, 42, 255, 250, 42, 7, 255]),
      Buffer.from([240, 255, 253, 24, 255, 250, 24, 1, 7, 255, 240, 255, 250]),
      Buffer.from([24, 1, 255]),
      Buffer.from([240, 255, 253, 31, 255, 253, 31]),
      Buffer.from('peer ready\r\nstatus\r\0prompt: '),
    ];
    tcp(telnetPeer, 18);
    return;
  }
  const peer = telnetPeer;
  assert.equal(from, peer.serverPort);
  const payload = segment.subarray((segment[12] >> 4) * 4);
  if ((payload.length || flags & 1) && sequence === peer.guestSequence) {
    peer.input.push(Buffer.from(payload));
    peer.guestSequence += payload.length + Number(Boolean(flags & 1));
    if (flags & 1) {
      peer.finished = true;
      tcp(peer, 17);
      return;
    }
  }
  if (peer.frames.length && acknowledgement === peer.sequence) {
    tcp(peer, 24, peer.frames.shift());
  } else if (payload.length || flags & 1) tcp(peer, 16);
}

function readDhcpQuery(frame, udp) {
  assert.equal(udp.readUInt16BE(0), 68);
  assert.equal(udp.readUInt16BE(4), udp.length);
  const query = udp.subarray(8);
  assert.deepEqual(query.subarray(236, 242), Buffer.from([99, 130, 83, 99, 53, 1]));
  if (testDhcpLease) return readLeaseQuery(frame, query);
  assert.deepEqual(frame.subarray(26, 34), Buffer.from([0, 0, 0, 0, 255, 255, 255, 255]));
  const kind = query[242];
  assert.equal(kind, dhcpMessages % 2 === 0 ? 1 : 3);
  dhcpMessages++;
  const offer = Buffer.from([10, 0, testNetmask ? 3 : 2, 25]);
  if (kind === 3) assert.ok(query.subarray(243).includes(Buffer.from([50, 4, ...offer, 54, 4, ...clientIp])));
  const mask = testNetmask ? (kind === 1 ? [255, 255, 0, 0] : null) : undefined;
  dhcpReply(query, kind === 1 ? 2 : 5, offer, { mask });
}

const secondDhcpServer = Buffer.from([10, 0, 2, 4]);
const oldLeaseAddress = Buffer.from([10, 0, 2, 25]);
const newLeaseAddress = Buffer.from([10, 0, 2, 26]);
const dhcpBroadcast = Buffer.alloc(4, 255);
const dhcpUnconfigured = Buffer.alloc(4);
const dhcpLeaseSteps = [
  { kind: 1, reply: 2 },
  { kind: 3, selecting: true, reply: 5, timers: [10, 2, 4] },
  { kind: 3, renew: clientIp, reply: 5, timers: [6, 1, 3] },
  { kind: 3, renew: clientIp },
  { kind: 3, renew: dhcpBroadcast, server: secondDhcpServer, reply: 5, timers: [6, 1, 3] },
  { kind: 3, renew: secondDhcpServer },
  { kind: 3, renew: dhcpBroadcast },
  { kind: 1, address: newLeaseAddress, reply: 2 },
  { kind: 3, address: newLeaseAddress, selecting: true, reply: 5, timers: [0xffffffff, 0, 0] },
];

function readLeaseQuery(frame, query) {
  const step = dhcpLeaseSteps[dhcpMessages];
  assert.ok(step, 'unexpected DHCP request after an infinite lease');
  const address = step.address ?? oldLeaseAddress;
  assert.equal(query[242], step.kind);
  assert.deepEqual(query.subarray(12, 16), step.renew ? address : dhcpUnconfigured);
  assert.deepEqual(frame.subarray(26, 30), step.renew ? address : dhcpUnconfigured);
  assert.deepEqual(frame.subarray(30, 34), step.renew ?? dhcpBroadcast);
  assert.equal(query.readUInt16BE(10), step.renew ? 0 : 0x8000);
  const unicast = step.renew && !step.renew.equals(dhcpBroadcast);
  assert.deepEqual(frame.subarray(0, 6), unicast ? clientMac : Buffer.alloc(6, 255));
  const options = step.selecting
    ? [50, 4, ...address, 54, 4, ...clientIp, 55, 3, 1, 3, 6, 255]
    : [55, 3, 1, 3, 6, 255];
  assert.deepEqual(query.subarray(243, 243 + options.length), Buffer.from(options));
  if (dhcpMessages === 7 && !dhcpRecoveryReady) {
    dhcpRecoverySeen = true;
    return;
  }
  dhcpMessages++;
  if (!step.reply) return;
  dhcpReply(query, step.reply, address, {
    server: step.server, timers: step.timers, destination: unicast ? address : undefined,
    hardware: unicast ? frame.subarray(6, 12) : undefined,
  });
}

function dhcpReply(query, message, address, { server = clientIp, timers, destination = dhcpBroadcast,
  hardware = Buffer.alloc(6, 255), mask = [255, 255, 255, 0] } = {}) {
  const reply = Buffer.alloc(300);
  reply.set([2, 1, 6, 0]);
  query.copy(reply, 4, 4, 12);
  address.copy(reply, 16);
  query.copy(reply, 28, 28, 34);
  const options = [99, 130, 83, 99, 53, 1, message, 54, 4, ...server];
  if (mask) options.push(1, 4, ...mask);
  const dns = testTraceroute || useNativeDns ? resolverIp : clientIp;
  options.push(3, 4, ...clientIp, 6, 4, ...dns);
  if (timers) {
    for (const [index, code] of [51, 58, 59].entries()) {
      const seconds = Buffer.alloc(4);
      seconds.writeUInt32BE(timers[index]);
      options.push(code, 4, ...seconds);
    }
  }
  reply.set([...options, 255], 236);
  const ip = Buffer.alloc(20);
  ip[0] = 0x45;
  ip.writeUInt16BE(28 + reply.length, 2);
  ip.set([64, 17], 8);
  server.copy(ip, 12);
  destination.copy(ip, 16);
  ip.writeUInt16BE(checksum(ip), 10);
  const header = Buffer.alloc(8);
  header.writeUInt16BE(67);
  header.writeUInt16BE(68, 2);
  header.writeUInt16BE(8 + reply.length, 4);
  sendFrame(hardware, 0x0800, Buffer.concat([ip, header, reply]));
}

function dnsPointer(offset) {
  return Buffer.from([0xc0 | (offset >> 8), offset & 255]);
}

function dnsRecord(owner, type, data) {
  return Buffer.concat([owner, Buffer.from([0, type, 0, 1, 0, 0, 0, 50, 0, data.length]), data]);
}

function readDnsQuery(frame, udp) {
  assert.equal(udp.readUInt16BE(0), 53000);
  assert.equal(udp.readUInt16BE(4), udp.length);
  const query = udp.subarray(8);
  assert.equal(query.readUInt16BE(2), 0x0100);
  const wanted = Buffer.from([4, ...Buffer.from('host'), 4, ...Buffer.from('test'), 0, 0, 1, 0, 1]);
  const isKnown = query.subarray(12).equals(wanted);
  let nativeName;
  if (useNativeDns) {
    for (const label of ['archive', 'mirror', 'loop', 'missing', 'waiting', 'files']) {
      const wireName = Buffer.from([label.length, ...Buffer.from(label), 4, ...Buffer.from('test'), 0, 0, 1, 0, 1]);
      if (query.subarray(12).equals(wireName)) nativeName = label + '.test';
    }
  }
  if (testFinger) {
    for (const name of ['whois.iana.org', 'whois.arin.net', 'whois.apnic.net', 'whois.ripe.net']) {
      const labels = name.split('.').map(label => Buffer.from([label.length, ...Buffer.from(label)]));
      const wireName = Buffer.concat([...labels, Buffer.from([0, 0, 1, 0, 1])]);
      if (query.subarray(12).equals(wireName)) nativeName = name;
    }
  }
  if (nativeName) {
    assert.deepEqual(frame.subarray(30, 34), resolverIp);
    nativeDnsNames.push(nativeName);
    if (nativeName === 'waiting.test') return;
  } else if (isKnown) {
    assert.deepEqual(frame.subarray(30, 34), clientIp);
    if (++dnsQueries === 1) return;
  } else {
    assert.deepEqual(frame.subarray(30, 34), Buffer.from([192, 0, 2, 53]));
  }

  const question = dnsPointer(12);
  const answers = [];
  if (nativeName === 'archive.test') {
    const testSuffix = dnsPointer(20);
    const mirror = Buffer.concat([Buffer.from([6, ...Buffer.from('Mirror')]), testSuffix]);
    if (testFtpGet) {
      answers.push(dnsRecord(question, 5, mirror));
    } else {
      const edge = Buffer.concat([Buffer.from([4, ...Buffer.from('edge')]), testSuffix]);
      const address = dnsRecord(edge, 1, clientIp);
      const canonical = dnsRecord(mirror, 5, dnsPointer(query.length));
      const alias = dnsRecord(question, 5, dnsPointer(query.length + address.length));
      answers.push(address, canonical, alias);
    }
  } else if (nativeName === 'mirror.test' || nativeName?.startsWith('whois.')) {
    answers.push(dnsRecord(question, 1, clientIp));
  } else if (nativeName === 'files.test') {
    answers.push(dnsRecord(question, 1, Buffer.from([192, 0, 2, 81])));
  } else if (nativeName === 'loop.test') {
    answers.push(dnsRecord(question, 5, question));
  } else if (isKnown) {
    const other = Buffer.from([5, ...Buffer.from('other'), 4, ...Buffer.from('test'), 0]);
    answers.push(dnsRecord(other, 1, Buffer.from([192, 0, 2, 55])));
    answers.push(dnsRecord(question, 1, Buffer.from([192, 0, 2, 60])));
  }
  const reply = Buffer.from(query);
  reply.writeUInt16BE(answers.length ? 0x8180 : 0x8183, 2);
  reply.writeUInt16BE(answers.length, 6);
  const body = Buffer.concat([reply, ...answers]);
  const ip = Buffer.alloc(20);
  ip[0] = 0x45;
  ip.writeUInt16BE(28 + body.length, 2);
  ip.set([64, 17], 8);
  frame.copy(ip, 12, 30, 34);
  guestIp.copy(ip, 16);
  ip.writeUInt16BE(checksum(ip), 10);
  const header = Buffer.alloc(8);
  header.writeUInt16BE(53);
  header.writeUInt16BE(53000, 2);
  header.writeUInt16BE(8 + body.length, 4);
  const pseudoHeader = Buffer.concat([ip.subarray(12), Buffer.from([0, 17, 0, 8 + body.length])]);
  header.writeUInt16BE(checksum(pseudoHeader, header, body) || 0xffff, 6);
  sendFrame(guestMac, 0x0800, Buffer.concat([ip, header, body]));
}

wire.on('data', (chunk) => {
  try {
    frames = Buffer.concat([frames, chunk]);
    while (frames.length >= 4 && frames.length >= 4 + frames.readUInt32BE()) {
      const length = frames.readUInt32BE();
      readFrame(frames.subarray(4, 4 + length));
      frames = frames.subarray(4 + length);
    }
  } catch (error) {
    failure ??= error;
  }
});

async function waitFor(description, predicate, timeout = 4000) {
  const deadline = Date.now() + timeout;
  while (!predicate()) {
    if (failure) throw new Error(`Waiting for ${description}: ${failure.message}`, { cause: failure });
    if (qemu.exitCode !== null || qemu.signalCode !== null || Date.now() > deadline) {
      const sessions = [...clients.values()]
        .filter((client) => client.serverPort === 23)
        .map((client) => [client.port, client.terminal.slice(-600)]);
      const outcome = qemu.signalCode || qemu.exitCode;
      const reason = outcome === null ? 'Timed out' : `QEMU stopped (${outcome})`;
      throw new Error(`${reason} waiting for ${description}\nConsole: ${serial.slice(-1500)}\nTelnet: ${JSON.stringify(sessions)}`);
    }
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
}

async function command(line, expected, client = guest, timeout = 4000) {
  client.terminal = '';
  tcp(client, 24, Buffer.from(`${line}\r\n`));
  await waitFor(line, () => client.terminal.includes(expected) && client.terminal.endsWith('at286% '), timeout);
  return client.terminal;
}

async function checkArithmetic() {
  const game = '/spool/telnet-arithmetic';
  await command('srcmount', 'Mounted read-only /usr/src overlay', games);
  await command('cc -o ' + game + ' /usr/src/ports/games/arithmetic.c', 'cc: wrote ' + game, games);
  await command('whatis arithmetic', 'arithmetic(6) - practice mental arithmetic', games);
  await command('man 6 arithmetic | head -n 1', 'ARITHMETIC(6)  286BSD Games', games);
  await command(game + ' -r 182', 'usage: arithmetic', games);
  const question = /(?:^|\r\n)(\d+) ([+x/-]) (\d+) = $/;
  for (const operation of ['+', '-', 'x', '/']) {
    games.terminal = '';
    tcp(games, 24, Buffer.from(game + ' -o ' + operation + ' -r 10\r\n'));
    await waitFor('arithmetic question', () => question.test(games.terminal));
    const [, lhs, operator, rhs] = games.terminal.match(question);
    assert.equal(operator, operation);
    const left = Number(lhs);
    const right = Number(rhs);
    const answer = { '+': left + right, '-': left - right, x: left * right, '/': left / right }[operation];
    assert.ok(Number.isInteger(answer) && answer >= 0 && answer <= 100);
    games.terminal = '';
    tcp(games, 24, Buffer.from('32768\r\n'));
    await waitFor('arithmetic invalid answer', () => games.terminal.includes('Enter a number or q.') && question.test(games.terminal));
    games.terminal = '';
    tcp(games, 24, Buffer.from('999\r\n'));
    await waitFor('arithmetic wrong answer', () => games.terminal.includes('Try again.') && question.test(games.terminal));
    games.terminal = '';
    tcp(games, 24, Buffer.from(answer + '\r\n'));
    await waitFor('arithmetic next question', () => question.test(games.terminal));
    await command('q', '1 correct, 1 wrong', games);
  }
  await command('rm ' + game, 'at286% ', games);
  console.log('Passed: the games account builds arithmetic and plays all four operations over Telnet.');
}

async function checkHangman() {
  const game = '/spool/telnet-hangman';
  const words = '/spool/telnet-words';
  await command('cc -o ' + game + ' /usr/src/ports/games/hangman.c', 'cc: wrote ' + game, games);
  await command('whatis hangman', 'hangman(6) - guess a word one letter at a time', games);
  await command('write ' + words + ' KERNEL', 'at286% ', games);
  await command('append ' + words + ' too short', 'at286% ', games);
  await command('append ' + words + ' abc', 'at286% ', games);
  const guesses = [
    [game + ' -d ' + words, 'Word: ------   Misses: 0/6'],
    ['kk', 'Enter one letter.'], ['x', 'Misses: 1/6'], ['X', 'Already tried.'],
    ['K', 'Word: k-----'], ['e', 'Word: ke--e-'], ['r', 'Word: ker-e-'], ['n', 'Word: kerne-'],
  ];
  for (const [input, expected] of guesses) {
    games.terminal = '';
    tcp(games, 24, Buffer.from(input + '\r\n'));
    await waitFor('hangman ' + expected, () => games.terminal.includes(expected) && games.terminal.endsWith('Guess: '));
  }
  await command('l', 'You guessed kernel.', games);
  await command('rm ' + game + ' ' + words, 'at286% ', games);
  console.log('Passed: the games account builds hangman, filters its word list, and plays over Telnet.');
}

async function checkTailFollow() {
  await command('logger follow-older', 'at286% ', operator);
  await command('logger follow-initial', 'at286% ', operator);
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('tail -n 1 -f /var/log/messages\r\n'));
  await waitFor('tail initial log entry', () => guest.terminal.includes(': follow-initial\r\n'));
  assert.ok(!guest.terminal.includes('follow-older'));
  assert.ok(!guest.terminal.endsWith('at286% '));
  await command('logger follow-live', 'at286% ', operator);
  await waitFor('tail new log entry', () => guest.terminal.includes(': follow-live\r\n'));
  assert.equal(guest.terminal.split(': follow-initial\r\n').length, 2);
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('tail log exit', () => guest.terminal.endsWith('at286% '));

  await command('write /spool/follow.txt first-line', 'at286% ', operator);
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('tail -f -n 1 "/spool/follow.txt"\r\n'));
  await waitFor('tail initial spool line', () => guest.terminal.includes('\r\nfirst-line\r\n'));
  await command('append /spool/follow.txt appended-line', 'at286% ', operator);
  await waitFor('tail spool append', () => guest.terminal.includes('\r\nappended-line\r\n'));
  assert.equal(guest.terminal.split('first-line\r\n').length, 2);
  await command('write /spool/follow-new.txt replacement', 'at286% ', operator);
  await command('mv /spool/follow-new.txt /spool/follow.txt', 'at286% ', operator);
  await command('echo $?', '\r\n0\r\n', operator);
  await waitFor('tail spool replacement', () => guest.terminal.includes('\r\nreplacement\r\n'));
  tcp(guest, 24, Buffer.from([3]));
  await waitFor('tail spool exit', () => guest.terminal.endsWith('at286% '));
  await command('rm /spool/follow.txt', 'at286% ', operator);
  await command('tail -f /var/log/messages | cat', 'usage: tail -f', guest);

  await command('tail -f /usr/follow-late.txt', 'No such file', guest);
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('tail -n 0 -F /usr/follow-late.txt\r\n'));
  await waitFor('tail waiting for a pathname', () => guest.terminal.includes('follow-late.txt\r\n'));
  await command('test ! -e /usr/follow-late.txt', 'at286% ', operator);
  assert.ok(!guest.terminal.includes('No such file') && !guest.terminal.endsWith('at286% '));
  await command('write /usr/follow-late.txt created-after-tail', 'at286% ', operator);
  await waitFor('tail new pathname', () => guest.terminal.includes('\r\ncreated-after-tail\r\n'));
  tcp(guest, 24, Buffer.from([3]));
  await waitFor('tail retry exit', () => guest.terminal.endsWith('at286% '));
  await command('rm /usr/follow-late.txt', 'at286% ', operator);
  await command('tail -F /mnt/dos/absent.txt', 'No such file', guest);
  console.log('Passed: tail follows local log entries, CF appends and replacements, and waits for a new CF file with -F.');
}

async function checkPagerBack() {
  for (let line = 1; line <= 18; line++) {
    await command((line === 1 ? 'write' : 'append') + ' /spool/pages page-line-' +
      String(line).padStart(2, '0') + ' ' + 'x'.repeat(85), 'at286% ');
  }
  async function page(keys, first, last) {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from(keys));
    await waitFor('pager lines ' + first + ' through ' + last, () =>
      guest.terminal.includes('--More-- (space, Enter, b, q)'));
    const output = guest.terminal.replaceAll('\r\x1b[K', '\r\n');
    const lines = [...output.matchAll(/(?:^|\r\n)page-line-(\d+) /g)].map((match) => Number(match[1]));
    assert.deepEqual(lines, Array.from({ length: last - first + 1 }, (_, i) => first + i));
  }
  await page('more /spool/pages\r\n', 1, 3);
  await page(' ', 4, 6);
  await page('b', 1, 3);
  await page(' ', 4, 6);
  await page(' ', 7, 9);
  await page(' ', 10, 12);
  await page('b', 7, 9);
  await page('\r\n', 10, 10);
  await page('b', 5, 7);
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('disk pager quit', () => guest.terminal.endsWith('at286% '));
  await command('more < /spool/pages | wc -l', '\r\n18\r\n');
  async function lessPage(keys, first, last, end = false) {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from(keys));
    await waitFor('less lines ' + first + ' through ' + last, () => end
      ? guest.terminal.includes('(END)') : guest.terminal.endsWith(':'));
    const lines = [...guest.terminal.matchAll(/page-line-(\d+) /g)].map((match) => Number(match[1]));
    assert.deepEqual(lines, Array.from({ length: last - first + 1 }, (_, i) => first + i));
  }
  await lessPage('less -F /spool/pages\r\n', 1, 3);
  await lessPage('d', 4, 4);
  await lessPage('d', 5, 5);
  await lessPage('u', 2, 4);
  await lessPage('j', 5, 5);
  await lessPage('k', 2, 4);
  await lessPage('\x04', 5, 5);
  await lessPage('\x15', 2, 4);
  await lessPage('g', 1, 3);
  await lessPage('\x1b[6~', 4, 6);
  await lessPage('\x1b[5~', 1, 3);
  for (const first of [4, 7, 10, 13, 16]) {
    await lessPage(' ', first, first + 2, first === 16);
  }
  await lessPage('b', 13, 15);
  await lessPage('g', 1, 3);
  await lessPage('G', 16, 18, true);
  await lessPage('\x1b[H', 1, 3);
  await lessPage('\x1b[F', 16, 18, true);
  await lessPage('g', 1, 3);
  await lessPage('/line-06 x\r\n', 6, 8);
  await lessPage('/missing phrase\r\n', 6, 8);
  assert.ok(guest.terminal.includes('Pattern not found'), guest.terminal);
  await lessPage('g', 1, 3);
  await lessPage('/line-1\r\n', 10, 12);
  await lessPage('n', 11, 13);
  await lessPage('/\r\n', 14, 16);
  await lessPage('n', 15, 17);
  await lessPage('n', 16, 18, true);
  await lessPage('n', 17, 18, true);
  await lessPage('n', 18, 18, true);
  await lessPage('n', 18, 18, true);
  assert.ok(guest.terminal.includes('Pattern not found'), guest.terminal);
  await lessPage('?line-1\r\n', 17, 18, true);
  await lessPage('n', 16, 18, true);
  await lessPage('N', 17, 18, true);
  await lessPage('g', 1, 3);
  await lessPage('n', 1, 3);
  assert.ok(guest.terminal.includes('Pattern not found'), guest.terminal);
  await lessPage('N', 10, 12);
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('less quit', () => guest.terminal.endsWith('at286% '));
  await command('less /spool/pages | wc -l', '\r\n18\r\n');
  await command('write /tmp/less-short fits on part of one screen', 'at286% ');
  const shortOutput = await command('less -F /tmp/less-short', '\r\nfits on part of one screen\r\n');
  assert.doesNotMatch(shortOutput, /\(END\)/);
  await command('cp /tmp/less-short /spool/less-short', 'at286% ');
  await command('append /spool/less-short second line', 'at286% ');
  await command('append /spool/less-short third line', 'at286% ');
  const fullOutput = await command('less -F -N /spool/less-short', 'third line\r\n');
  assert.doesNotMatch(fullOutput, /\(END\)/);
  await command('rm /spool/less-short', 'at286% ');
  tcp(guest, 24, Buffer.from('less /tmp/less-short\r\n'));
  await waitFor('less on a short file', () => guest.terminal.includes('fits on part of one screen\r\n') &&
    guest.terminal.includes('(END)'));
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('less quit on a short file', () => guest.terminal.endsWith('at286% '));
  await command('rm /tmp/less-short', 'at286% ');
  console.log('Passed: less seeks pages, repeats searches in both directions, and streams CF input into pipes.');
  await command('rm /spool/pages', 'at286% ');
  await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
  for (const [keys, fragment] of [
    ['more /usr/src/sys/kern/kernel.asm\r\n', 'cpu 286'],
    [' ', 'include "abi.inc"'],
    ['b', 'cpu 286'],
  ]) {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from(keys));
    await waitFor('source pager ' + fragment, () =>
      guest.terminal.includes(fragment) && guest.terminal.includes('--More--'));
  }
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('source pager quit', () => guest.terminal.endsWith('at286% '));
  console.log('Passed: more backs up across CF sectors and mounted source, advances by pages or lines, and streams noninteractive input.');
}

async function login(client, name, hostname = 'at286') {
  tcp(client, 2);
  await waitFor('Telnet login', () => client.terminal.includes('login: '));
  assert.ok(client.terminal.includes('\xff\xfb\x01\xff\xfb\x03'));
  assert.ok(client.terminal.includes('\xff\xfd\x1f\xff\xfd\x18'));
  tcp(client, 24, Buffer.from([255, 253, 1, 255, 253, 3, 255, 251, 31, 255, 251, 24, 255, 251, 99]));
  await waitFor('Telnet negotiation', () => client.terminal.includes('\xff\xfe\x63') &&
    client.terminal.includes('\xff\xfa\x18\x01\xff\xf0'));
  if (client === guest) {
    tcp(client, 24, Buffer.from([255, 250, 31, 0, 111, 0, 31, 255, 240]));
    tcp(client, 24, Buffer.from([255, 250, 24, 0, ...Buffer.from('xterm-256color'), 255, 240]));
  }
  const banner = await command(name, 'Welcome to 286BSD/i286', client);
  if (splitShell) {
    assert.ok(banner.includes(name + '@' + hostname + '\r\n'), banner);
    assert.match(banner, /Memory: +\d+ KiB\r\n/);
    assert.match(banner, /Terminal: \/dev\/ttyp\d/);
  }
}

async function ftpCommand(client, line, expected) {
  client.terminal = '';
  tcp(client, 24, Buffer.from(`${line}\r\n`));
  await waitFor(line, () => client.terminal.includes(expected));
}

async function ftpDownload(client, dataPort, remote, extended = true, restart) {
  await ftpCommand(client, extended ? 'EPSV' : 'PASV', extended ? '|||2120|' : ',8,72)');
  const data = newClient(dataPort, 2120);
  tcp(data, 2);
  await waitFor('FTP data handshake', () => data.guestSequence !== undefined);
  if (restart !== undefined) await ftpCommand(client, 'REST ' + restart, '350 Restart position saved');
  await ftpCommand(client, remote, '150 Opening');
  await waitFor('FTP transfer completion', () => data.finished && client.terminal.includes('226 Transfer complete'), 15000);
  return Buffer.from(data.terminal, 'latin1');
}

async function ftpUpload(client, dataPort, remote, data, expected, beforeClose) {
  await ftpCommand(client, 'EPSV', '|||2120|');
  const peer = newClient(dataPort, 2120);
  tcp(peer, 2);
  await waitFor('FTP upload handshake', () => peer.guestSequence !== undefined);
  await ftpCommand(client, 'STOR ' + remote, '150 Opening');
  if (data.length <= 512 && !beforeClose) {
    tcp(peer, 25, data);
  } else {
    for (let offset = 0; offset < data.length && !peer.finished; offset += 512) {
      tcp(peer, 24, data.subarray(offset, offset + 512));
      await waitFor('FTP upload data to be acknowledged', () => peer.finished ||
        peer.acknowledged === peer.sequence && peer.window === 512);
    }
    if (!peer.finished) {
      const reset = await beforeClose?.();
      tcp(peer, reset ? 20 : 17);
      if (reset) {
        await waitFor('FTP upload abort', () => client.terminal.includes(expected));
        return;
      }
    }
  }
  await waitFor('FTP upload completion', () => peer.finished && client.terminal.includes(expected));
}

async function httpExchange(port, chunks, { halfClose = false, afterHeader } = {}) {
  const client = newClient(port, 80);
  client.pauseOnData = Boolean(afterHeader);
  tcp(client, 2);
  await waitFor('HTTP handshake', () => client.guestSequence !== undefined);
  for (const [index, chunk] of chunks.entries()) {
    tcp(client, halfClose && index === chunks.length - 1 ? 25 : 24, Buffer.from(chunk));
    await waitFor('HTTP request acknowledgement', () => client.acknowledged === client.sequence || client.finished);
    if (client.finished) break;
  }
  if (afterHeader) {
    await waitFor('paused HTTP response', () => client.terminal.length > 0);
    await afterHeader();
    client.pauseOnData = false;
    client.receiveWindow = 2048;
    tcp(client, 16);
  }
  await waitFor('HTTP response', () => client.finished, 15000);
  return Buffer.from(client.terminal, 'latin1');
}

async function consoleCommand(line, expected) {
  const start = serial.length;
  qemu.stdin.write(line + '\r');
  await waitFor(line, () => serial.slice(start).includes(expected) && serial.endsWith('at286% '));
  return serial.slice(start);
}

async function testPersistence(mode) {
  const generation = mode === 'write' ? '0' : mode === 'fallback' ? '1' : '2';
  if (cfDisk && mode === 'read') {
    const status = await consoleCommand('diskctl mount', 'Disk generation ');
    assert.ok(Number(status.match(/Disk generation (\d+)/)[1]) >= 2);
  } else {
    await consoleCommand('diskctl mount', 'Disk generation ' + generation);
  }
  if (mode === 'write') {
    await command('write /tmp/persist.txt first snapshot', 'at286% ');
    await command('write boot-home first home snapshot', 'at286% ');
    await command('sync', 'Disk generation 1');
    await command('append /tmp/persist.txt second snapshot', 'at286% ', operator);
    await command('append boot-home second home snapshot', 'at286% ');
    await command('srcmount', 'Mounted read-only /usr/src overlay', operator);
    await command('cc /usr/src/freebsd-2.2.8/bin/sync/sync.c', 'bytes of 80286 code', operator);
    await command('./a.out', '\r\nat286% ', operator);
    await command('echo $?', '\r\n0\r\n', operator);
    await consoleCommand('diskctl', 'Disk generation 2');
  }
  const text = await command('cat /tmp/persist.txt', 'first snapshot');
  assert.equal(text.includes('second snapshot'), mode !== 'fallback');
  if (mode === 'legacy') {
    await command('cat boot-home', 'No such file');
  } else {
    const home = await command('cat boot-home', 'first home snapshot');
    assert.equal(home.includes('second home snapshot'), mode !== 'fallback');
    await command('cat /home/guest/boot-home', 'No such file', operator);
  }
  console.log('Passed: disk snapshot ' + mode);
}

function sendUdp(payload, destination, port = 32269, source = clientIp) {
  const ip = Buffer.alloc(20);
  const udp = Buffer.alloc(8);
  ip[0] = 0x45;
  ip.writeUInt16BE(28 + payload.length, 2);
  ip.set([64, 17], 8);
  source.copy(ip, 12);
  guestIp.copy(ip, 16);
  ip.writeUInt16BE(checksum(ip), 10);
  udp.writeUInt16BE(port, 0);
  udp.writeUInt16BE(destination, 2);
  udp.writeUInt16BE(8 + payload.length, 4);
  const length = 8 + payload.length;
  const pseudo = Buffer.concat([source, guestIp, Buffer.from([0, 17, length >> 8, length & 255])]);
  udp.writeUInt16BE(checksum(pseudo, udp, payload) || 0xffff, 6);
  sendFrame(guestMac, 0x0800, Buffer.concat([ip, udp, payload]));
}

function readTftpPut(frame, segment) {
  const pseudo = Buffer.from([0, 17, segment.length >> 8, segment.length & 255]);
  assert.equal(segment.readUInt16BE(4), segment.length);
  assert.equal(checksum(frame.subarray(26, 34), pseudo, segment), 0);
  const from = segment.readUInt16BE(0);
  const to = segment.readUInt16BE(2);
  const packet = segment.subarray(8);
  if (to === tftpPutPort) {
    assert.equal(packet.readUInt16BE(0), 2);
    const name = packet.subarray(2).toString('ascii');
    if (name === 'denied.bin\0octet\0') {
      sendUdp(Buffer.from('\0\x05\0\x02denied\0', 'ascii'), from, tftpPutData);
      return;
    }
    assert.equal(name, 'upload.bin\0octet\0');
    if (!tftpPutTransfers.has(from)) tftpPutTransfers.set(from, { blocks: [], retried: 0 });
    sendUdp(Buffer.of(0, 4, 0, 0), from, tftpPutData);
    return;
  }
  const transfer = tftpPutTransfers.get(from);
  assert.ok(transfer);
  assert.equal(packet.readUInt16BE(0), 3);
  const block = packet.readUInt16BE(2);
  const data = packet.subarray(4);
  const acknowledgement = Buffer.of(0, 4, packet[2], packet[3]);
  if (block === transfer.blocks.length + 1) {
    transfer.blocks.push(Buffer.from(data));
    if (block === 1) {
      sendUdp(acknowledgement, from, tftpPutData + 1);
      return;
    }
  } else {
    assert.equal(block, transfer.blocks.length);
    assert.deepEqual(data, transfer.blocks[block - 1]);
    transfer.retried++;
  }
  sendUdp(acknowledgement, from, tftpPutData);
}

function readTftp(segment) {
  assert.equal(segment.readUInt16BE(0), 1069);
  assert.equal(segment.readUInt16BE(2), 32269);
  assert.equal(segment.readUInt16BE(4), segment.length);
  assert.equal(segment.readUInt16BE(8), 3);
  const block = segment.readUInt16BE(10);
  const burden = segment.subarray(12);
  if (block === tftpNext) {
    tftpBytes.push(Buffer.from(burden));
    tftpNext++;
    if (block === 1) return; // force one timeout and retransmission
  } else {
    assert.equal(block, tftpNext - 1);
    assert.deepEqual(burden, tftpBytes[block - 1]);
    tftpRetried = true;
  }
  const ack = Buffer.alloc(4);
  ack.writeUInt16BE(4);
  ack.writeUInt16BE(block, 2);
  sendUdp(ack, 1069);
  if (burden.length < 512) tftpDone = true;
}

async function testTftp() {
  tftpBytes = [];
  tftpNext = 1;
  tftpDone = false;
  tftpRetried = false;
  sendUdp(Buffer.from('\0\x01286BSD.COM\0octet\0'), 69);
  await waitFor('TFTP transfer', () => tftpDone, 12000);
  assert.ok(tftpRetried);
  const payload = Buffer.concat(tftpBytes);
  if (process.env.BSD286_TEST_BUILD) assert.deepEqual(payload, readFileSync('build/286BSD.COM'));
  else assert.ok(payload.length > 20000 && payload[0] === 0xe9);
}

async function testFtp() {
  await command('write /tmp/wire.txt ftp serves the shared tree', 'at286% ');
  const control = newClient(32100, 21);
  tcp(control, 2);
  await waitFor('FTP greeting', () => control.terminal.includes('220 at286'));
  await ftpCommand(control, 'RETR /pub/README', '425');
  await ftpCommand(control, 'USER anonymous', '331');
  await ftpCommand(control, 'PASS test@example.invalid', '230');
  await ftpCommand(control, 'SYST', '215 UNIX');
  await ftpCommand(control, 'PWD', '257 "/"');
  await ftpCommand(control, 'CWD /tmp', '250');
  await ftpCommand(control, 'TYPE I', '200');
  assert.match((await ftpDownload(control, 32101, 'NLST', false)).toString(), /wire.txt/);
  if (splitShell) {
    const names = Array.from({ length: 12 }, (_, index) => `long-${index.toString().padStart(2, '0')}-${'x'.repeat(50)}`);
    await command('rm /tmp/wire.txt', 'at286% ');
    for (const name of names) await command('write /tmp/' + name + ' data', 'at286% ');
    const list = await ftpDownload(control, 32109, 'NLST', false);
    assert.equal(list.length, 720);
    assert.deepEqual(list.toString().trimEnd().split('\r\n').sort(), names);
    for (const name of names) await command('rm /tmp/' + name, 'at286% ');
    await command('write /tmp/wire.txt ftp serves the shared tree', 'at286% ');
  }
  assert.equal((await ftpDownload(control, 32102, 'RETR wire.txt')).toString(), 'ftp serves the shared tree\r\n');
  await ftpCommand(control, 'STOR wire.txt', '425');
  await ftpUpload(control, 32104, 'wire.txt', Buffer.alloc(512, 120), '552 Upload');
  await command('cat /tmp/wire.txt', 'ftp serves the shared tree');
  await ftpUpload(control, 32105, 'wire.txt', Buffer.from('FTP upload visible from Telnet\r\n'), '226 Transfer complete');
  await command('cat /tmp/wire.txt', '\r\nFTP upload visible from Telnet\r\n', games);
  await ftpUpload(control, 32106, 'wire.c', Buffer.from('int main(void) { return 77; }\n'), '226 Transfer complete');
  await command('cc -o wire /tmp/wire.c', 'cc: wrote wire');
  await command('./wire', 'at286% ');
  await command('echo $?', '\r\n77\r\n');
  await command('rm wire', 'at286% ');
  await command('rm /tmp/wire.c', 'at286% ');
  const script = Buffer.from('echo alpha > scratch\necho beta >> scratch\ncat < scratch | grep beta\n');
  await ftpUpload(control, 32107, 'wire.sh', script, '226 Transfer complete');
  await command('sh /tmp/wire.sh', '\r\nbeta\r\nat286% ');
  await command('cat scratch', '\r\nalpha\r\nbeta\r\n');
  await command('rm scratch', 'at286% ');
  await command('rm /tmp/wire.sh', 'at286% ');
  await checkEditorCapacity({ command, tcp, waitFor, guest, control, ftpUpload, ftpDownload });
  await ftpCommand(control, 'CWD /pub', '250');
  const clockSource = readFileSync('rootfs/usr/src/sys/i286/clock.s', 'ascii');
  const storedClock = cfDisk ? clockSource : clockSource.replace(/\r?\n/g, '\r\n');
  assert.deepEqual(await ftpDownload(control, 32108, 'RETR clock.s'), Buffer.from(storedClock));
  const payload = await ftpDownload(control, 32103, 'RETR 286BSD.COM');
  if (process.env.BSD286_TEST_BUILD) assert.deepEqual(payload, readFileSync('build/286BSD.COM'));
  else assert.ok(payload.length > 20000 && payload[0] === 0xe9);
  if (splitShell) await checkFtpCf({ command, consoleCommand, control, ftpCommand, ftpDownload, ftpUpload, httpExchange });
  await ftpCommand(control, 'QUIT', '221');
  await command('rm /tmp/wire.txt', 'at286% ');
}

async function checkDhcpLease() {
  assert.ok(cfBoot && splitShell, 'DHCP lease testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.includes('at286% '), 9000);
  const lines = [
    '#include <sys/socket.h>',
    '#include <poll.h>',
    'int main(int argc,char **argv){char a[16]; int p[3]; char data[16]; int fd;',
    'fd=socket(AF_INET,argc>1?SOCK_DGRAM:SOCK_STREAM,0);',
    'memset(a,0,16); a[0]=16; a[1]=AF_INET; a[2]=101; a[3]=144; a[4]=10; a[6]=2; a[7]=25;',
    'if(fd<3 || bind(fd,a,16)) return 1;',
    'if(argc>1){puts("leased UDP ready"); if(recvfrom(fd,data,16,0,0,0)!=-1 || close(fd)) return 4;',
    'puts("leased UDP expired"); return 0;}',
    'if(listen(fd,1)) return 1; p[0]=fd; p[1]=POLLIN;',
    'puts("leased listener ready"); if(accept(fd,0,0)!=-1) return 2;',
    'if(poll(p,1,0)!=1 || p[2]!=(POLLERR|POLLHUP) || close(fd)) return 3;',
    'puts("leased listener expired"); return 0;}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/leased.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/leased /spool/leased.c', 'cc: wrote /spool/leased');
  await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
  await consoleCommand('cc -o /spool/dhcp-syslogd /usr/src/ports/extra/syslogd.c', 'cc: wrote /spool/dhcp-syslogd');
  await consoleCommand('/spool/dhcp-syslogd &', 'started PID');
  await consoleCommand('netstat -an', 'udp   *.514');
  await consoleCommand('write /root/rc.conf ifconfig_ne0=DHCP', 'at286% ');
  await consoleCommand('sh /etc/rc.local', 'inet 10.0.2.25 netmask');
  await consoleCommand('rm /root/rc.conf', 'at286% ');
  oldLeaseAddress.copy(guestIp);
  arp();
  await waitFor('leased address ARP reply', () => guestMac);
  await login(guest, 'guest');
  const listenerStart = serial.length;
  qemu.stdin.write('/spool/leased &\r');
  await waitFor('listener bound to the leased address', () =>
    serial.slice(listenerStart).includes('leased listener ready\r\n'));
  const pid = serial.slice(listenerStart).match(/started PID (\d+)/)[1];
  const udpStart = serial.length;
  qemu.stdin.write('/spool/leased udp &\r');
  await waitFor('UDP receiver bound to the leased address', () =>
    serial.slice(udpStart).includes('leased UDP ready\r\n'));
  const udpPid = serial.slice(udpStart).match(/started PID (\d+)/)[1];
  await waitFor('unicast renewal', () => dhcpMessages >= 3);
  await command('echo still connected after renewal', '\r\nstill connected after renewal\r\n');
  await waitFor('broadcast rebind', () => dhcpMessages >= 5, 5500);
  await command('echo still connected after rebinding', '\r\nstill connected after rebinding\r\n');
  await waitFor('new discovery after lease expiration', () => dhcpRecoverySeen, 7500);
  await waitFor('native listener loses the expired address', () =>
    serial.slice(listenerStart).includes('leased listener expired\r\n'));
  await waitFor('native UDP receiver wakes when its address expires', () =>
    serial.slice(listenerStart).includes('leased UDP expired\r\n'));
  await consoleCommand('wait ' + pid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('wait ' + udpPid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('ifconfig ne0', 'inet 0.0.0.0 netmask');
  const sessions = await consoleCommand('who', 'root');
  assert.doesNotMatch(sessions, /guest\s/);
  dhcpRecoveryReady = true;
  await waitFor('new lease exchange', () => dhcpMessages === dhcpLeaseSteps.length);
  newLeaseAddress.copy(guestIp);
  guestMac = undefined;
  arp();
  await waitFor('replacement lease ARP reply', () => guestMac);
  await consoleCommand('ifconfig ne0', 'inet 10.0.2.26 netmask');
  sendUdp(Buffer.from('<13>after readdressing'), 514, 39000);
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('tail -n 1 /var/log/messages', '<13>after readdressing\r\n');
  await login(newClient(32003), 'guest');
  console.log('Passed: DHCP renewals preserve sessions, and expiry wakes TCP and UDP calls bound to the old address.');
}

async function checkNetmask() {
  assert.ok(cfBoot && splitShell, 'subnet mask testing needs the disk-loaded server');
  const rejected = 'ne0: check console access, address';
  await waitFor('local shell', () => serial.includes('at286% '), 9000);
  await consoleCommand('ifconfig -l', '\r\nlo0 ne0\r\n');
  await consoleCommand('ifconfig ne0 inet 10.5.3.9 netmask 255.255.0.0', 'inet 10.5.3.9 netmask');
  await consoleCommand('route -n get default', 'route: route not found');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('ifconfig ne0 inet 10.0.3.0 netmask 255.255.0.0', 'inet 10.0.3.0 netmask 0xffff0000');
  guestIp.set([10, 0, 3, 0]);
  arp();
  await waitFor('ARP for a valid host ending in zero', () => guestMac);
  await consoleCommand('netstat -rn', '10.0.0.0/16');
  await consoleCommand('route add default 10.0.2.2', 'at286% ');
  await consoleCommand('route add default 10.1.2.2', rejected);
  const arpRequests = subnetArp.length;
  await consoleCommand('route -n get default', 'route to: default\r\ndestination: default\r\n    gateway: 10.0.2.2\r\n   interface: ne0');
  await consoleCommand('route get 10.1.5.2', 'route to: 10.1.5.2\r\ndestination: default\r\n    gateway: 10.0.2.2');
  const direct = await consoleCommand('route get 10.0.5.2', 'destination: 10.0.0.0/16\r\n   interface: ne0');
  assert.doesNotMatch(direct, /gateway:/);
  await consoleCommand('route get 127.0.0.1', 'destination: 127.0.0.1\r\n   interface: lo0');
  assert.equal(subnetArp.length, arpRequests, 'route get unexpectedly sent an ARP request');
  console.log('Passed: route get reports direct, gateway, and loopback routes without generating traffic.');
  await consoleCommand('ping -c 1 10.0.5.2', '16 bytes from 10.0.5.2');
  assert.deepEqual(subnetArp.at(-1), subnetPeer);
  await consoleCommand('ping -c 1 10.1.5.2', '16 bytes from 10.1.5.2');
  assert.deepEqual(subnetArp.at(-1), clientIp);
  await consoleCommand('ifconfig ne0 inet 10.0.3.10 netmask 255.0.255.0', rejected);
  await consoleCommand('ifconfig ne0 inet 10.0.0.0 netmask 255.255.0.0', rejected);
  await consoleCommand('ifconfig ne0 inet 10.0.255.255 netmask 255.255.0.0', rejected);
  await consoleCommand('ifconfig ne0', 'inet 10.0.3.0 netmask 0xffff0000');
  await consoleCommand('ifconfig ne0 inet 10.0.2.15 netmask 255.255.255.192', 'inet 10.0.2.15 netmask 0xffffffc0');
  guestIp.set([10, 0, 2, 15]);
  await consoleCommand('netstat -rn', '10.0.2.0/26');
  await consoleCommand('ping -c 1 10.0.2.240', '16 bytes from 10.0.2.240');
  assert.deepEqual(subnetArp.at(-1), clientIp);
  await consoleCommand('dhclient', 'inet 10.0.3.25 netmask 0xffff0000');
  assert.equal(dhcpMessages, 2);
  await consoleCommand('netstat -rn', 'default           10.0.2.2');
  console.log('Passed: static and DHCP subnet masks select direct or gateway ARP and preserve valid settings on rejection.');
}

async function checkHostname() {
  assert.ok(cfBoot && splitShell, 'hostname testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  await login(guest, 'guest');
  await consoleCommand('hostname demo.at', 'at286% ');
  await consoleCommand('hostname -s', '\r\ndemo\r\n');
  await command('uname -n', '\r\ndemo.at\r\n');
  await command('hostname other.at', 'caller is outside the root console');
  await command('echo $?', '\r\n1\r\n');
  await command('sysctl -n kern.hostname', '\r\ndemo.at\r\n');
  await login(games, 'games', 'demo.at');
  console.log('Passed: Telnet logins see the console-set hostname, and remote change requests are rejected.');
}

async function checkNativeUdp() {
  assert.ok(cfBoot && splitShell, 'native UDP testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.includes('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/\binet ([\d.]+) netmask/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  const lines = [
    '#include <sys/socket.h>',
    '#include <netinet/in.h>',
    'int main(void){char a[16]; char b[517]; char peer[16]; int size[1];',
    'int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP), other=socket(AF_INET,SOCK_DGRAM,0), n;',
    'memset(a,0,16); a[0]=16; a[1]=AF_INET; a[2]=93; a[3]=192;',
    'if(fd<3 || other==fd || other<3 || bind(fd,a,16) || bind(other,a,16)!=-1) return 31;',
    'if(close(other) || recvfrom(fd,b,506,MSG_DONTWAIT,0,0)!=-2) return 32;',
    'puts("native UDP ready"); size[0]=16;',
    'n=recvfrom(fd,b,516,0,peer,size);',
    'if(n!=516 || size[0]!=16 || peer[0]!=16 || peer[1]!=2 || peer[2]!=156 || peer[3]!=64) return 33;',
    'if(peer[4]!=10 || peer[5]!=0 || peer[6]!=2 || peer[7]!=2) return 34;',
    'if(sendto(fd,b,n,0,peer,16)!=n) return 35;',
    'puts("native UDP echoed");',
    'n=recvfrom(fd,b,4,0,0,0); if(n!=4 || b[0]!=65 || b[3]!=68) return 36;',
    'if(recvfrom(fd,b,506,MSG_DONTWAIT,0,0)!=-2 || sendto(fd,b,0,0,peer,16)) return 37;',
    'memset(&b[506],90,10); if(sendto(fd,b,516,0,peer,16)!=516 || sendto(fd,b,517,0,peer,16)!=-1) return 43;',
    'if(close(fd) || sendto(fd,b,1,MSG_DONTWAIT,peer,16)!=-1) return 38;',
    'fd=socket(AF_INET,SOCK_DGRAM,0); other=socket(AF_INET,SOCK_DGRAM,0);',
    'a[4]=127; a[7]=1; if(bind(other,a,16) || sendto(fd,"loop",4,0,a,16)!=4) return 39;',
    'if(recvfrom(other,b,506,MSG_DONTWAIT,peer,size)!=4 || b[3]!=112 || peer[4]!=127) return 40;',
    'if(sendto(fd,b,516,0,a,16)!=516 || recvfrom(other,b,516,0,peer,size)!=516 || b[515]!=90) return 44;',
    'if(sendto(other,b,4,0,peer,16)!=4 || recvfrom(fd,b,506,MSG_DONTWAIT,0,0)!=4) return 41;',
    'if(close(fd) || close(other)) return 42; return 0;}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/udp.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/udp-check /spool/udp.c', 'cc: wrote /spool/udp-check');
  await consoleCommand('swapctl on', '4 resident worker banks');
  const start = serial.length;
  qemu.stdin.write('/spool/udp-check &\r');
  await waitFor('UDP socket ready', () => serial.includes('native UDP ready\r\n'));
  const pid = serial.slice(start).match(/started PID (\d+)/)[1];
  await consoleCommand('ifconfig ne0 inet 10.0.2.16', 'active network sessions');
  await consoleCommand('netstat', 'udp   *.24000');
  await consoleCommand('stop ' + pid, 'at286% ');
  await consoleCommand('swapctl out ' + pid, 'page-outs 1');
  await consoleCommand('jobs', pid + ' ttyv0 W');
  const payload = Buffer.from(Array.from({ length: 516 }, (_, i) => i * 57 & 255));
  sendUdp(payload, nativeUdpPort, nativeUdpPeer);
  await consoleCommand('sleep 1', 'at286% ');
  assert.equal(nativeUdpOutput.length, 0);
  qemu.stdin.write('bg ' + pid + '\r');
  await waitFor('UDP socket reply', () => nativeUdpOutput.length === 1);
  assert.deepEqual(nativeUdpOutput[0], payload);
  assert.ok(nativeUdpArp > 0);
  await waitFor('UDP program waiting again', () => serial.includes('native UDP echoed\r\n'));
  sendUdp(Buffer.from('ABCDEFGH'), nativeUdpPort, nativeUdpPeer);
  await waitFor('empty and full-size UDP replies', () => nativeUdpOutput.length === 3);
  assert.equal(nativeUdpOutput[1].length, 0);
  assert.deepEqual(nativeUdpOutput[2], Buffer.concat([Buffer.from('ABCD'), payload.subarray(4, 506), Buffer.alloc(10, 90)]));
  await consoleCommand('wait ' + pid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('ifconfig ne0 inet 10.0.2.16', 'inet 10.0.2.16 netmask');
  console.log('Passed: native UDP checksums and exact 516-byte datagrams over Ethernet and loopback, including reception while swapped out.');
}

async function checkTftpPut() {
  assert.ok(cfBoot && splitShell, 'TFTP upload needs the packaged disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  const upload = '/spool/bin/tftpput 10.0.2.2 /spool/midnight.z3 ';
  await consoleCommand(upload + 'upload.bin ' + tftpPutPort, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  assert.equal(tftpPutTransfers.size, 1);
  const [result] = tftpPutTransfers.values();
  assert.equal(result.retried, 1);
  assert.deepEqual(result.blocks.map(block => block.length), [512, 512, 512, 512, 0]);
  assert.deepEqual(Buffer.concat(result.blocks), makeZStory());
  await consoleCommand(upload + 'denied.bin ' + tftpPutPort, 'tftpput: transfer failed');
  await consoleCommand('echo $?', '\r\n1\r\n');
  console.log('Passed: TFTP upload resends exact bytes after a wrong-port ACK, sends an empty final block, and handles a server refusal.');
}

async function checkSyslog() {
  assert.ok(cfBoot && splitShell, 'syslog testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const remote = '192.0.2.200 ';
  const record = remote + '<13>long ' + 'x'.repeat(51);
  assert.equal(record.length, 72);
  if (testSyslog === 'reboot') {
    await consoleCommand('tail -n 1 /var/log/messages', record + '\r\n');
    console.log('Passed: the remote syslog record survived reboot.');
    return;
  }

  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/\binet ([\d.]+) netmask/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  const archive = testSyslog === 'archive';
  if (testSyslog === 'build' || archive) {
    await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
    await consoleCommand('mkdir /spool/bin', 'at286% ');
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/syslogd', 'cc: wrote /spool/bin/syslogd');
  }
  if (archive) {
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/dd', 'cc: wrote /spool/bin/dd');
    await consoleCommand('/spool/bin/dd if=/dev/zero of=/usr/network.log bs=260 count=63 status=none', 'at286% ');
    await consoleCommand('wc -c /usr/network.log', '\r\n16380 /usr/network.log\r\n');
    await consoleCommand('write /usr/network.log.0 obsolete log', 'at286% ');
  }
  const listeners = await consoleCommand('netstat', 'at286% ');
  let pid;
  if (listeners.includes('udp   *.514')) {
    const jobs = await consoleCommand('jobs', 'syslogd');
    pid = jobs.match(/\r\n(\d+) ttyv0 [RSW] +syslogd\r\n/)[1];
    if (archive) {
      await consoleCommand('kill ' + pid, 'at286% ');
      pid = undefined;
    }
  }
  if (archive) {
    await consoleCommand('export PATH=/spool/bin:$PATH', 'at286% ');
    await consoleCommand('write /root/rc.conf syslogd_enable=NO', 'at286% ');
    await consoleCommand('append /root/rc.conf ntpdate_enable=NO', 'at286% ');
    await consoleCommand('append /root/rc.conf ifconfig_ne0="inet ' + guestIp.join('.') + '"', 'at286% ');
    await consoleCommand('sh /etc/rc.local', 'at286% ');
    assert.ok(!(await consoleCommand('netstat', 'at286% ')).includes('udp   *.514'));
    await consoleCommand('append /root/rc.conf syslogd_enable=YES', 'at286% ');
    await consoleCommand('append /root/rc.conf syslogd_flags="-o /usr/network.log"', 'at286% ');
    const start = await consoleCommand('sh /etc/rc.local', 'started PID');
    pid = start.match(/started PID (\d+)/)[1];
  } else if (!pid) {
    const start = await consoleCommand('/spool/bin/syslogd &', 'started PID');
    pid = start.match(/started PID (\d+)/)[1];
  }
  const idle = await consoleCommand('top -b -d 2 -s 1', 'syslogd');
  assert.match(idle, /\r\n\s+\d+ root\s+SLEEP\s+[^\r\n]* syslogd\r\n/);
  await consoleCommand('netstat', 'udp   *.514');
  await consoleCommand('swapctl out ' + pid, 'page-outs 1, page-ins 0');
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('jobs', pid + ' ttyv0 W');
  await consoleCommand('/spool/bin/syslogd', 'cannot bind UDP port 514');
  await consoleCommand('echo $?', '\r\n1\r\n');
  const from = Buffer.from([192, 0, 2, 200]);
  sendUdp(Buffer.from('<34>daemon\x1b\n\0\xffend', 'latin1'), 4500, 39000, from);
  await consoleCommand('sleep 1', 'at286% ');
  const unrelated = await consoleCommand('tail -n 8 /var/log/messages', 'at286% ');
  assert.ok(!unrelated.includes(remote));
  await consoleCommand('jobs', pid + ' ttyv0 W');
  sendUdp(Buffer.from('<34>daemon\x1b\n\0\xffend', 'latin1'), 514, 39000, from);
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('tail -n 1 /var/log/messages', remote + '<34>daemon????end\r\n');
  await consoleCommand('swapctl', 'page-outs 1, page-ins 1');
  sendUdp(Buffer.from('<13>long ' + 'x'.repeat(497)), 514, 39000, from);
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('tail -n 1 /var/log/messages', record + '\r\n');
  if (archive) {
    const previous = execFileSync('cksum', { input: Buffer.alloc(16380), encoding: 'ascii' }).trim();
    await consoleCommand('cksum /usr/network.log.0', previous + ' /usr/network.log.0');
    await consoleCommand('tail -n 2 /usr/network.log', remote + '<34>daemon????end\r\n' + record + '\r\n');
    console.log('Passed: rc.conf controls syslogd startup and its archive, which rotates and preserves the previous log bytes.');
  }
  await consoleCommand('kill ' + pid, 'at286% ');
  const sockets = await consoleCommand('netstat', 'at286% ');
  assert.ok(!sockets.includes('udp   *.514'));
  const offset = serial.length;
  qemu.stdin.write('halt\r');
  await waitFor('syslog disk synchronized at halt', () => serial.slice(offset).includes('System halted'));
  console.log('Passed: syslogd sleeps on disk until traffic to port 514 arrives, escapes control bytes, and saves bounded records.');
}

async function checkInetd() {
  assert.ok(cfBoot && splitShell, 'inetd testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  if (testInetd === 'reboot') {
    await consoleCommand('inetd', 'telnet off\r\nftp on\r\nhttp on\r\ntftp on');
    const sockets = await consoleCommand('netstat', 'udp   *.69');
    assert.doesNotMatch(sockets, /\*\.23\s+\*\.\*\s+LISTEN/);
    console.log('Passed: the boot script reapplies the saved service configuration.');
    return;
  }
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  await consoleCommand('inetd', 'telnet on\r\nftp on\r\nhttp on\r\ntftp on');
  const listening = await consoleCommand('netstat', 'udp   *.69                *.*');
  for (const port of [23, 80, 21]) {
    assert.ok(listening.includes(`tcp   *.${port}                *.*                  LISTEN\r\n`), listening);
  }
  await login(guest, 'guest');
  const control = newClient(33100, 21);
  tcp(control, 2);
  await waitFor('FTP control connection', () => control.terminal.includes('220 at286'));
  await ftpCommand(control, 'USER anonymous', '331');
  await ftpCommand(control, 'PASS test@example.invalid', '230');
  await ftpCommand(control, 'PASV', '227');
  await consoleCommand('netstat', 'tcp   *.2120              *.*                  LISTEN');
  await command('inetd telnet off', 'changes require the root console');
  await command('inetd telnet', '\r\ntelnet on\r\n');
  for (const name of ['telnet', 'ftp', 'http', 'tftp']) {
    await consoleCommand('inetd ' + name + ' off', '\r\n' + name + ' off\r\n');
  }
  const sockets = await consoleCommand('netstat', 'at286% ');
  assert.doesNotMatch(sockets, /\*\.(?:21|23|80)\s+\*\.\*\s+LISTEN|udp   \*\.69/);
  const blocked = [newClient(43000, 21), newClient(43001, 23), newClient(43002, 80)];
  for (const client of blocked) tcp(client, 2);
  tftpBytes = [];
  tftpNext = 1;
  sendUdp(Buffer.from('\0\x01286BSD.COM\0octet\0'), 69);
  await consoleCommand('sleep 1', 'at286% ');
  assert.ok(blocked.every((client) => client.guestSequence === undefined));
  assert.deepEqual(tftpBytes, []);
  await command('echo existing Telnet still works', '\r\nexisting Telnet still works\r\n');
  await ftpCommand(control, 'PWD', '257 "/"');
  await ftpCommand(control, 'QUIT', '221');
  for (const name of ['telnet', 'ftp', 'http', 'tftp']) {
    await consoleCommand('inetd ' + name + ' on', '\r\n' + name + ' on\r\n');
  }
  await login(games, 'games');
  const reopened = newClient(33101, 21);
  tcp(reopened, 2);
  await waitFor('re-enabled FTP greeting', () => reopened.terminal.includes('220 at286'));
  await consoleCommand('mkdir /spool/www', 'at286% ');
  await consoleCommand('write /spool/www/index.html HTTP is available', 'at286% ');
  const page = await httpExchange(43003, ['GET / HTTP/1.0\r\n\r\n']);
  assert.ok(page.includes(Buffer.from('HTTP is available')));
  await testTftp();
  await consoleCommand('append /root/rc inetd telnet off', 'at286% ');
  const end = serial.length;
  qemu.stdin.write('halt\r');
  await waitFor('service boot script saved', () => serial.slice(end).includes('System halted'));
  console.log('Passed: inetd controls new Telnet, FTP, HTTP, and TFTP requests while preserving existing sessions.');
}

async function checkNativeTcp() {
  assert.ok(cfBoot && splitShell, 'native TCP testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/\binet ([\d.]+) netmask/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  const lines = [
    '#include <sys/socket.h>',
    '#include <netinet/in.h>',
    '#include <poll.h>',
    'int main(int argc, char **argv) {char a[16]; char b[512]; int p[3]; int extras[3];',
    'int fd, n, i, at, pass;',
    'fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP); if(fd<3) return 31;',
    'p[0]=fd; p[1]=POLLIN|POLLOUT;',
    'if(argc==1) {for(i=0;i<3;i++){extras[i]=socket(AF_INET,SOCK_STREAM,0); if(extras[i]<3) return 32;}',
    'if(socket(AF_INET,SOCK_STREAM,0)!=-1 || lseek(fd,0,0)!=-1) return 32;',
    'for(i=0;i<3;i++) if(close(extras[i])) return 32;}',
    'memset(a,0,16); a[0]=16; a[1]=AF_INET; a[2]=191; a[3]=104; a[4]=10; a[6]=2; a[7]=2;',
    'if(argc>1 && argv[1][0]==114) {a[3]=105;',
    'if(connect(fd,a,16)!=-1 || read(fd,b,1)!=-1) return 33;',
    'if(poll(p,1,0)!=1 || p[2]!=(POLLERR|POLLHUP)) return 40; return close(fd);}',
    'if(argc>1 && argv[1][0]==116) {a[7]=99;',
    'if(connect(fd,a,16)!=-1) return 47; puts("TCP address resolution timed out"); return close(fd);}',
    'if(argc>1) {a[3]=106; if(connect(fd,a,16) || shutdown(fd,SHUT_WR)) return 39;',
    'if(write(fd,"x",1)!=-1 || poll(p,1,-1)!=1 || p[2]!=POLLIN) return 43;',
    'if(read(fd,b,128)!=5 || b[0]!=114 || b[4]!=121) return 44;',
    'if(read(fd,b,1) || shutdown(fd,SHUT_RD) || shutdown(fd,SHUT_RDWR)) return 45;',
    'return close(fd);}',
    'if(connect(fd,a,16)) return 34;',
    'n=dup(fd); if(n<3 || close(fd)) return 46; fd=n; p[0]=fd;',
    'if(poll(p,1,0)!=1 || p[2]!=POLLOUT) return 41; p[1]=POLLIN;',
    'for(i=0;i<512;i++) b[i]=i*37%251;',
    'for(pass=0;pass<3;pass++) {at=0; while(at<512) {',
    'n=write(fd,&b[at],512-at); if(n<1) return 35; at=at+n;}}',
    'puts("tcp: request queued"); at=0;',
    'while(1) {if(poll(p,1,-1)!=1 || p[2]!=POLLIN) return 42;',
    'n=read(fd,b,128); if(n<0) return 36; if(!n) break;',
    'for(i=0;i<n;i++) {if(b[i]!=at%251) return 37; at++;}}',
    'if(at!=1037 || write(fd,"!",1)!=1 || close(fd)) return 38;',
    'return 0;}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/tcp.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/tcp-check /spool/tcp.c', 'cc: wrote /spool/tcp-check');
  await consoleCommand('swapctl on', '4 resident worker banks');
  const start = serial.length;
  qemu.stdin.write('/spool/tcp-check &\r');
  await waitFor('queued TCP request', () => serial.slice(start).includes('tcp: request queued\r\n'), 8000);
  await waitFor('all bytes of the TCP request', () => Buffer.concat(nativeTcpOutput).length === 1536, 8000);
  assert.equal(nativeTcpSyns, 2);
  assert.ok(nativeTcpRetrySeen);
  const expected = Buffer.from(Array.from({ length: 512 }, (_, i) => i * 37 % 251));
  assert.deepEqual(Buffer.concat(nativeTcpOutput), Buffer.concat([expected, expected, expected]));
  const pid = serial.slice(start).match(/started PID (\d+)/)[1];
  await consoleCommand('netstat', '10.0.2.2.' + nativeTcpPort);
  await consoleCommand('stop ' + pid, 'at286% ');
  await consoleCommand('swapctl out ' + pid, 'page-outs 1');
  await consoleCommand('jobs', pid + ' ttyv0 W');
  await consoleCommand('/spool/tcp-check refused', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  assert.ok(nativeTcpRefused);
  await consoleCommand('/spool/tcp-check close', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await waitFor('acknowledgement of the peer FIN after local close', () => nativeTcpClosing?.complete);
  const response = Buffer.from(Array.from({ length: 1037 }, (_, i) => i % 251));
  tcp(nativeTcp, 24, response.subarray(0, 512));
  await waitFor('TCP zero window while the worker is swapped', () =>
    nativeTcp.window === 0 && nativeTcp.acknowledged === nativeTcp.sequence);
  await consoleCommand('bg ' + pid, 'at286% ');
  await waitFor('reopened TCP window', () => nativeTcp.window === 512);
  tcp(nativeTcp, 24, response.subarray(512, 1024));
  await waitFor('second TCP receive window', () =>
    nativeTcp.window === 512 && nativeTcp.acknowledged === nativeTcp.sequence);
  tcp(nativeTcp, 25, response.subarray(1024));
  await waitFor('guest FIN', () => nativeTcp.finished);
  assert.equal(Buffer.concat(nativeTcpOutput).subarray(1536).toString(), '!');
  await consoleCommand('wait ' + pid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  console.log('Passed: concurrent native TCP active opens isolate refusal and half-close from a swapped connection.');

  const pending = await consoleCommand('/spool/tcp-check timeout &', 'started PID');
  const waiting = pending.match(/started PID (\d+)/)[1];
  await waitFor('TCP address resolution request', () => unansweredTcpRequests > 0);
  await consoleCommand('jobs', waiting + ' ttyv0 S');
  const switches = async () => Number((await consoleCommand('vmstat -s', 'context switches'))
    .match(/\r\n(\d+) context switches/)[1]);
  const before = await switches();
  await consoleCommand('sleep 1', 'at286% ');
  const used = (await switches()) - before;
  assert.ok(used < 30, used + ' context switches during one second of address resolution');
  await consoleCommand('swapctl out ' + waiting, 'page-outs 2, page-ins 1');
  await consoleCommand('jobs', waiting + ' ttyv0 W');
  await waitFor('swapped connect timeout', () => serial.includes('TCP address resolution timed out\r\n'));
  await consoleCommand('wait ' + waiting, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('swapctl', 'page-outs 2, page-ins 2');
  assert.ok(unansweredTcpRequests > 1);
  console.log('Passed: TCP connect used ' + used + ' context switches during one second of address retries and resumed from swap on timeout.');
}

async function checkPoll() {
  assert.ok(cfBoot && splitShell, 'poll testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/\binet ([\d.]+) netmask/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  const lines = [
    '#include <poll.h>',
    '#include <sys/socket.h>',
    '#include <netinet/in.h>',
    '#include <fcntl.h>',
    'int main(void){int p[12]; char a[16]; char b[8]; int fd, file, tty;',
    'fd=socket(AF_INET,SOCK_DGRAM,0); if(fd<3) return 31;',
    'memset(a,0,16); a[0]=16; a[1]=2; a[2]=101; a[3]=144;',
    'if(bind(fd,a,16)) return 32;',
    'p[0]=0; p[1]=POLLIN; p[3]=fd; p[4]=POLLIN; p[6]=6; p[7]=0; p[9]=-1; p[10]=POLLIN;',
    'p[11]=99; if(poll(p,4,0)!=1 || p[8]!=POLLNVAL || p[11]) return 33;',
    'if(poll(p,33,0)!=-1 || poll(p,0,-2)!=-1) return 34;',
    'p[6]=1; p[7]=POLLOUT; if(poll(p,3,0)!=1 || p[8]!=POLLOUT) return 35;',
    'file=open("/etc/hosts",O_RDONLY); p[6]=file; p[7]=POLLIN|POLLOUT;',
    'if(file<3 || poll(p,3,0)!=1 || p[8]!=POLLIN || close(file)) return 36;',
    'puts("poll timeout start"); if(poll(0,0,250)) return 37;',
    'puts("poll UDP wait"); if(poll(p,2,2000)!=1 || p[2] || p[5]!=POLLIN) return 38;',
    'if(recvfrom(fd,b,8,MSG_DONTWAIT,0,0)!=4 || b[3]!=33) return 39;',
    'tty=open("/dev/tty",O_RDWR); p[0]=tty; p[1]=POLLIN|POLLOUT;',
    'if(tty<3 || poll(p,2,0)!=1 || p[2]!=POLLOUT || p[5]) return 51; p[1]=POLLIN;',
    'puts("poll tty wait"); if(poll(p,2,-1)!=1 || p[2]!=POLLIN || p[5]) return 40;',
    'if(read(tty,b,1)!=1 || b[0]!=90 || close(tty)) return 41; p[0]=0;',
    'p[4]=POLLOUT; if(poll(p,2,0)!=1 || p[5]!=POLLOUT || close(fd)) return 42;',
    'if(pipe(&p[9])) return 43;',
    'p[0]=p[9]; p[3]=p[10];',
    'if(poll(p,2,0)!=1 || p[2] || p[5]!=POLLOUT) return 44;',
    'if(write(p[3],"X",1)!=1 || close(p[3])) return 45;',
    'if(poll(p,1,0)!=1 || p[2]!=(POLLIN|POLLHUP) || read(p[0],b,1)!=1 || b[0]!=88) return 46;',
    'if(poll(p,1,0)!=1 || p[2]!=POLLHUP || read(p[0],b,1) || close(p[0])) return 47;',
    'if(pipe(&p[9]) || close(p[9])) return 48;',
    'p[3]=p[10]; if(poll(&p[3],1,0)!=1 || p[5]!=POLLERR || close(p[3])) return 49;',
    'puts("poll complete"); return 0;}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/poll.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/poll-check /spool/poll.c', 'cc: wrote /spool/poll-check');
  qemu.stdin.write('/spool/poll-check\r');
  await waitFor('poll timeout starts', () => serial.includes('poll timeout start\r\n'));
  const start = Date.now();
  await waitFor('poll waiting on two descriptors', () => serial.includes('poll UDP wait\r\n'));
  assert.ok(Date.now() - start >= 100);
  sendUdp(Buffer.from('udp!'), 26000);
  await waitFor('poll waiting for terminal input', () => serial.includes('poll tty wait\r\n'));
  qemu.stdin.write('Z');
  await waitFor('poll finishes', () => serial.includes('poll complete\r\n') && serial.endsWith('at286% '));
  await consoleCommand('echo $?', '\r\n0\r\n');
  console.log('Passed: poll reports socket, file, pipe and terminal readiness, including pipe EOF and broken writers.');
}

async function checkTcpListen() {
  assert.ok(cfBoot && splitShell, 'native TCP listener testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/\binet ([\d.]+) netmask/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  const lines = [
    '#include <sys/socket.h>',
    '#include <netinet/in.h>',
    '#include <poll.h>',
    'int main(int argc, char **argv){char a[16]; char peer[16]; char data[256]; int p[4];',
    'int fd, child, first, len, i;',
    'fd=socket(AF_INET,SOCK_STREAM,0); if(fd<3) return 31;',
    'memset(a,0,16); a[0]=16; a[1]=2; a[3]=80; if(bind(fd,a,16)!=-1) return 32;',
    'if(argc>1) {a[2]=2; a[3]=188; if(bind(fd,a,16)!=-1) return 33; return close(fd);}',
    'a[2]=101; a[3]=145; if(bind(fd,a,16) || listen(fd,1)) return 34;',
    'p[0]=fd; p[1]=POLLIN; if(poll(p,1,0) || read(fd,data,1)!=-1) return 35;',
    'puts("listen ready");',
    'for(i=0;i<2;i++) {',
    'p[3]=8; if(accept(fd,peer,&p[3])!=-1) return 37;',
    'p[3]=16; child=accept(fd,peer,&p[3]); if(child<3 || child==fd || p[3]!=16) return 38;',
    'if(peer[0]!=16 || peer[1]!=2 || peer[2]!=160 || peer[3]!=40+i) return 39;',
    'if(peer[4]!=10 || peer[5]!=0 || peer[6]!=2 || peer[7]!=2) return 40;',
    'if(i==0) {first=child; puts("first accepted"); continue;}',
    'if(close(fd)) return 41;',
    'len=read(first,data,256); if(len!=201 || read(first,&data[201],1)) return 44;',
    'if(write(first,data,len)!=len || shutdown(first,SHUT_WR) || close(first)) return 45;',
    'len=read(child,data,256); if(len!=201 || read(child,&data[201],1)) return 42;',
    'if(write(child,data,len)!=len || shutdown(child,SHUT_WR) || close(child)) return 43;',
    'puts("listen served");}',
    'return 0;}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/listen.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/listen-check /spool/listen.c', 'cc: wrote /spool/listen-check');
  await login(guest, 'guest');
  await command('/spool/listen-check privilege', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await consoleCommand('swapctl on', '4 resident worker banks');
  const start = serial.length;
  qemu.stdin.write('/spool/listen-check &\r');
  await waitFor('native listener startup', () => serial.slice(start).includes('listen ready\r\n'));
  const pid = serial.slice(start).match(/started PID (\d+)/)[1];
  await consoleCommand('netstat', 'tcp   *.26001');
  await consoleCommand('stop ' + pid, 'at286% ');
  await consoleCommand('swapctl out ' + pid, 'page-outs 1');
  await consoleCommand('jobs', pid + ' ttyv0 W');
  const payload = Buffer.from(Array.from({ length: 201 }, (_, i) => i * 37 & 255));
  const first = newClient(41000, 26001);
  tcp(first, 2);
  await waitFor('first inbound TCP handshake', () => first.guestSequence);
  tcp(first, 25, payload);
  await waitFor('inbound data and FIN buffered during swap', () => first.acknowledged === first.sequence);
  const extra = newClient(41001, 26001);
  tcp(extra, 2);
  await consoleCommand('sleep 1', 'at286% ');
  assert.equal(extra.guestSequence, undefined);
  qemu.stdin.write('bg ' + pid + '\r');
  await waitFor('first connection accepted', () => serial.slice(start).includes('first accepted\r\n'));
  assert.equal(first.finished, false);
  await consoleCommand('swapctl out ' + pid, 'page-outs 2, page-ins 1');
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('jobs', pid + ' ttyv0 W');
  const second = newClient(41001, 26001);
  second.holdSynAck = true;
  tcp(second, 2);
  await waitFor('second inbound TCP handshake', () => second.guestSequence);
  await consoleCommand('jobs', pid + ' ttyv0 W');
  const secondPayload = Buffer.from(payload).reverse();
  tcp(second, 25, secondPayload);
  await waitFor('both replies after closing the listener', () => first.finished && second.finished);
  await consoleCommand('swapctl', 'page-outs 2, page-ins 2');
  assert.deepEqual(Buffer.from(first.terminal, 'latin1'), payload);
  assert.deepEqual(Buffer.from(second.terminal, 'latin1'), secondPayload);
  await consoleCommand('wait ' + pid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const sockets = await consoleCommand('netstat', 'at286% ');
  assert.ok(!sockets.includes('tcp   *.26001'));
  console.log('Passed: accept sleeps on disk until a handshake completes, preserving both TCP queues across swap and listener close.');

  const multiple = [
    '#include <sys/socket.h>',
    '#include <poll.h>',
    '#include <string.h>',
    '#include <unistd.h>',
    'int watch(int fd, int port) {char a[16]; memset(a,0,16);',
    'a[0]=16; a[1]=AF_INET; a[2]=port>>8; a[3]=port;',
    'return bind(fd,a,16) || listen(fd,1);}',
    'int main(void) {int left, right, extra, child, p[6]; char data[4];',
    'left=socket(AF_INET,SOCK_STREAM,0); if(left<3 || watch(left,26002)) return 51;',
    'right=socket(AF_INET,SOCK_STREAM,0); if(right<3 || watch(right,26003)) return 52;',
    'extra=socket(AF_INET,SOCK_STREAM,0); if(extra<3 || !watch(extra,26002) || close(extra)) return 53;',
    'p[0]=left; p[1]=POLLIN; p[3]=right; p[4]=POLLIN;',
    'puts("both listeners ready");',
    'do {if(poll(p,2,-1)<1) return 54;} while(!p[2] || !p[5]);',
    'if(p[2]!=POLLIN || p[5]!=POLLIN || close(left)) return 55;',
    'left=socket(AF_INET,SOCK_STREAM,0); if(left<3 || watch(left,26002) || close(left)) return 56;',
    'child=accept(right,0,0); if(child<3 || close(right)) return 57;',
    'if(read(child,data,4)!=4 || memcmp(data,"east",4)) return 58;',
    'if(write(child,data,4)!=4 || shutdown(child,SHUT_WR)) return 59;',
    'return close(child);}',
  ];
  for (const [i, line] of multiple.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/listeners.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/listeners /spool/listeners.c', 'cc: wrote /spool/listeners');
  const startMultiple = serial.length;
  qemu.stdin.write('/spool/listeners &\r');
  await waitFor('both native listeners', () => serial.slice(startMultiple).includes('both listeners ready\r\n'));
  const multiplePid = serial.slice(startMultiple).match(/started PID (\d+)/)[1];
  const both = await consoleCommand('netstat', 'tcp   *.26002');
  assert.ok(both.includes('tcp   *.26003'));
  const west = newClient(41002, 26002);
  const east = newClient(41003, 26003);
  tcp(west, 2);
  await waitFor('listener on port 26002', () => west.guestSequence);
  tcp(west, 25, Buffer.from('west'));
  await waitFor('queued data on port 26002', () => west.acknowledged === west.sequence);
  tcp(east, 2);
  await waitFor('listener on port 26003', () => east.guestSequence);
  tcp(east, 25, Buffer.from('east'));
  await waitFor('reply from port 26003 after closing both listeners', () => east.finished);
  assert.equal(east.terminal, 'east');
  await consoleCommand('wait ' + multiplePid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const closedListeners = await consoleCommand('netstat', 'at286% ');
  assert.doesNotMatch(closedListeners, /tcp   \*\.2600[23]/);
  console.log('Passed: two listening descriptors queue independently and closing one releases its pending slot.');

  const capacity = [
    '#include <sys/socket.h>',
    '#include <unistd.h>',
    'int reply(int fd){char data[1]; if(read(fd,data,1)!=1 || write(fd,data,1)!=1) return 1;',
    'return shutdown(fd,SHUT_WR) || close(fd);}',
    'int main(void){char address[16]; char byte[1]; int fd, peers[4], i, last;',
    'fd=socket(AF_INET,SOCK_STREAM,0); memset(address,0,16);',
    'address[0]=16; address[1]=AF_INET; address[2]=101; address[3]=148;',
    'if(fd<3 || bind(fd,address,16) || listen(fd,1)) return 71;',
    'puts("capacity ready");',
    'for(i=0;i<4;i++){peers[i]=accept(fd,0,0); if(peers[i]<3) return 72; puts("accepted peer");}',
    'for(i=0;i<4;i++) if(reply(peers[i])) return 73;',
    'puts("slot available"); i=accept(fd,0,0);',
    'if(i<3 || reply(i)) return 74;',
    'for(i=0;i<2;i++){last=accept(fd,0,0); if(last<3) return 75; puts("terminal read ready");',
    'if(read(last,byte,1)!=-i || close(last)) return 76;}',
    'return close(fd);}',
  ];
  for (const [i, line] of capacity.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/capacity.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/capacity-check /spool/capacity.c', 'cc: wrote /spool/capacity-check');
  const startCapacity = serial.length;
  qemu.stdin.write('/spool/capacity-check &\r');
  await waitFor('native connection capacity listener', () => serial.slice(startCapacity).includes('capacity ready\r\n'));
  const capacityPid = serial.slice(startCapacity).match(/started PID (\d+)/)[1];
  const connections = [];
  for (let i = 0; i < 4; i++) {
    const client = newClient(42000 + i, 26004);
    connections.push(client);
    tcp(client, 2);
    await waitFor('accepted native connection ' + (i + 1), () =>
      (serial.slice(startCapacity).match(/accepted peer\r\n/g) || []).length === i + 1);
  }
  const blocked = newClient(42004, 26004);
  tcp(blocked, 2);
  await consoleCommand('sleep 1', 'at286% ');
  assert.equal(blocked.guestSequence, undefined);
  await consoleCommand('swapctl out ' + capacityPid, 'page-outs 3, page-ins 2');
  for (const [i, client] of connections.slice(1).entries()) tcp(client, 25, Buffer.from([66 + i]));
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('jobs', capacityPid + ' ttyv0 W');
  tcp(connections[0], 25, Buffer.from('A'));
  await waitFor('four independent echo replies and a free native slot', () =>
    connections.every(client => client.finished) && serial.slice(startCapacity).includes('slot available\r\n'));
  assert.deepEqual(connections.map(client => client.terminal), ['A', 'B', 'C', 'D']);
  await consoleCommand('swapctl', 'page-outs 3, page-ins 3');
  const fresh = newClient(42005, 26004);
  tcp(fresh, 2);
  await waitFor('native connection recovers capacity', () => fresh.guestSequence);
  tcp(fresh, 25, Buffer.from('E'));
  await waitFor('reply on the reused slot', () => fresh.finished);
  assert.equal(fresh.terminal, 'E');
  for (let i = 0; i < 2; i++) {
    const ending = newClient(42006 + i, 26004);
    tcp(ending, 2);
    await waitFor('read waiting for FIN or RST', () =>
      (serial.slice(startCapacity).match(/terminal read ready\r\n/g) || []).length === i + 1);
    await consoleCommand('swapctl out ' + capacityPid, 'page-outs ' + (4 + i) + ', page-ins ' + (3 + i));
    await consoleCommand('jobs', capacityPid + ' ttyv0 W');
    tcp(ending, i === 0 ? 17 : 20);
    await consoleCommand('sleep 1', 'at286% ');
    await consoleCommand('swapctl', 'page-outs ' + (4 + i) + ', page-ins ' + (4 + i));
  }
  await consoleCommand('wait ' + capacityPid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  console.log('Passed: four native TCP streams reuse freed slots and page in for their data, EOF, and reset.');
}

async function checkFetch() {
  assert.ok(cfBoot && splitShell, 'fetch testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/inet ([\d.]+)/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  if (testFetch === 'build') {
    await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
    await consoleCommand('mkdir /spool/bin', 'at286% ');
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/fetch', 'cc: wrote /spool/bin/fetch');
  }
  const fetch = '/spool/bin/fetch -o - http://10.0.2.2:' + fetchPort;
  await consoleCommand(fetch.replace('10.0.2.2', 'Archive.Test') + '/body?q=286 > /spool/download', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const encoded = await consoleCommand('uuencode /spool/download downloaded', '\r\nend\r\n');
  assert.deepEqual(decodeUu(encoded, 'downloaded'), fetchBody);
  const large = await consoleCommand(fetch + '/large', 'at286% ');
  assert.equal(large.slice(large.indexOf('\r\n') + 2, -'at286% '.length), fetchLarge.toString('ascii'));
  await consoleCommand('echo $?', '\r\n0\r\n');
  for (const [path, count, expected] of [
    ['/short', 3, 'fetch: invalid or incomplete HTTP response'],
    ['/missing', 4, 'fetch: HTTP status 404'],
    ['/overflow', 5, 'fetch: invalid or incomplete HTTP response'],
  ]) {
    await consoleCommand(fetch + path, expected);
    await consoleCommand('echo $?', '\r\n1\r\n');
    await waitFor('peer close handshake ' + path, () =>
      fetchSessions.size === count && [...fetchSessions.values()].every((peer) => peer.finished));
    await consoleCommand('sleep 1', 'at286% ');
  }
  const query = '/spool/bin/fetch -s http://10.0.2.2:' + fetchPort;
  for (const [path, expected, status, count] of [
    ['/size-max', '\r\n4294967295\r\n', 0, 6],
    ['/size-zero', '\r\n0\r\n', 0, 7],
    ['/size-unknown', 'fetch: invalid or incomplete HTTP response', 1, 8],
  ]) {
    await consoleCommand(query + path, expected);
    await consoleCommand('echo $?', '\r\n' + status + '\r\n');
    await waitFor('peer close handshake ' + path, () =>
      fetchSessions.size === count && [...fetchSessions.values()].every((peer) => peer.finished));
    await consoleCommand('sleep 1', 'at286% ');
  }
  const named = '/spool/bin/fetch -o "/spool/copy old" http://10.0.2.2:' + fetchPort;
  await consoleCommand('write "/spool/copy old" original file', 'at286% ');
  await consoleCommand(named.replace('10.0.2.2', 'Archive.Test') + '/body?q=286', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await waitFor('named download close handshake', () =>
    fetchSessions.size === 9 && [...fetchSessions.values()].every((peer) => peer.finished));
  await consoleCommand('sleep 1', 'at286% ');
  await consoleCommand('cp "/spool/copy old" /spool/named-copy', 'at286% ');
  const namedImage = await consoleCommand('uuencode /spool/named-copy named', '\r\nend\r\n');
  assert.deepEqual(decodeUu(namedImage, 'named'), fetchBody);
  await consoleCommand(named + '/short', 'fetch: invalid or incomplete HTTP response');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('cp "/spool/copy old" /spool/named-copy', 'at286% ');
  const kept = await consoleCommand('uuencode /spool/named-copy named', '\r\nend\r\n');
  assert.deepEqual(decodeUu(kept, 'named'), fetchBody);
  assert.doesNotMatch(await consoleCommand('ls -a /spool', 'at286% '), /\.f[a-p]\b/);
  await waitFor('incomplete named download close handshake', () =>
    fetchSessions.size === 10 && [...fetchSessions.values()].every((peer) => peer.finished));
  await consoleCommand('write "/spool/copy old" before redirect', 'at286% ');
  await consoleCommand(named.replace('10.0.2.2', 'Archive.Test') + '/redirect', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('cp "/spool/copy old" /spool/named-copy', 'at286% ');
  const redirected = await consoleCommand('uuencode /spool/named-copy named', '\r\nend\r\n');
  assert.deepEqual(decodeUu(redirected, 'named'), fetchBody);
  await consoleCommand(query + '/size-redirect', '\r\n0\r\n');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand(fetch + '/redirect-loop', 'fetch: invalid or incomplete HTTP response');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await waitFor('redirect close handshakes', () =>
    fetchSessions.size === 19 && [...fetchSessions.values()].every((peer) => peer.finished));
  for (const status of [303, 307, 308]) {
    const count = fetchSessions.size;
    await consoleCommand(query + '/size-' + status, '\r\n0\r\n');
    await consoleCommand('echo $?', '\r\n0\r\n');
    await waitFor('redirect close handshake ' + status, () =>
      fetchSessions.size === count + 2 && [...fetchSessions.values()].every((peer) => peer.finished));
  }
  for (const [path, expected] of [
    ['/dir/start?next=/decoy', 'relative OK'], ['/dir/query?prev=/other', 'relative OK'],
    ['/base-relative', 'relative OK'], ['?root=/', 'relative OK'],
    ['/size-relative/start', '\r\n17\r\n'],
  ]) {
    const count = fetchSessions.size;
    await consoleCommand((path.startsWith('/size') ? query : fetch) + path, expected);
    await consoleCommand('echo $?', '\r\n0\r\n');
    await waitFor('relative redirect close handshake ' + path, () =>
      fetchSessions.size === count + (path[0] === '?' ? 1 : 2) && [...fetchSessions.values()].every(peer => peer.finished));
  }
  console.log('Passed: fetch resolves relative paths, queries and authorities, and removes dot segments and fragments.');
  await consoleCommand('/spool/bin/fetch http://10.0.2.2:65536/', 'usage: fetch');
  await consoleCommand('echo $?', '\r\n2\r\n');
  const background = await consoleCommand('/spool/bin/fetch http://waiting.test/ &', 'started PID');
  const pid = background.match(/started PID (\d+)/)[1];
  await waitFor('background DNS request', () => nativeDnsNames.includes('waiting.test'));
  await consoleCommand('kill ' + pid, 'at286% ');
  await consoleCommand('wait ' + pid, 'at286% ');
  await consoleCommand('/spool/bin/fetch http://loop.test/', 'fetch: cannot resolve host');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('/spool/bin/fetch http://missing.test/', 'fetch: cannot resolve host');
  await consoleCommand('echo $?', '\r\n1\r\n');
  assert.equal(nativeDnsNames[0], 'archive.test');
  assert.ok(nativeDnsNames.includes('loop.test'));
  assert.equal(nativeDnsNames.at(-1), 'missing.test');
  assert.equal(fetchSessions.size, 34);
  await consoleCommand(named + '/chunked', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('cp "/spool/copy old" /spool/named-copy', 'at286% ');
  const chunked = await consoleCommand('uuencode /spool/named-copy named', '\r\nend\r\n');
  assert.deepEqual(decodeUu(chunked, 'named'), fetchBody);
  const chunkLarge = await consoleCommand(fetch + '/chunk-large', 'at286% ');
  assert.equal(chunkLarge.slice(chunkLarge.indexOf('\r\n') + 2, -'at286% '.length),
    fetchLarge.toString('ascii'));
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand(fetch + '/chunk-empty > /spool/chunk-empty', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('wc -c /spool/chunk-empty', '\r\n0 /spool/chunk-empty\r\n');
  await consoleCommand(fetch + '/close', '\r\nclosed\r\n');
  await consoleCommand('echo $?', '\r\n0\r\n');
  for (const framing of ['short', 'trailer', 'overflow', 'conflict', 'terminator', 'legacy']) {
    await consoleCommand(named + '/bad-chunk-' + framing, 'fetch: invalid or incomplete HTTP response');
    await consoleCommand('echo $?', '\r\n1\r\n');
  }
  await consoleCommand(query + '/size-chunked', 'fetch: invalid or incomplete HTTP response');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('cp "/spool/copy old" /spool/named-copy', 'at286% ');
  const chunkKept = await consoleCommand('uuencode /spool/named-copy named', '\r\nend\r\n');
  assert.deepEqual(decodeUu(chunkKept, 'named'), fetchBody);
  assert.doesNotMatch(await consoleCommand('ls -a /spool', 'at286% '), /\.f[a-p]\b/);
  console.log('Passed: fetch decodes split binary and 32-bit chunks, and keeps named output on framing errors.');
  await waitFor('chunked close handshakes', () =>
    fetchSessions.size === 45 && [...fetchSessions.values()].every(peer => peer.finished));
  await consoleCommand(fetch + '/informational', '\r\nreceived\r\n');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand(query + '/size-informational', '\r\n10\r\n');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('write /spool/no-content original', 'at286% ');
  await consoleCommand('/spool/bin/fetch -o /spool/no-content http://10.0.2.2:' + fetchPort + '/no-content', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('wc -c /spool/no-content', '\r\n0 /spool/no-content\r\n');
  await consoleCommand(fetch + '/bad-status', 'fetch: invalid or incomplete HTTP response');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await waitFor('status tests close handshakes', () =>
    fetchSessions.size === 49 && [...fetchSessions.values()].every(peer => peer.finished));
  console.log('Passed: fetch skips interim responses, publishes empty 204 output, and reports HTTP status errors.');
  await consoleCommand('mkdir /spool/fetch-directory', 'at286% ');
  for (const [destination, source] of [
    ['/etc/no-download', '/empty'],
    ['/etc/no-download', '/chunk-empty'],
    ['/spool/fetch-directory', '/empty'],
    ['/spool/fetch-directory', '/chunk-empty'],
  ]) {
    const count = fetchSessions.size;
    await consoleCommand('/spool/bin/fetch -o ' + destination + ' http://10.0.2.2:' + fetchPort + source,
      'fetch: cannot write output ' + destination);
    await consoleCommand('echo $?', '\r\n1\r\n');
    await waitFor('output failure close handshake', () =>
      fetchSessions.size === count + 1 && [...fetchSessions.values()].every(peer => peer.finished));
  }
  await consoleCommand('test ! -e /etc/no-download && test -d /spool/fetch-directory; echo $?', '\r\n0\r\n');
  const resume = '/spool/bin/fetch -r -o /spool/resume-copy http://10.0.2.2:' + fetchPort;
  for (const [path, requests, status] of [
    ['/resume-redirect', 2, 0], ['/resume-whole', 1, 0],
    ['/resume-mismatch', 1, 1], ['/resume-short', 1, 1],
  ]) {
    const count = fetchSessions.size;
    await consoleCommand('head -c 513 /spool/named-copy > /spool/resume-copy', 'at286% ');
    await consoleCommand(resume + path, status ? 'fetch: invalid or incomplete HTTP response' : 'at286% ');
    await consoleCommand('echo $?', '\r\n' + status + '\r\n');
    const encoded = await consoleCommand('uuencode /spool/resume-copy resume', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'resume'), status ? fetchBody.subarray(0, 513) : fetchBody);
    await waitFor('resumed download close handshake', () =>
      fetchSessions.size === count + requests && [...fetchSessions.values()].every(peer => peer.finished));
  }
  await consoleCommand('head -c 32769 /dev/zero > /spool/resume-copy', 'at286% ');
  await consoleCommand(resume + '/resume-wide', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const wideCrc = execFileSync('cksum', { input: fetchResumeWide, encoding: 'ascii' }).trim();
  await consoleCommand('cksum /spool/resume-copy', wideCrc + ' /spool/resume-copy');
  await consoleCommand('rm /spool/resume-copy', 'at286% ');
  assert.doesNotMatch(await consoleCommand('ls -a /spool', 'at286% '), /\.f[a-p]\b/);
  await consoleCommand('write /tmp/fetch-limited retained', 'at286% ');
  for (const path of ['/ram-output', '/chunked']) {
    await consoleCommand('/spool/bin/fetch -o /tmp/fetch-limited http://10.0.2.2:' + fetchPort + path,
      'fetch: cannot write output /tmp/fetch-limited');
    await consoleCommand('echo $?', '\r\n1\r\n');
    await consoleCommand('cat /tmp/fetch-limited', '\r\nretained\r\n');
  }
  await consoleCommand(fetch + '/ram-output > /tmp/fetch-stdout', 'fetch: cannot write standard output');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('wc -c /tmp/fetch-stdout', '\r\n511 /tmp/fetch-stdout\r\n');
  await consoleCommand('head -c 128 /spool/named-copy > /tmp/fetch-resume', 'at286% ');
  await consoleCommand('/spool/bin/fetch -r -o /tmp/fetch-resume http://10.0.2.2:' + fetchPort + '/resume-ram',
    'fetch: cannot write output /tmp/fetch-resume');
  await consoleCommand('echo $?', '\r\n1\r\n');
  const ramCrc = execFileSync('cksum', { input: fetchBody.subarray(0, 128), encoding: 'ascii' }).trim();
  await consoleCommand('cksum /tmp/fetch-resume', ramCrc + ' /tmp/fetch-resume');
  assert.doesNotMatch(await consoleCommand('ls -a /tmp', 'at286% '), /\.f[a-p]\b/);
  console.log('Passed: fetch identifies inaccessible output paths and removes temporary files after a failed rename.');
  console.log('Passed: fetch reports a full output file and preserves named downloads and resumed prefixes.');
  console.log('Passed: fetch resolved compressed aliases, downloaded exact bodies past 64 KiB, and rejected DNS loops, truncation, and length overflow.');
  console.log('Passed: fetch -s sends HTTP HEAD and prints zero and maximum 32-bit sizes before the connection closes.');
  console.log('Passed: fetch -o publishes exact bytes to a quoted pathname and preserves the earlier file on a short response.');
  console.log('Passed: fetch follows 301, 302, 303, 307 and 308 redirects, preserves GET and HEAD, and stops redirect loops.');
  console.log('Passed: fetch -r resumes through redirects and preserves the prefix after a mismatched or truncated response.');
}

async function checkTcpLoopback() {
  assert.ok(cfBoot && splitShell, 'TCP loopback testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  if (noNic) {
    assert.match(serial, /ne0: no NE2000/);
  } else {
    const net = await consoleCommand('ifconfig ne0', 'ether');
    guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  }
  await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
  await consoleCommand('mkdir /spool/bin', 'at286% ');
  await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/fetch', 'cc: wrote /spool/bin/fetch');
  await consoleCommand('mkdir /spool/www', 'at286% ');
  await consoleCommand('cp /root/README /spool/www/loop.txt', 'at286% ');
  const counters = async () => (await consoleCommand('netstat -s', 'IPv4 packets for TCP'))
    .split('\r\n').filter(line => /Ethernet frames queued|IPv4 packets for TCP/.test(line));
  const loopbackPackets = async () => {
    const text = await consoleCommand('netstat -i', 'Ipkts');
    const row = text.split('\r\n').find(line => line.startsWith('lo0 '));
    assert.ok(row, text);
    assert.equal(row.length, 28);
    return row.trim().split(/\s+/).slice(1).map(Number);
  };
  const before = noNic ? [] : await counters();
  const loopBefore = await loopbackPackets();
  const udp = [
    '#include <sys/socket.h>',
    '#include <unistd.h>',
    'int main(void){char a[16]="\\020\\002\\037\\234\\177\\000\\000\\001"; char b[1]; int fd;',
    'fd=socket(AF_INET,SOCK_DGRAM,0); if(fd<0 || bind(fd,a,16)) return 1;',
    'if(sendto(fd,"x",1,0,a,16)!=1 || recvfrom(fd,b,1,0,0,0)!=1) return 2;',
    'return b[0]!=120 || close(fd);}',
  ];
  for (const [i, line] of udp.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/loop-udp.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/loop-udp /spool/loop-udp.c', 'cc: wrote /spool/loop-udp');
  await consoleCommand('/spool/loop-udp', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const afterUdp = await loopbackPackets();
  assert.deepEqual(afterUdp, loopBefore.map(count => count + 1));
  const fetch = '/spool/bin/fetch -o /spool/loop-copy http://';
  const refused = await consoleCommand('time ' + fetch + '127.0.0.1:8092/', 'fetch: connection or output failed');
  const elapsed = refused.match(/\r\nreal ([0-9.]+)\r\n/);
  assert.ok(elapsed && Number(elapsed[1]) < 2, refused);
  await consoleCommand('echo $?', '\r\n1\r\n');
  for (const host of noNic ? ['127.0.0.1'] : ['127.0.0.1', '10.0.2.15']) {
    await consoleCommand(fetch + host + '/loop.txt', 'at286% ');
    await consoleCommand('echo $?', '\r\n0\r\n');
    await consoleCommand('cmp /root/README /spool/loop-copy', 'at286% ');
    await consoleCommand('echo $?', '\r\n0\r\n');
  }
  if (!noNic) assert.deepEqual(await counters(), before);
  await consoleCommand('sleep 1', 'at286% ');
  const lines = [
    '#include <sys/socket.h>',
    '#include <string.h>',
    '#include <unistd.h>',
    'int main(void){char addr[16]; char peer[16]; char request[128]; int len[1], fd, child, n;',
    'char *reply="HTTP/1.0 200 OK\\r\\nContent-Length: 6\\r\\n\\r\\nlocal\\n";',
    'fd=socket(AF_INET,SOCK_STREAM,0); if(fd<3) {puts("no TCP slot for listener"); return 31;}',
    'memset(addr,0,16); addr[0]=16; addr[1]=AF_INET; addr[2]=31; addr[3]=155; addr[4]=127; addr[7]=1;',
    'if(bind(fd,addr,16) || listen(fd,1)) {puts("loopback bind or listen failed"); return 32;}',
    'puts("loopback listener ready");',
    'len[0]=16; child=accept(fd,peer,len); if(child<3 || len[0]!=16 || peer[4]!=127 || peer[7]!=1) return 33;',
    'n=read(child,request,128); if(n<4 || strncmp(request,"GET ",4)) return 34;',
    'if(write(child,reply,strlen(reply))!=strlen(reply) || shutdown(child,SHUT_WR)) return 35;',
    'return close(child) || close(fd);}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/loop-listen.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/loop-listen /spool/loop-listen.c', 'cc: wrote /spool/loop-listen');
  const start = serial.length;
  qemu.stdin.write('/spool/loop-listen &\r');
  await waitFor('local listener', () => serial.slice(start).includes('loopback listener ready\r\n'));
  const pid = serial.slice(start).match(/started PID (\d+)/)[1];
  await consoleCommand('netstat', '127.0.0.1.8091');
  if (!noNic) {
    const external = newClient(42000, 8091);
    tcp(external, 2);
    await new Promise(resolve => setTimeout(resolve, 250));
    assert.equal(external.guestSequence, undefined, 'A loopback listener accepted a LAN connection');
  }
  await consoleCommand(fetch + '127.0.0.1:8091/', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('cat /spool/loop-copy', '\r\nlocal\r\n');
  await consoleCommand('wait ' + pid, 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const loopAfter = await loopbackPackets();
  assert.ok(loopAfter[0] > afterUdp[0] && loopAfter[1] > afterUdp[1]);
  console.log('Passed: localhost TCP fetches CF files and reaches a loopback-only listener ' +
    (noNic ? 'with no Ethernet card.' : 'without sending Ethernet frames.'));
}

async function checkFinger() {
  assert.ok(cfBoot && splitShell, 'finger testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/inet ([\d.]+)/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  async function query(line, port, request, chunks, answer) {
    outboundPeers.delete(port);
    const start = serial.length;
    qemu.stdin.write(line + ' > /spool/finger-reply\r');
    await waitFor('text query request', () => outboundPeers.get(port)?.terminal.endsWith('\r\n'));
    const peer = outboundPeers.get(port);
    assert.equal(peer.terminal, request);
    for (const [index, chunk] of chunks.entries()) {
      await waitFor('text query receive window', () => peer.window >= chunk.length && peer.acknowledged === peer.sequence);
      const final = index === chunks.length - 1;
      peer.sentFin = final;
      tcp(peer, final ? 25 : 24, chunk);
    }
    await waitFor('text query completion', () => peer.finished && serial.slice(start).endsWith('at286% '));
    await consoleCommand('echo $?', '\r\n0\r\n');
    const encoded = await consoleCommand('uuencode /spool/finger-reply FINGER', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'FINGER'), answer);
  }

  const header = Buffer.from('Login: games\tName: Games Account\r\n');
  const body = Buffer.from('Playing at the console.\r\n'.repeat(20));
  await query('finger -l games@10.0.2.2', fingerServicePort, '/W games\r\n',
    [header, body, Buffer.from([27, 155, 13, 10])],
    Buffer.concat([header, body, Buffer.from('??\r\n')]));
  const users = Buffer.from('games\r\nguest\r\n');
  await query('finger -ls @Archive.Test:' + fingerTestPort, fingerTestPort, '\r\n', [users], users);
  assert.ok(nativeDnsNames.includes('archive.test'));
  await consoleCommand('finger guest@10.0.2.2:65536', 'usage: finger');
  await consoleCommand('echo $?', '\r\n2\r\n');
  console.log('Passed: finger sends exact named and empty requests, resolves IPv4 names, and streams printable replies.');
  const registry = [Buffer.from('domain: org\r\n'), Buffer.from('source: demo\r\n')];
  await query('whois org', whoisServicePort, 'org\r\n', registry, Buffer.concat(registry));
  await query('whois -h Archive.Test -p ' + whoisTestPort + ' example test',
    whoisTestPort, 'example test\r\n', registry, Buffer.concat(registry));
  assert.ok(nativeDnsNames.includes('whois.iana.org'));
  for (const [option, name] of [['-a', 'whois.arin.net'], ['-A', 'whois.apnic.net'], ['-r', 'whois.ripe.net']]) {
    await query('whois ' + option + ' -- -q sources', whoisServicePort, '-q sources\r\n',
      registry, Buffer.concat(registry));
    assert.equal(nativeDnsNames.at(-1), name);
  }
  await consoleCommand('whois -p 65536 org', 'usage: whois');
  await consoleCommand('echo $?', '\r\n2\r\n');
  await consoleCommand('whois ' + 'a'.repeat(64) + ' ' + 'b'.repeat(64), 'usage: whois');
  await consoleCommand('echo $?', '\r\n2\r\n');
  console.log('Passed: whois selects registry hosts, joins query arguments, and streams replies until EOF.');
}

async function checkFtpGet() {
  assert.ok(cfBoot && splitShell, 'ftpget testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestIp.set(net.match(/inet ([\d.]+)/)[1].split('.').map(Number));
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  if (testFtpGet === 'build') {
    await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
    await consoleCommand('mkdir /spool/bin', 'at286% ');
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/ftpget', 'cc: wrote /spool/bin/ftpget');
    await consoleCommand('cc -o /spool/bin/ftp /usr/src/ports/extra/ftpget.c', 'cc: wrote /spool/bin/ftp');
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/fetch', 'cc: wrote /spool/bin/fetch');
  }
  async function connectFtp(command, passive = {}) {
    outboundPeers.clear();
    const start = serial.length;
    qemu.stdin.write(command + '\r');
    await waitFor('FTP control handshake', () => outboundPeers.get(ftpGetPort)?.window > 0);
    const control = outboundPeers.get(ftpGetPort);
    tcp(control, 24, Buffer.from('220-Welcome to the FTP test\r\n'));
    await waitFor('FTP greeting acknowledgement', () => control.acknowledged === control.sequence);
    tcp(control, 24, Buffer.from('note about the transfer\r\n220 Service ready\r\n'));
    async function reply(command, response) {
      await waitFor(command, () => control.terminal.endsWith(command + '\r\n'));
      tcp(control, 24, Buffer.from(response + '\r\n'));
    }
    await reply('USER anonymous', '331 Password required');
    await reply('PASS anonymous@', '230 Logged in');
    await reply('TYPE I', '200 Binary mode');
    if (passive.sizeOnly) return { start, control, reply };
    await reply('EPSV', passive.extended ?? '500 EPSV not supported');
    if (!passive.extended || passive.fallback) {
      await reply('PASV', '227 Entering Passive Mode (192,0,2,42,180,132)');
    }
    await waitFor('separate FTP data handshake', () => outboundPeers.get(ftpGetData)?.window > 0);
    const data = outboundPeers.get(ftpGetData);
    assert.notEqual(data.serverPort, control.serverPort);
    return { start, control, data, reply };
  }
  for (const [name, body, success] of [
    ['binary file', fetchBody, true], ['interrupted', fetchBody.subarray(0, 23), false],
  ]) {
    const invoke = success ? '/spool/bin/ftp get archive.test.' : '/spool/bin/ftpget 10.0.2.2';
    const passive = success ? { extended: `229 Extended Passive Mode (|||${ftpGetData}|)` } :
      { extended: '229 Extended Passive Mode (|||65536|)', fallback: true };
    const { start, control, data, reply } = await connectFtp(
      `${invoke} ${ftpGetPort} "${name}" > /spool/ftp-recv`, passive);
    await reply('RETR ' + name, '150 Starting binary transfer');
    for (let offset = 0; offset < body.length; offset += 256) {
      const chunk = body.subarray(offset, offset + 256);
      await waitFor('space in the FTP receive queue', () =>
        data.window >= chunk.length && data.acknowledged === data.sequence);
      data.sentFin = offset + chunk.length === body.length;
      tcp(data, data.sentFin ? 25 : 24, chunk);
    }
    await waitFor('client releases the data connection', () => data.finished);
    tcp(control, 24, Buffer.from(success ? '226 Transfer complete\r\n' : '426 Transfer aborted\r\n'));
    await waitFor('FTP completion prompt', () => serial.slice(start).endsWith('at286% '));
    await consoleCommand('echo $?', success ? '\r\n0\r\n' : '\r\n1\r\n');
    const encoded = await consoleCommand('uuencode /spool/ftp-recv ftp-bytes', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'ftp-bytes'), body);
    await waitFor('client closes the FTP control connection', () => control.finished);
    if (success) await consoleCommand('cp /spool/ftp-recv /spool/ftp-send', 'at286% ');
  }
  for (const [mode, path, verb, body] of [
    ['ls', 'pub files', 'NLST pub files', 'readme.txt\r\nsource.tar\r\n'],
    ['dir', '', 'LIST', '-rw-r--r-- 1 root wheel 12 Dec 10 readme.txt\r\n'],
  ]) {
    const { start, control, data, reply } = await connectFtp(
      `/spool/bin/ftp ${mode} 10.0.2.2 ${ftpGetPort} "${path}"`,
      mode === 'ls' ? { extended: `229 Extended Passive Mode (777${ftpGetData}7)` } : {});
    await reply(verb, '150 Opening data connection for listing');
    await waitFor('space in the listing receive queue', () => data.window >= body.length);
    data.sentFin = true;
    tcp(data, 25, Buffer.from(body));
    await waitFor('client releases the listing connection', () => data.finished);
    tcp(control, 24, Buffer.from('226 Transfer complete\r\n'));
    await waitFor('FTP listing completion prompt', () => serial.slice(start).endsWith('at286% '));
    assert.ok(serial.slice(start).includes('\r\n' + body), serial.slice(start));
    await consoleCommand('echo $?', '\r\n0\r\n');
    await waitFor('client closes FTP control after listing', () => control.finished);
  }
  await consoleCommand('true > /spool/ftp-empty', 'at286% ');
  for (const [name, path, body, status, code] of [
    ['uploaded file', 'ftp-send', fetchBody, 0, '226 Transfer complete'],
    ['empty file', 'ftp-empty', Buffer.alloc(0), 0, '226 Transfer complete'],
    ['rejected file', 'ftp-send', fetchBody, 1, '552 Storage allocation exceeded'],
  ]) {
    const { start, control, data, reply } = await connectFtp(
      `/spool/bin/ftp put 10.0.2.2 ${ftpGetPort} "${name}" < /spool/${path}`);
    await reply('STOR ' + name, '150 Starting binary transfer');
    await waitFor('FTP upload completes and sends FIN', () => data.finished);
    assert.deepEqual(Buffer.from(data.terminal, 'latin1'), body);
    tcp(control, 24, Buffer.from(code + '\r\n'));
    await waitFor('FTP upload completion prompt', () => serial.slice(start).endsWith('at286% '));
    await consoleCommand('echo $?', `\r\n${status}\r\n`);
    await waitFor('client closes FTP control after upload', () => control.finished);
  }
  await consoleCommand('/spool/bin/ftpget 10.0.2.2 65536 file', 'usage: ftpget');
  await consoleCommand('echo $?', '\r\n2\r\n');
  assert.deepEqual(nativeDnsNames, ['archive.test', 'mirror.test']);
  console.log('Passed: ftp uses EPSV and falls back to PASV, follows DNS aliases, and verifies listings and binary transfers.');

  const url = 'ftp://10.0.2.2:' + ftpGetPort + '/pub/binary%20file';
  for (const [response, status] of [['213 2051', 0], ['213 2051 extra', 1]]) {
    const { start, control, reply } = await connectFtp('/spool/bin/fetch -s ' + url, { sizeOnly: true });
    await reply('SIZE pub/binary file', response);
    await waitFor('FTP size prompt', () => serial.slice(start).endsWith('at286% '));
    if (!status) assert.match(serial.slice(start), /\r\n2051\r\n/);
    await consoleCommand('echo $?', `\r\n${status}\r\n`);
    await waitFor('client closes FTP control after SIZE', () => control.finished);
  }
  const body = fetchBody.subarray(0, 23);
  for (const [response, status] of [['226 Transfer complete', 0], ['426 Transfer aborted', 1]]) {
    const { start, control, data, reply } = await connectFtp(
      '/spool/bin/fetch -o /spool/ftp-send ' + url);
    await reply('RETR pub/binary file', '150 Starting binary transfer');
    await waitFor('space in the FTP receive queue', () => data.window >= body.length);
    data.sentFin = true;
    tcp(data, 25, status ? Buffer.from('partial') : body);
    await waitFor('client releases the FTP data connection', () => data.finished);
    tcp(control, 24, Buffer.from(response + '\r\n'));
    await waitFor('fetch FTP completion prompt', () => serial.slice(start).endsWith('at286% '));
    await consoleCommand('echo $?', `\r\n${status}\r\n`);
    const encoded = await consoleCommand('uuencode /spool/ftp-send ftp-bytes', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'ftp-bytes'), body);
    await waitFor('client closes FTP control after fetch', () => control.finished);
  }
  console.log('Passed: fetch decodes FTP paths, validates SIZE, and preserves existing output on a failed transfer.');
}

async function checkTraceroute() {
  assert.ok(cfBoot && splitShell, 'traceroute testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  guestIp.set(net.match(/inet ([\d.]+)/)[1].split('.').map(Number));
  await consoleCommand('man traceroute', 'TRACEROUTE(8)');
  await consoleCommand('man 8 traceroute', 'TRACEROUTE(8)');
  let output = await consoleCommand('traceroute -n -q 1 -m 3 Archive.Test', '\r\n 3  10.0.2.2 ');
  assert.ok(output.includes('traceroute to Archive.Test (10.0.2.2), 3 hops max'), output);
  assert.match(output, /\r\n 1  192\.0\.2\.1 \d+ ms\r\n 2  \*\r\n/);
  assert.ok(!output.includes('192.0.2.99'), output);
  assert.deepEqual(nativeDnsNames, ['archive.test']);
  assert.deepEqual(traceTtls, [1, 2, 3]);
  await consoleCommand('echo $?', '\r\n0\r\n');

  traceMode = 'reject';
  output = await consoleCommand('traceroute -q 1 -m 3 192.0.2.9', ' ms !\r\n');
  assert.match(output, /\r\n 1  192\.0\.2\.1 \d+ ms !\r\n/);
  assert.deepEqual(traceTtls, [1, 2, 3, 1]);
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('traceroute -q 1 -m 1 127.0.0.1', '\r\n 1  127.0.0.1 0 ms\r\n');
  traceMode = 'ping';
  await consoleCommand('ping 10.0.2.2', '16 bytes from 10.0.2.2');
  await consoleCommand('ping Archive.Test', '16 bytes from Archive.Test');
  await consoleCommand('ping missing.test', 'net: cannot resolve host');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('tftp files.test get demo.c -', 'int main(void) { return 29; }');
  await consoleCommand('tftp missing.test get demo.c -', 'net: cannot resolve host');
  await consoleCommand('echo $?', '\r\n1\r\n');
  assert.deepEqual(nativeDnsNames, ['archive.test', 'archive.test', 'missing.test', 'files.test', 'missing.test']);
  console.log('Passed: ping and TFTP resolve server names with the default DNS server.');
  console.log('Passed: traceroute increments TTL, ignores mismatched quotes, reports timeouts and unreachable replies, and stops at the destination.');
}

async function checkTelnetClient() {
  assert.ok(cfBoot && splitShell, 'Telnet client testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  await consoleCommand('ifconfig ne0 inet 10.0.2.15 netmask 255.255.255.0', 'at286% ');
  const net = await consoleCommand('ifconfig ne0', 'inet 10.0.2.15');
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  if (testTelnetClient === 'build') {
    await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
    await consoleCommand('mkdir /spool/bin', 'at286% ');
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/telnet', 'cc: wrote /spool/bin/telnet');
  }

  const terminal = await consoleCommand('printenv TERM', 'at286% ');
  const term = terminal.match(/\r\n([\w-]+)\r\n/)?.[1];
  assert.ok(term, terminal);
  const start = serial.length;
  qemu.stdin.write('/spool/bin/telnet Archive.Test ' + telnetPeerPort + '\r');
  await waitFor('Telnet peer banner and prompt', () => serial.slice(start).includes('peer ready\r\nstatus\rprompt: '));
  assert.deepEqual(nativeDnsNames, ['archive.test']);
  const replies = Buffer.from([255, 253, 1, 255, 253, 3, 255, 251, 3, 255, 254, 42,
    255, 251, 24, 255, 250, 24, 0, ...Buffer.from(term.toUpperCase()), 255, 240,
    255, 251, 31, 255, 250, 31, 0, 80, 0, 25, 255, 240]);
  await waitFor('Telnet option replies', () => Buffer.concat(telnetPeer.input).length === replies.length);
  assert.deepEqual(Buffer.concat(telnetPeer.input), replies);

  const inputStart = serial.length;
  qemu.stdin.write('guest\r\n');
  const expected = Buffer.concat([replies, Buffer.from('guest\r\n')]);
  await waitFor('remote receives canonical newline', () => Buffer.concat(telnetPeer.input).length >= expected.length);
  assert.deepEqual(Buffer.concat(telnetPeer.input), expected);
  assert.ok(!serial.slice(inputStart).includes('guest'), 'Remote ECHO did not turn off local echo');

  qemu.stdin.write('\x1d');
  await waitFor('Telnet escape prompt', () => serial.endsWith('telnet> '));
  const commandStart = serial.length;
  qemu.stdin.write('continue\r');
  await waitFor('Telnet command help', () => serial.slice(commandStart).includes('Commands: close, help, quit, status'));
  await waitFor('Telnet command prompt', () => serial.endsWith('telnet> '));
  qemu.stdin.write('status\r\n');
  await waitFor('Telnet connection status', () => serial.slice(commandStart).includes('\r\nConnected.\r\n'));
  await waitFor('Telnet command prompt after CRLF', () => serial.endsWith('telnet> '));
  qemu.stdin.write('\r\nagain\r\n');
  const resumed = Buffer.concat([expected, Buffer.from('again\r\n')]);
  await waitFor('Telnet input resumes on an empty command', () => Buffer.concat(telnetPeer.input).length >= resumed.length);
  assert.deepEqual(Buffer.concat(telnetPeer.input), resumed);
  qemu.stdin.write('\x1d');
  await waitFor('Telnet escape prompt after resuming', () => serial.endsWith('telnet> '));
  qemu.stdin.write('cloX\x08se\r');
  await waitFor('Telnet exits cleanly', () => telnetPeer.finished && serial.endsWith('at286% '));
  assert.deepEqual(Buffer.concat(telnetPeer.input), resumed);
  await consoleCommand('echo $?', '\r\n0\r\n');
  console.log('Passed: outbound Telnet resolves DNS, negotiates terminal settings, and handles status, resume, and close at its escape prompt.');
}

async function checkNc() {
  assert.ok(cfBoot && splitShell, 'nc testing needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  await consoleCommand('ifconfig ne0 inet 10.0.2.15 netmask 255.255.255.0', 'at286% ');
  const net = await consoleCommand('ifconfig ne0', 'ether');
  guestMac = Buffer.from(net.match(/ether ([0-9a-f:]+)/)[1].replaceAll(':', ''), 'hex');
  if (testNc === 'build') {
    await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
    await consoleCommand('mkdir /spool/bin', 'at286% ');
    await consoleCommand('make -f /usr/src/ports/extra/Makefile.cf /spool/bin/nc', 'cc: wrote /spool/bin/nc');
  }
  const lines = [
    'int main(void){char b[128]; int n,i,done=0;',
    'while(done<1537){n=1537-done; if(n>128) n=128;',
    'for(i=0;i<n;i++) b[i]=(done+i)%253; i=write(1,b,n);',
    'if(i<1) return 1; done=done+i;} return 0;}',
  ];
  for (const [i, line] of lines.entries()) {
    await consoleCommand((i ? 'append' : 'write') + ' /spool/mknc.c ' + line, 'at286% ');
  }
  await consoleCommand('cc -o /spool/mknc /spool/mknc.c', 'cc: wrote /spool/mknc');
  await consoleCommand('/spool/mknc > /spool/nc-input', 'at286% ');
  const nc = '/spool/bin/nc 10.0.2.2 ' + ncPort;
  await consoleCommand(nc + ' < /spool/nc-input > /spool/nc-output', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  const encoded = await consoleCommand('uuencode /spool/nc-output NC.BIN', '\r\nend\r\n');
  assert.deepEqual(decodeUu(encoded, 'NC.BIN'), Buffer.concat([ncGreeting, ncBody]));
  const first = [...ncSessions.values()][0];
  assert.deepEqual(Buffer.concat(first.input), ncBody);
  await waitFor('binary connection shutdown', () => first.finished);
  qemu.stdin.write('/spool/bin/nc Archive.Test ' + ncPort + '\r');
  await waitFor('interactive nc connects', () => serial.includes('nc peer ready\r\n'));
  qemu.stdin.write('AZ\x04');
  await waitFor('interactive nc reply after EOF', () => serial.includes('peer: AZ\r\n') &&
    serial.endsWith('at286% '));
  await consoleCommand('echo $?', '\r\n0\r\n');
  assert.equal(ncSessions.size, 2);
  const start = serial.length;
  qemu.stdin.write('/spool/bin/nc -w 3 10.0.2.2 ' + ncPort + '\r');
  await waitFor('nc receives a peer half-close', () => serial.slice(start).includes('nc peer finished sending\r\n'));
  qemu.stdin.write('AFTER\x04');
  await waitFor('nc sends after the peer half-close', () => serial.slice(start).endsWith('at286% '));
  await consoleCommand('echo $?', '\r\n0\r\n');
  assert.equal(Buffer.concat([...ncSessions.values()][2].input).toString(), 'AFTER');
  await consoleCommand('/spool/bin/nc -w 1 10.0.2.2 ' + ncPort + ' < /dev/null', 'nc: idle timeout');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await consoleCommand('/spool/bin/nc -w 33 10.0.2.2 ' + ncPort, 'usage: nc');
  await consoleCommand('echo $?', '\r\n2\r\n');
  await consoleCommand('/spool/bin/nc missing.test ' + ncPort, 'nc: unknown host');
  await consoleCommand('echo $?', '\r\n1\r\n');
  assert.deepEqual(nativeDnsNames, ['archive.test', 'missing.test']);
  await consoleCommand('/spool/bin/nc -l 192.0.2.99 26003', 'nc: connection or I/O failed');
  await consoleCommand('echo $?', '\r\n1\r\n');
  await login(guest, 'guest');
  for (const [address, endpoint, port, peerPort] of [
    ['', '*', 26003, 42000], ['10.0.2.15 ', '10.0.2.15', 26004, 42001],
  ]) {
    qemu.stdin.write(`/spool/bin/nc -l ${address}${port} < /spool/nc-input > /spool/nc-listened\r`);
    const local = `tcp   ${endpoint}.${port}`;
    let listeners;
    for (let attempt = 0; attempt < 20; attempt++) {
      listeners = await command('netstat', 'at286% ');
      if (listeners.includes(local)) break;
    }
    assert.ok(listeners.includes(local), listeners);
    const incoming = newClient(peerPort, port);
    tcp(incoming, 2);
    await waitFor('nc welcomes an inbound connection', () => incoming.guestSequence);
    await waitFor('nc sends CF input to the inbound peer', () => incoming.finished);
    assert.deepEqual(Buffer.from(incoming.terminal, 'latin1'), ncBody);
    tcp(incoming, 25, ncGreeting);
    await waitFor('nc finishes the inbound transfer', () => serial.endsWith('at286% '));
    await consoleCommand('echo $?', '\r\n0\r\n');
    const fromPeer = await consoleCommand('uuencode /spool/nc-listened NC.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(fromPeer, 'NC.BIN'), ncGreeting);
  }
  console.log('Passed: nc resolves hostnames, binds wildcard and specific addresses, and exchanges binary data in both directions.');
  console.log('Passed: nc sends after the peer closes its write side and reports an idle timeout.');
}

async function runTests() {
  await waitFor('local shell', () => serial.includes('at286% '), 9000);
  if (process.env.BSD286_RAM === '16M') assert.match(serial, /15360 KiB/);
  if (process.env.BSD286_MEMORY) {
    assert.match(serial, process.env.BSD286_MEMORY === 'high' ? /arenas mapped above 1 MiB/ : /arenas in conventional memory/);
  }
  if (cfDisk && !(await checkRoot(consoleCommand, serial, cfBoot ? '127.0.0.1 localhost' : undefined))) return;
  await consoleCommand('stty speed', '115200 baud (COM1, 8N1)');
  await consoleCommand('stty speed 9600', '9600 baud (COM1, 8N1)');
  await consoleCommand('stty speed', '9600 baud (COM1, 8N1)');
  await consoleCommand('stty speed 115200', '115200 baud (COM1, 8N1)');
  const dhcpBefore = dhcpMessages;
  await consoleCommand('dhclient', 'inet 10.0.2.25 netmask');
  assert.equal(dhcpMessages - dhcpBefore, 2);
  guestIp[3] = 25;
  arp();
  await waitFor('lease address ARP response', () => guestMac);
  guestMac = undefined;
  await consoleCommand('ifconfig ne0 inet 10.0.2.16', 'inet 10.0.2.16 netmask');
  guestIp[3] = 16;
  arp();
  await waitFor('ARP on the changed address', () => guestMac);
  await consoleCommand('route add default 10.0.2.2', 'at286% ');
  await consoleCommand('netstat -rn', 'default           10.0.2.2');
  await consoleCommand('ping -c 1 192.0.2.40', '16 bytes from 192.0.2.40');
  const replies = await consoleCommand('ping -c 2 192.0.2.40', '16 bytes from 192.0.2.40: icmp_seq=2 time=');
  if (splitShell) {
    assert.match(replies, /--- 192\.0\.2\.40 ping statistics ---\r\n2 packets transmitted, 2 packets received, 0% packet loss/);
    await consoleCommand('ping -c 2 192.0.2.41', '2 packets transmitted, 1 packets received, 50% packet loss');
    await consoleCommand('echo $?', '\r\n0\r\n');
    await consoleCommand('ping -c 1 192.0.2.42', '1 packets transmitted, 0 packets received, 100% packet loss');
    await consoleCommand('echo $?', '\r\n1\r\n');
    await consoleCommand('man 8 ping | head -n 3', 'PING(8)');
  }
  await consoleCommand('ifconfig ne0 inet 10.0.2.15', 'inet 10.0.2.15 netmask');
  guestIp[3] = 15;
  guestMac = undefined;
  arp();
  await waitFor('ARP reply', () => guestMac);
  await login(guest, 'guest');
  await login(games, 'games');
  await login(operator, 'operator');
  await command('stty speed 9600', 'COM1 speed requires the local console');
  if (splitShell) await command('date 2001010000', 'date: could not set RTC');
  await command('ifconfig ne0 inet 10.0.2.20', 'check console access');
  await consoleCommand('ifconfig ne0 inet 10.0.2.20', 'active network sessions');
  if (process.env.BSD286_SAVE_MODE) await testPersistence(process.env.BSD286_SAVE_MODE);
  await checkDescriptors(command, guest, games, splitShell, Boolean(cfDisk));
  await checkWritableFiles(command, guest, games);
  if (splitShell) {
    await command('cat README', '286BSD guest home', guest);
    await command('cat README', '286BSD games home', games);
    await command('cat README', '286BSD operator home', operator);
    await command('cc -o hello hello.c', 'cc: wrote hello', guest);
    await command('./hello', '\r\nHello from the guest home.\r\n', guest);
    await command('rm hello', 'at286% ', guest);
    console.log('Passed: all Telnet accounts have home notes and guest compiles its bundled example.');
    if (cfBoot && process.env.BSD286_CF_DIRS === '1') {
      await checkArithmetic();
      await checkHangman();
      await command('test -f /spool/midnight.z3', 'at286% ', games);
      const hasStory = await command('echo $?', 'at286% ', games);
      if (hasStory.includes('\r\n0\r\n')) {
        const displayed = await command('/spool/bin/zrun /spool/midnight.z3', storyLine, games);
        assert.ok(displayed.includes('\r\n' + storyTitle + '\r\n'), displayed);
        console.log('Passed: the games account runs the packaged Z-machine story over Telnet.');
      }
      await command('test -f /spool/bin/fortune', 'at286% ', games);
      const hasFortune = await command('echo $?', 'at286% ', games);
      if (hasFortune.includes('\r\n0\r\n')) {
        await command('/spool/bin/fortune -l', '\r\nAt midnight the operator wrote the new kernel', games);
        await command('whatis fortune', 'fortune(6) - print a random message', games);
        const short = 'a'.repeat(125);
        const long = 'b'.repeat(102);
        for (const [index, line] of [short, '%', '%', long, '% ' + long].entries()) {
          await command((index ? 'append ' : 'write ') + '/tmp/fortunes ' + line, 'at286% ', games);
        }
        const shortPick = await command('/spool/bin/fortune -s /tmp/fortunes', '\r\n' + short + '\r\n', games);
        assert.ok(!shortPick.includes(long), shortPick);
        const longPick = await command('/spool/bin/fortune -l /tmp/fortunes', '\r\n' + long + '\r\n% ' + long + '\r\n', games);
        assert.ok(!longPick.includes(short), longPick);
        await command('/spool/bin/fortune -sl', 'usage: fortune', games);
        await command('echo $?', '\r\n2\r\n', games);
        await command('rm /tmp/fortunes', 'at286% ', games);
        console.log('Passed: fortune over Telnet handles length filters and separators spanning a read boundary.');
      }
      await command('test -f /spool/bin/morse', 'at286% ', games);
      const hasMorse = await command('echo $?', 'at286% ', games);
      if (hasMorse.includes('\r\n0\r\n')) {
        await command('whatis morse', 'morse(6) - translate text and International Morse code', games);
        const heading = await command('man 6 morse | head -n 1', '\r\nMORSE(6)', games);
        assert.match(heading, /MORSE\(6\) +286BSD Games +MORSE\(6\)/);
        await command("echo 'SOS 286' | /spool/bin/morse -s | /spool/bin/morse -r", '\r\nsos 286\r\n', games);
        console.log('Passed: the games account translates a message through Morse code over Telnet.');
      }
      await command('test -f /spool/bin/mktemp', 'at286% ', games);
      const hasMktemp = await command('echo $?', 'at286% ', games);
      if (hasMktemp.includes('\r\n0\r\n')) {
        const created = await command('/spool/bin/mktemp /spool/wire.XXXXXX /spool/wire.XXXXXX', '\r\n/spool/wire.', games);
        const names = [...created.matchAll(/\r\n(\/spool\/wire\.[0-9a-v]{6})(?=\r\n)/g)].map(match => match[1]);
        assert.equal(names.length, 2, created);
        assert.notEqual(names[0], names[1]);
        for (const name of names) {
          await command('test -f ' + name, 'at286% ', guest);
          await command('echo $?', '\r\n0\r\n', guest);
          await command('rm ' + name, 'at286% ', games);
        }
        await command('T=$(/spool/bin/mktemp -d -t conf)', 'at286% ', games);
        await command('echo $T', '\r\n/usr/tmp/conf.', games);
        await command('test -d "$T"', 'at286% ', games);
        await command('echo $?', '\r\n0\r\n', games);
        await command('rmdir "$T"', 'at286% ', games);
        await command('echo $?', '\r\n0\r\n', games);
        const invalid = await command('/spool/bin/mktemp -q /tmp/bad.XX', 'at286% ', games);
        assert.ok(!invalid.includes('mktemp:'), invalid);
        await command('echo $?', '\r\n1\r\n', games);
        console.log('Passed: mktemp creates distinct spool files and a temporary directory from Telnet and validates templates.');
      }
    }
    await checkWorkingDirectory(command);
    await checkLocalArrays(command);
    await checkForLoops(command);
    await checkFileStatus(command);
    await checkNameMutation(command, process.env.BSD286_CF_DIRS === '1');
  }
  await checkSeek(command, process.env.BSD286_SAVE_MODE === 'write', Boolean(cfDisk), splitShell);
  if (cfBoot) await checkSpoolSessions(command, guest, games, operator, splitShell);
  if (cfBoot && splitShell) await checkTailFollow();
  const release = readFileSync('src/abi.inc', 'utf8').match(/^%define BSD_RELEASE "(\d+\.\d+)"$/m)?.[1];
  assert.ok(release);
  const uname = '286BSD at286 ' + release + ' 286BSD ' + release + ' #0: AT GENERIC i286';
  await command('uname -a', '\r\n' + uname + '\r\n');
  await command('uname -ia', '\r\n' + uname + ' GENERIC\r\n');
  await command('uname -nsm', '\r\n286BSD at286 i286\r\n');
  await command('uname -p', '\r\ni286\r\n');
  await command('uname -o', '\r\n286BSD\r\n');
  await command('uname -r', '\r\n' + release + '\r\n');
  await command('sysctl kern.ostype hw.machine', '\r\nkern.ostype: 286BSD\r\nhw.machine: i286\r\n');
  await command('sysctl -n kern.ident hw.machine_arch', '\r\nGENERIC\r\ni286\r\n');
  const conventional = Number(serial.match(/real memory += (\d+) KiB/)[1]);
  const extended = Number(serial.match(/extended memory = (\d+) KiB/)[1]);
  await command('sysctl -n hw.physmem', '\r\n' + (conventional + extended) * 1024 + '\r\n');
  if (splitShell) {
    assert.match(serial, /cpu0: i386\+, 16-bit protected mode/);
    assert.match(serial, /bios0: model 0x[\da-f]{2}, ROM date /);
    assert.match(serial, /\r\nbios0: floppy [0-4], serial [0-7], parallel [0-3]\r\n/);
    assert.match(serial, /cpu0: PIT estimate unavailable/);
    await command('sysctl -n hw.model hw.clockrate hw.ncpu', '\r\ni386+ AT\r\n0\r\n1\r\n');
    const macAddress = guestMac.toString('hex').match(/../g).join(':');
    const ethernet = 'polled ISA Ethernet, ether ' + macAddress + '\r\n';
    assert.ok(serial.includes(ethernet), serial);
    const bootMessages = await command('dmesg', 'cpu0: PIT estimate unavailable');
    assert.ok(bootMessages.includes(ethernet), bootMessages);
  }
  await command('sysctl -a', 'hw.ncpu: 1');
  await command('host host.test', 'host.test has address 192.0.2.60');
  assert.equal(dnsQueries, 2);
  await command('host missing.test 192.0.2.53', 'no matching IPv4 address');
  await command('host host..test 10.0.2.2', 'usage: host');
  await command('stty size', '\r\n31 111\r\n');
  await command('stty -a', 'terminal xterm-256color');
  if (splitShell) {
    await command('write /tmp/env-probe.c int main(void){puts(getenv("HOME")); puts(getenv("TERM")); return 0;}', 'at286% ');
    await command('cc -o /tmp/env-probe /tmp/env-probe.c', 'cc: wrote /tmp/env-probe');
    await command('/tmp/env-probe', '\r\n/home/guest\r\nxterm-256color\r\n');
    await command('rm /tmp/env-probe', 'at286% ');
    await command('rm /tmp/env-probe.c', 'at286% ');
    console.log('Passed: native programs inherit the Telnet login home and negotiated terminal type.');
  }
  await command('stty size', '\r\n24 80\r\n', games);
  await checkNativeTerminal({ command, consoleCommand, tcp, waitFor, guest, games, splitShell });
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('echo helo\x1b[Dl\r\n'));
  await waitFor('mid-line insertion', () => guest.terminal.includes('\r\nhello\r\n') && guest.terminal.endsWith('at286% '));
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('\x1b[A\r\n'));
  await waitFor('history recall', () => guest.terminal.includes('\r\nhello\r\n') && guest.terminal.endsWith('at286% '));
  if (splitShell) {
    await command('echo first-marker task', '\r\nfirst-marker task\r\n');
    await command('echo second-marker task', '\r\nsecond-marker task\r\n');
    for (const [keys, result] of [
      ['marker\x12', 'echo second-marker task'],
      ['\x12', 'echo first-marker task'],
      ['\x12', ''],
      ['\x1b[B', 'echo second-marker task'],
      ['\x1b[B', 'marker'],
    ]) {
      guest.terminal = '';
      tcp(guest, 24, Buffer.from(keys));
      if (result) await waitFor('history search for ' + result, () => guest.terminal.endsWith(result + '\x1b[K'));
    }
    tcp(guest, 24, Buffer.from('\x12\x12\r\n'));
    await waitFor('run earlier history match', () =>
      guest.terminal.includes('\r\nfirst-marker task\r\n') && guest.terminal.endsWith('at286% '));
    console.log('Passed: Ctrl-R finds older command matches and restores the original draft.');
  }
  guest.terminal = '';
  tcp(guest, 24, Buffer.from([255, 250, 31, 0, 80, 0, 5, 255, 240]));
  tcp(guest, 24, Buffer.from('more /etc/services\r\n'));
  await waitFor('pager prompt', () => guest.terminal.includes('--More--'));
  if (cfBoot && splitShell) {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from(' '));
    await waitFor('memory pager second page', () => guest.terminal.includes('--More--'));
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('b'));
    await waitFor('memory pager first page again', () =>
      guest.terminal.includes('Network services, Internet style') && guest.terminal.includes('--More--'));
  }
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('pager quit', () => guest.terminal.endsWith('at286% '));
  if (cfBoot && splitShell) await checkPagerBack();
  if (cfBoot && splitShell) {
    const pids = new Set();
    for (const client of [guest, games, operator]) {
      const identity = await command('echo "me=$$"', 'at286% ', client);
      pids.add(identity.match(/\r\nme=([1-9][0-9]*)\r\n/)[1]);
    }
    assert.equal(pids.size, 3);
    await command('SHARED_NAME=guest-only', 'at286% ');
    await command('SHARED_NAME=operator-only', 'at286% ', operator);
    const help = await command('help', 'Find a command with apropos KEYWORD. Read about it with man COMMAND.');
    assert.match(help, /\r\nRead your tour with less "\$HOME\/README"\.\r\n/);
    assert.match(help, /\r\nBuild your example with cc -o hello hello\.c, then run \.\/hello\.\r\n/);
    await command('export PUBLIC_NAME="visible value"', 'at286% ');
    const exports = await command('export', '\r\nPUBLIC_NAME=visible value\r\n');
    assert.match(exports, /\r\nHOME=\/home\/guest\r\nPATH=[^\r\n]+\r\nTERM=[^\r\n]+\r\n/);
    assert.doesNotMatch(exports, /\r\n(?:PWD|SHARED_NAME)=/);
    await command('unset PUBLIC_NAME', 'at286% ');
    await command('echo "${SHARED_NAME}"', '\r\nguest-only\r\n');
    await command('echo "${SHARED_NAME}"', '\r\noperator-only\r\n', operator);
    await command('echo "none=${SHARED_NAME}"', '\r\nnone=\r\n', games);
    await command('unset SHARED_NAME', 'at286% ');
    await command('unset SHARED_NAME', 'at286% ', operator);
    console.log('Passed: simultaneous Telnet shells have distinct PIDs and private variables.');

    await command('write /tmp/dot-guest . /tmp/dot-leaf ; echo guest-resumed', 'at286% ');
    await command('write /tmp/dot-games . /tmp/dot-leaf ; echo games-resumed', 'at286% ');
    await command('write /tmp/dot-leaf sleep 1', 'at286% ');
    await Promise.all([
      command('sh /tmp/dot-guest', '\r\nguest-resumed\r\n', guest),
      command('sh /tmp/dot-games', '\r\ngames-resumed\r\n', games),
    ]);
    await command('rm /tmp/dot-guest /tmp/dot-games /tmp/dot-leaf', 'at286% ');
    console.log('Passed: concurrent Telnet scripts resume their own frames after sourcing a shared file.');
  }
  async function edit(line, expected, prompt = '* ') {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from(line + '\r\n'));
    await waitFor('ed ' + line, () => guest.terminal.includes(expected) && guest.terminal.endsWith(prompt));
  }
  await edit('ed /tmp/edit', '* ');
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('a\r\nfirst\r\nsecond\r\n.\r\n'));
  await waitFor('ed append', () => guest.terminal.endsWith('* '));
  await edit('/first/', '\r\nfirst\r\n');
  await edit('/econd/n', '\r\n2\tsecond\r\n');
  await edit('/missing/', '\r\n?\r\n');
  await edit('n', '\r\n2\tsecond\r\n');
  await edit('1p', '\r\nfirst\r\n');
  await edit('2d', '* ');
  await edit('wq', '\r\n7\r\n', 'at286% ');
  await command('cat /tmp/edit', '\r\nfirst\r\n', games);
  await command('rm /tmp/edit', 'at286% ');
  await checkScreenEditor({ command, tcp, waitFor, guest, games, splitShell });
  if (cfBoot && splitShell) {
    await command('write /tmp/pico-notes before needle after', 'at286% ');
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('edit -p /tmp/pico-notes\r\n'));
    await waitFor('Pico keyboard shortcuts', () => guest.terminal.includes('Ctrl-O Save  Ctrl-X Exit  Ctrl-W Find'));
    tcp(guest, 24, Buffer.from('\x17needle\r'));
    await waitFor('Pico search match', () => guest.terminal.includes('Found'));
    tcp(guest, 24, Buffer.from('X\x0f'));
    await waitFor('Pico save', () => guest.terminal.includes('Saved'));
    tcp(guest, 24, Buffer.from('\x18'));
    await waitFor('Pico exit', () => guest.terminal.endsWith('at286% '));
    await command('cat /tmp/pico-notes', '\r\nbefore Xneedle after\r\n');
    await command('rm /tmp/pico-notes', 'at286% ');
    console.log('Passed: Pico shortcuts search, edit, and save over Telnet.');
    await command('write /tmp/vi-motion target first', 'at286% ');
    await command('append /tmp/vi-motion target last', 'at286% ');
    await command('append /tmp/vi-motion footer', 'at286% ');
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('vi /tmp/vi-motion\r\n'));
    await waitFor('vi normal mode', () => guest.terminal.includes('Normal  i Insert'));
    tcp(guest, 24, Buffer.from('G?target\riX-\x1bniY-\x1b:wq\r'));
    await waitFor('vi saved from Telnet', () => guest.terminal.endsWith('at286% '));
    await command('cat /tmp/vi-motion', '\r\nY-target first\r\nX-target last\r\nfooter\r\n');
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('vi /tmp/vi-motion\r\n'));
    await waitFor('vi normal mode', () => guest.terminal.includes('Normal  i Insert'));
    tcp(guest, 24, Buffer.from('GyyP:wq\r'));
    await waitFor('vi saved after putting a line', () => guest.terminal.endsWith('at286% '));
    await command('cat /tmp/vi-motion', '\r\nY-target first\r\nX-target last\r\nfooter\r\nfooter\r\n');
    await command('rm /tmp/vi-motion', 'at286% ');
    console.log('Passed: vi searches backwards, yanks and puts a line, and saves over Telnet.');
  }
  await command('tty', '/dev/ttyp0');
  await command('tty', '/dev/ttyp1', games);
  await command('tty', '/dev/ttyp2', operator);
  await command('id', 'uid=7(games) gid=13(games)', games);
  if (splitShell) {
    await command('id -un', '\r\ngames\r\n', games);
    await command('groups', '\r\ngames\r\n', games);
  }
  await command('who', 'operator\tttyp2');
  if (splitShell) {
    const self = await command('who -H am i', 'operator\tttyp2', operator);
    assert.match(self, /USER\tTTY\tLOGIN \(UTC\)/);
    assert.match(self, /operator\tttyp2\t\d{4}-\d{2}-\d{2} \d{2}:\d{2}/);
    assert.doesNotMatch(self, /(?:root|guest|games)\ttty/);
  }
  const liveHistory = await command('last', 'still logged in');
  if (splitShell) {
    const loginRow = /(?:root\tttyv0|guest\tttyp0)\t\d{4}-\d{2}-\d{2} \d{2}:\d{2} - still logged in/g;
    assert.equal([...liveHistory.matchAll(loginRow)].length, 2, liveHistory);
    const selected = await command('last root games', 'games\tttyp1');
    assert.match(selected, /root\tttyv0/);
    assert.doesNotMatch(selected, /(?:guest|operator)\ttty/);
    const limited = await command('last -n 1 root games', 'games\tttyp1');
    assert.doesNotMatch(limited, /(?:root|guest|operator)\ttty/);
  } else {
    assert.match(liveHistory, /root\tttyv0\t0 - still logged in/);
    assert.match(liveHistory, /guest\tttyp0\t\d+ - still logged in/);
  }
  await command('users', 'root guest games operator');
  const sessionSummary = await command('w', 'WHAT');
  const sessions = await command('w -h', 'operator\tttyp2');
  if (splitShell) {
    assert.match(sessionSummary, /4 users, load averages:/);
    assert.match(sessions, /\r\noperator\tttyp2\t10\.0\.2\.2\t\d\d:\d\d\t\d+\tidle\r\n/);
    assert.match(sessions, /\r\nguest\tttyp0\t10\.0\.2\.2\t\d\d:\d\d\t\d+\tw -h\r\n/);
    const byOperator = await command('w -h operator', 'operator\tttyp2');
    assert.doesNotMatch(byOperator, /WHAT|load averages:|(?:root|guest|games)\ttty/);
    const byRoot = await command('w -h root', 'root\tttyv0');
    assert.match(byRoot, /\r\nroot\tttyv0\t-\t\d\d:\d\d\t\d+\tidle\r\n/);
    assert.doesNotMatch(byRoot, /WHAT|load averages:|(?:operator|guest|games)\ttty/);
  }
  assert.match(await command('date', 'at286% '), /\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}/);
  if (splitShell) {
    const cpuSummary = output => [...output.matchAll(/CPU: (\d+)% user, (\d+)% system, (\d+)% idle/g)].map(row => {
      const [user, system, idle] = row.slice(1).map(Number);
      assert.equal(user + system + idle, 100);
      return { user, system, idle };
    });
    const memorySummary = output => {
      const memory = output.match(/Mem: (\d+)K total, (\d+)K resident, (\d+)K free in arenas\r\n +(\d+)K kernel, (\d+)K reserved, (\d+)K unmanaged/);
      assert.ok(memory, output);
      const [total, resident, free, kernel, reserved, unmanaged] = memory.slice(1).map(Number);
      assert.equal(resident + free + kernel + reserved + unmanaged, total);
      return free;
    };
    const snapshot = await command('top -b', 'USERNAME STATE');
    assert.match(snapshot, /4 processes: [1-4] running/);
    assert.equal(memorySummary(snapshot), 30);
    assert.match(snapshot, /\r\n\s+1 root\s+(?:RUN|SLEEP)\s+\d+K\s+\d+K\s+\d+:\d{2}\s+\d+% \/bin\/sh/);
    const lines = snapshot.split('\r\n');
    const heading = lines.find(line => line.includes('PID USERNAME STATE'));
    const rootRow = lines.find(line => /^ +1 root /.test(line));
    const columns = [...heading.matchAll(/\S+/g)];
    const fields = [...rootRow.matchAll(/\S+/g)];
    for (const [index, [name]] of columns.entries()) {
      const column = columns[index];
      const field = fields[index];
      if (['PID', 'SIZE', 'RES', 'TIME', 'CPU'].includes(name)) {
        assert.equal(field.index + field[0].length, column.index + name.length, name);
      } else {
        assert.equal(field.index, column.index, name);
      }
    }
    const piped = await command("top | grep 'processes:'", 'at286% ');
    assert.match(piped, /\r\n4 processes: [1-4] running/);
    assert.doesNotMatch(piped, /\x1b/);
    const batch = await command('top -b -d2 -s 1', 'at286% ');
    assert.equal((batch.match(/ processes: /g) || []).length, 2);
    assert.doesNotMatch(batch, /\x1b/);
    assert.ok(cpuSummary(batch).some(sample => sample.idle > 0), batch);
    const rows = /\r\n +\d+ \w+ +\w+ +\d+K/g;
    assert.equal((await command('top -b 1', 'USERNAME STATE')).match(rows)?.length, 1);
    assert.doesNotMatch(await command('top -b 0', '4 processes:'), rows);
    const started = await command('sleep 30 &', 'started PID ');
    const [, pid] = started.match(/started PID (\d+)/);
    const asleep = /\r\n +\d+ guest +SLEEP +[^\r\n]* sleep\r\n/;
    assert.match(await command('top -b', '5 processes:'), asleep);
    assert.doesNotMatch(await command('top -b -I', '5 processes:'), asleep);
    await command('kill ' + pid, 'at286% ');
    await command('wait ' + pid, 'at286% ');
    const busy = await command('spin', 'started PID ');
    const [, busyPid] = busy.match(/started PID (\d+)/);
    const busySamples = await command('top -b -d2 -s 1', 'at286% ');
    assert.ok(cpuSummary(busySamples).some(sample => sample.user > 0), busySamples);
    assert.equal(memorySummary(busySamples), 22);
    await command('kill ' + busyPid, 'at286% ');
    await command('wait ' + busyPid, 'at286% ');
    await command('top -d 0', 'usage: top');
    await command('echo $?', '\r\n1\r\n');
    console.log('Passed: top accounts for idle and busy ticks, balances memory totals, and honors batch, row, and idle filters.');
  } else {
    await command('top -b', 'TICKS');
  }
  await command('vmstat', 'bios(K)');
  if (splitShell) {
    const first = await command('vmstat -i', 'irq0: attimer0');
    const [, ticks] = first.match(/irq0: attimer0\t0x20\t(\d+)\t100\r\n/);
    const totals = await command('vmstat -s', 'ATA transfer errors');
    assert.match(totals, /\r\n\d+ clock interrupts\r\n\d+ context switches\r\n\d+ system calls\r\n/);
  assert.match(totals, /\r\n\d+ ne0 overruns\r\n/);
    assert.match(totals, /\r\n\d+ ATA sectors read\r\n\d+ ATA sectors written\r\n\d+ ATA transfer errors\r\n/);
    const calls = Number(totals.match(/\r\n(\d+) system calls\r\n/)[1]);
    await command('sleep 1', 'at286% ');
    const second = await command('vmstat -i', 'irq0: attimer0');
    const [, later] = second.match(/irq0: attimer0\t0x20\t(\d+)\t100\r\n/);
    assert.ok(Number(later) > Number(ticks));
    const updated = await command('vmstat -s', 'ATA transfer errors');
    assert.ok(Number(updated.match(/\r\n(\d+) system calls\r\n/)[1]) > calls);
    await command('vmstat -invalid', 'usage: vmstat [-i | -s]');
  }
  await command('file /bin/ls', '286BSD system utility');
  const finds = await command(splitShell ? "find /usr/bin -name 'c*'" : 'find /usr/bin -name c*',
    '\r\n/usr/bin/cksum\r\n', guest, 10000);
  assert.ok(finds.includes('\r\n/usr/bin/cc\r\n'));
  assert.ok(!finds.includes('\r\n/usr/bin/who\r\n'));
  await command('basename ../folder/hello.c .c', '\r\nhello\r\n');
  await command('dirname folder/hello.c', '\r\nfolder\r\n');
  await command(splitShell ? 'ca\t/etc/prot\t' : 'cat /etc/protocols', 'transmission control protocol');
  operator.terminal = '';
  tcp(operator, 24, Buffer.from(splitShell ? 'top -s 10\r\n' : 'top\r\n'));
  await waitFor('interactive top', () => operator.terminal.includes(splitShell ? 'USERNAME STATE' : 'TICKS'));
  if (splitShell) {
    operator.terminal = '';
    tcp(operator, 24, Buffer.from('i'));
    await waitFor('top idle toggle refresh', () => operator.terminal.includes('USERNAME STATE'), 1000);
  }
  tcp(operator, 24, Buffer.from('q'));
  await waitFor('quit top', () => operator.terminal.endsWith('at286% '));
  await command('netstat', '10.0.2.2.32002');
  await command('netstat -an', 'tcp   *.21');
  if (splitShell) {
    await command('netstat -a -n', 'tcp   *.21');
    await command('netstat -na', 'tcp   *.21');
    await command('netstat -n -r', '10.0.2.0/24');
    await command('netstat -nr', '10.0.2.0/24');
    await command('netstat -in', 'Ipkts');
    await command('netstat -ir', 'usage: netstat');
    await command('echo $?', '\r\n1\r\n');
  }
  const loopback = await command('ifconfig lo0', 'inet 127.0.0.1');
  assert.ok(!loopback.includes('ne0'));
  await testFtp();
  await testTftp();
  await tftpClient.check(command, guest, splitShell);
  for (let index = 0; index < 9; index++) await command('touch /tmp/slot' + index, 'at286% ');
  await command('ls /tmp', 'slot8', games);
  for (let index = 0; index < 9; index++) await command('rm /tmp/slot' + index, 'at286% ');
  if (process.env.BSD286_SWAP || cfDisk) await checkSwap(command, consoleCommand, guest, games, operator, cfDisk);
  await command('netstat -rn', '10.0.2.0/24');
  const interfaces = await command('netstat -i', 'Ipkts');
  assert.match(interfaces, /\r\nne0 +\d+ +\d+\r\n/);
  await command('ifconfig', 'ether 52:54:00:12:34:56');
  await command('arp -a', '10.0.2.2 at 52:54:00:aa:bb:cc');
  await command('ping -c 1 gateway', '16 bytes from gateway');
  const counter = (report, label) => {
    const line = report.split('\r\n').find((text) => text.endsWith(' ' + label));
    assert.match(line ?? '', /^\s+\d+ /, report);
    return Number.parseInt(line.trimStart(), 10);
  };
  let previousIcmp;
  if (splitShell) {
    const stats = await consoleCommand('netstat -s', 'IPv4 packets for ICMP');
    previousIcmp = counter(stats, 'IPv4 packets for ICMP');
    assert.ok(counter(stats, 'Ethernet frames received') >= counter(stats, 'IPv4 packets accepted'));
    assert.ok(counter(stats, 'Ethernet frames queued') > 0);
    assert.ok(counter(stats, 'IPv4 packets for TCP') > 0);
    assert.ok(counter(stats, 'IPv4 packets for UDP') > 0);
  }
  const echo = Buffer.alloc(16);
  echo[0] = 8;
  echo.writeUInt16BE(0x1234, 4);
  sendIcmp(echo);
  await waitFor('ICMP echo reply', () => echoReply);
  if (splitShell) {
    const stats = await consoleCommand('netstat -s', 'IPv4 packets for ICMP');
    assert.ok(counter(stats, 'IPv4 packets for ICMP') > previousIcmp);
    console.log('Passed: netstat reports interface and protocol counters that advance with live server traffic.');
  }
  const bootLog = await command('dmesg', 'atkbdc0: AT keyboard at 0x60/0x64');
  if (splitShell) {
    assert.match(bootLog, /\r\nbios0: floppy [0-4], serial [0-7], parallel [0-3]\r\n/);
    assert.match(bootLog, /\r\nnpx0: (?:80287-compatible math coprocessor|no coprocessor) \(BIOS\)\r\n/);
  }
  await command('logger an operator was here', 'at286% ', operator);
  await command('cat /var/log/messages', 'operator: an operator was here');
  const lastLog = await command('tail -n 1 /var/log/messages', 'operator: an operator was here');
  assert.ok(!lastLog.includes('kernel: 286BSD started'));
  const broadcast = 'Broadcast: all ttys accounted for';
  const wallConsoleStart = serial.length;
  await command('wall all ttys accounted for', broadcast, operator);
  await waitFor('wall delivery to the console and other logins', () =>
    serial.slice(wallConsoleStart).includes(broadcast) &&
    guest.terminal.includes(broadcast) && games.terminal.includes(broadcast));
  const logAfterWall = await command('tail -n 1 /var/log/messages', 'operator: an operator was here');
  assert.ok(!logAfterWall.includes(broadcast));
  await command('pwd', '/home/guest');
  await command(splitShell ? '/bin/ls -1 /' : '/bin/ls /', '\r\nbin\r\ndev\r\netc\r\n');
  await command('ls /usr/include', 'stdio.h');
  await command('cat /etc/passwd', 'guest:*:1000:1000');
  const archive = await command('ar t /lib/libc.a', 'atoi.o');
  for (const member of ['puts.o', 'putchar.o', 'strlen.o']) assert.ok(archive.includes(member));
  const filtered = await command('ls /bin | grep uname', '\r\nuname\r\nat286% ');
  assert.ok(!filtered.includes('\r\ncat\r\n'));
  await command('dmesg | grep atkbdc0 > /tmp/bootlog', 'at286% ');
  await command('cat /tmp/bootlog', 'atkbdc0: AT keyboard at 0x60/0x64', games);
  await command('echo lab >> /tmp/bootlog', 'at286% ');
  await command('tail -n 1 /tmp/bootlog', '\r\nlab\r\nat286% ');
  await command('rm /tmp/bootlog', 'at286% ');
  await command('mkdir sample', 'at286% ');
  await command('cd sample', 'at286% ');
  await command('pwd', '/home/guest/sample');
  await command('write one first', 'at286% ');
  await command('append one second', 'at286% ');
  await command('head -n 1 one', '\r\nfirst\r\nat286% ');
  await command('tail -n 1 one', '\r\nsecond\r\nat286% ');
  await command('grep second one', '\r\nsecond\r\nat286% ');
  await command('test -f one', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('[ -d /etc ]', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('rev one', '\r\ntsrif\r\ndnoces\r\n');
  await command('cut -c 2-4 one', '\r\nirs\r\neco\r\n');
  await command('cat one | tr a-z A-Z', '\r\nFIRST\r\nSECOND\r\n');
  await command('sed s/first/third/ one', '\r\nthird\r\nsecond\r\n');
  await command('sort -r one', '\r\nsecond\r\nfirst\r\n');
  await command('write extra repeated', 'at286% ');
  await command('append extra repeated', 'at286% ');
  await command('append extra once', 'at286% ');
  await command('uniq extra', '\r\nrepeated\r\nonce\r\nat286% ');
  await command('cat extra | uniq -c', '\r\n   2 repeated\r\n   1 once\r\nat286% ');
  await command('uniq -d extra', '\r\nrepeated\r\nat286% ');
  await command('uniq -u extra', '\r\nonce\r\nat286% ');
  await command('cat extra | sort | uniq -c | head -n 2', '\r\n   1 once\r\n   2 repeated\r\nat286% ');
  await command('sort < extra | uniq | wc -l > /tmp/pipe-count', 'at286% ');
  await command('cat /tmp/pipe-count', '\r\n2\r\nat286% ');
  await command('rm /tmp/pipe-count', 'at286% ');
  const pipeLimit = splitShell ? 8 : 4;
  const pipeLimitName = splitShell ? 'eight' : 'four';
  await command('cat extra' + ' | cat'.repeat(pipeLimit), `up to ${pipeLimitName} pipeline commands`);
  await command('echo saved | tee extra', '\r\nsaved\r\nat286% ');
  await command('cat extra', '\r\nsaved\r\nat286% ');
  await command('sum extra', '1 extra');
  await command('rm extra', 'at286% ');
  await command('cp one two', 'at286% ');
  await command('cmp one two', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('mv two three', 'at286% ');
  await command('cat three', 'second');
  await command('cat sample/one', 'No such file', games);
  await command('rm one', 'at286% ');
  await command('rm three', 'at286% ');
  await command('cd ..', 'at286% ');
  await command('rmdir sample', 'at286% ');
  await command('mkdir /tmp/shared', 'at286% ');
  await command('write /tmp/shared/news a message from guest', 'at286% ');
  await command('cat /tmp/shared/news', 'a message from guest', games);
  await command('append /tmp/shared/news operator was here', 'at286% ', operator);
  await command('tail -n 1 /tmp/shared/news', 'operator was here', guest);
  await command('mv /tmp/shared/news local', 'cross-device');
  await command('cat local', 'No such file');
  await command('rm /tmp/shared/news', 'at286% ', games);
  await command('rmdir /tmp/shared', 'at286% ', operator);
  await command('cat /tmp/shared/news', 'No such file');
  assert.ok(!(await command((splitShell ? 'ls -1' : 'ls') + ' /tmp', 'at286% ')).includes('\r\nshared\r\n'));
  const spinPid = await startJob(command, 'spin');
  await command('ps', String(spinPid).padStart(3) + ' ttyp0 R    spin');
  await command('stop ' + spinPid, 'at286% ');
  await command('jobs', spinPid + ' ttyp0 T    spin');
  await command('bg ' + spinPid, 'at286% ');
  await command('jobs', spinPid + ' ttyp0 R    spin');
  await command('kill ' + spinPid, 'no such job', games);
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('fg ' + spinPid + '\r\n'));
  await waitFor('foreground entry', () => guest.terminal.includes('fg ' + spinPid + '\r\n'));
  tcp(guest, 24, Buffer.from([255, 237]));
  await waitFor('Telnet suspend', () => guest.terminal.includes('Stopped') && guest.terminal.endsWith('at286% '));
  await command('bg ' + spinPid, 'at286% ');
  qemu.stdin.write('ps\r');
  await waitFor('live local shell alongside Telnet and CPU-bound process', () =>
    serial.includes('  1 ttyv0 R') && serial.includes('  2 ttyp0 R') && serial.includes(String(spinPid).padStart(3) + ' ttyp0 R'));
  await command('kill ' + spinPid, 'at286% ');
  await command('wait ' + spinPid, 'at286% ');
  await command('write notes Hello', 'at286% ');
  await command('append notes from the AT', 'at286% ');
  await command('cat notes', '\r\nHello\r\nfrom the AT\r\n');
  await command('wc notes', '\r\n2 4 20 notes\r\n');
  await command('wc -l notes', '\r\n2 notes\r\n');
  await command('grep -in HELLO notes', '\r\n1:Hello\r\n');
  await command('grep -v Hello notes', '\r\nfrom the AT\r\n');
  await command('which cc', '/usr/bin/cc');
  await command('reboot', 'halt/reboot: check console, disk or keyboard');
  await command('echo echo hello from sh > hello.sh', 'at286% ');
  await command('sh hello.sh', '\r\nhello from sh\r\nat286% ');
  await command('sh -c echo from sh -c', '\r\nfrom sh -c\r\nat286% ');
  if (splitShell) {
    await command('sh -x -c echo trace over Telnet > /tmp/trace-out', '\r\n+ echo trace over Telnet\r\n');
    const redirected = await command('cat /tmp/trace-out', '\r\ntrace over Telnet\r\n');
    assert.ok(!redirected.includes('+ echo'), redirected);
    await command('rm /tmp/trace-out', 'at286% ');
    console.log('Passed: sh -x sends its trace over Telnet separately from redirected stdout.');
    await command('[ -t 0 ] && echo tty', '\r\ntty\r\n');
    await command('echo retry | test -t 0', 'at286% ');
    await command('echo $?', '\r\n1\r\n');
    await command('test -t 2 > /dev/null 2>&1', 'at286% ');
    await command('echo $?', '\r\n1\r\n');
    console.log('Passed: test -t distinguishes the Telnet terminal from redirected streams.');
  }
  await command('rm hello.sh', 'at286% ');
  const testMakefile = splitShell ? 'BSDmakefile' : 'Makefile';
  await command('write tiny.c int main(void) { return 27; }', 'at286% ');
  await command('write ' + testMakefile + ' tinymk: tiny.c', 'at286% ');
  await command('make', 'cc: wrote tinymk');
  await command('./tinymk', 'at286% ');
  await command('echo $?', '\r\n27\r\n');
  await command('rm tinymk', 'at286% ');
  await command('make -f ' + testMakefile + ' tinymk', 'cc: wrote tinymk');
  await command('write mkgen.c int main() { puts("tinymk:"); putchar(\'\\t\'); puts("@cc -o tinymk tiny.c");', 'at286% ');
  await command('append mkgen.c putchar(\'\\t\'); puts("@echo recipe ran"); return 0; }', 'at286% ');
  await command('cc mkgen.c', 'bytes of 80286 code');
  await command('./a.out > ' + testMakefile, 'at286% ');
  await command('rm tinymk', 'at286% ');
  await command('make', '\r\ncc: wrote tinymk\r\nrecipe ran\r\n');
  await command('rm mkgen.c', 'at286% ');
  await command('rm tinymk', 'at286% ');
  await command('rm tiny.c', 'at286% ');
  await command('rm ' + testMakefile, 'at286% ');
  await command('write answer.s jmp start', 'at286% ');
  await command('append answer.s result:', 'at286% ');
  await command('append answer.s mov ax, 37', 'at286% ');
  await command('append answer.s inc ax', 'at286% ');
  await command('append answer.s push ax', 'at286% ');
  await command('append answer.s mov ax, 0', 'at286% ');
  await command('append answer.s pop ax', 'at286% ');
  await command('append answer.s sub ax, 1', 'at286% ');
  await command('append answer.s ret', 'at286% ');
  await command('append answer.s start:', 'at286% ');
  await command('append answer.s call result', 'at286% ');
  await command('append answer.s cmp ax, 37', 'at286% ');
  await command('append answer.s jz done', 'at286% ');
  await command('append answer.s mov ax, 0', 'at286% ');
  await command('append answer.s done:', 'at286% ');
  await command('append answer.s ret', 'at286% ');
  await command('as -o asmanswer answer.s', 'as: wrote asmanswer');
  await command('objdump -d asmanswer', 'mov ax, 0x0025');
  await command('./asmanswer', 'at286% ');
  await command('echo $?', '\r\n37\r\n');
  await command('write ' + testMakefile + ' asmanswer: answer.s', 'at286% ');
  await command('rm asmanswer', 'at286% ');
  await command('make asmanswer', 'as: wrote asmanswer');
  await command('write answer.s jmp missing', 'at286% ');
  await command('as -o asmanswer answer.s', 'invalid instruction');
  await command('./asmanswer', 'at286% ');
  await command('echo $?', '\r\n37\r\n');
  await command('rm ' + testMakefile, 'at286% ');
  await command('rm answer.s', 'at286% ');
  await command('rm asmanswer', 'at286% ');
  await command('sleep 0', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('write demo.c #include <stdio.h>', 'at286% ');
  await command('append demo.c int main(void) {', 'at286% ');
  await command('append demo.c puts("Hello from i286");', 'at286% ');
  await command('append demo.c int width = 6; width = width + 1;', 'at286% ');
  await command('append demo.c return (width - 1) * 7; }', 'at286% ');
  if (splitShell) {
    const listing = await command('ls -1', '\r\nnotes\r\n');
    assert.match(listing, /\r\nREADME\r\n(?:[^\r]+\r\n)*demo\.c\r\nhello\.c\r\nnotes\r\n/);
  } else {
    await command('ls', '\r\nnotes\r\ndemo.c\r\n');
  }
  await command('cc demo.c', 'bytes of 80286 code');
  await command('nm a.out', 'T puts');
  const disassembly = await command('objdump -d a.out', splitShell ? 'enter 0x0010, 0x0000' : 'mov bp, sp');
  assert.match(disassembly, /mov ax, 0x0006/);
  assert.match(disassembly, /call 0x[0-9a-f]{4}/);
  if (splitShell) assert.match(disassembly, /imul ax, ax, 0x0007/);
  await command('size a.out', 'text data');
  await command('od a.out', splitShell ? 'c8 10 00 00' : '55 89 e5 81 ec 10 00');
  await command('./a.out', 'Hello from i286');
  await command('echo $?', '\r\n42\r\n');
  await command('cc -o /tmp/hello demo.c', 'cc: wrote /tmp/hello');
  await command('nm /tmp/hello', 'T puts', games);
  await command('/tmp/hello', 'Hello from i286', games);
  await command('echo $?', '\r\n42\r\n', games);
  await command('cp /tmp/hello copy', 'at286% ', games);
  await command('./copy', 'Hello from i286', games);
  await command('write args.c int main(int argc, char **argv) { if (argc != 1) puts(argv[1]); return argc; }', 'at286% ');
  await command('cc args.c', 'bytes of 80286 code');
  await command('./a.out argument another', '\r\nargument\r\nat286% ');
  await command('echo $?', '\r\n3\r\n');
  await command('rm args.c', 'at286% ');
  await command('write argv.c int main(int argc, char **argv) { int i = 1;', 'at286% ');
  await command('append argv.c while (i<argc) { puts(argv[i]); i = i + 1; }', 'at286% ');
  await command('append argv.c return argv[2][1] + argv[99][0] + argv[1][99] + argv[-1][0] + argv[1][-1]; }', 'at286% ');
  await command('cc argv.c', 'bytes of 80286 code');
  await command('objdump -d a.out', 'mov si, [bx+disp16]');
  await command('./a.out one test', '\r\none\r\ntest\r\nat286% ');
  await command('echo $?', '\r\n101\r\n');
  await command('rm argv.c', 'at286% ');
  await command('write logic.c int main(void) { int n = 0;', 'at286% ');
  await command("append logic.c if (1 || putchar('X')) n = n + 1;", 'at286% ');
  await command("append logic.c if (0 && putchar('Y')) n = 99;", 'at286% ');
  await command('append logic.c if (0 || 1 && 0) n = 99; else n = n + 2;', 'at286% ');
  await command('append logic.c if (1 && 0 || 1 && !0) n = n + 4;', 'at286% ');
  await command('append logic.c while (n<9 && n!=8) n = n + 1; return n; }', 'at286% ');
  await command('cc logic.c', 'bytes of 80286 code');
  await command('./a.out', '\r\nat286% ');
  await command('echo $?', '\r\n8\r\n');
  await command('rm logic.c', 'at286% ');
  await command('write macro.c #define WIDTH 5', 'at286% ');
  await command('append macro.c #define OFFSET -1', 'at286% ');
  await command('append macro.c #define COPY WIDTH', 'at286% ');
  await command('append macro.c int main(void) { char text[COPY]; text[3] = 42; return text[WIDTH + OFFSET - 1]; }', 'at286% ');
  await command('cc macro.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n42\r\n');
  await command('write macro.c int main(void) { return WIDTH; }', 'at286% ');
  await command('cc macro.c', 'unsupported syntax');
  await command('rm macro.c', 'at286% ');
  await command(`write quote.c int main(void) { return '"' /* comment */ + '#'; }`, 'at286% ');
  await command('cc quote.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n69\r\n');
  await command('rm quote.c', 'at286% ');
  await command('write base.c #define WIDTH 0x1a', 'at286% ');
  await command('append base.c int main(void) { return WIDTH + 0X0F + 077 - 12; }', 'at286% ');
  await command('cc base.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n92\r\n');
  for (const number of ['09', '0x', '0x10000']) {
    await command('write base.c int main(void) { return ' + number + '; }', 'at286% ');
    await command('cc base.c', 'unsupported syntax');
  }
  await command('rm base.c', 'at286% ');
  await command('write exit.c int die() { exit(37); return 0; }', 'at286% ');
  await command('append exit.c int main() { die(); return 99; }', 'at286% ');
  await command('cc exit.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n37\r\n');
  await command('rm exit.c', 'at286% ');
  await command('write decl.c int main(void) { int a = 2, b, c = a + 8; b = 5; return a*b+c; }', 'at286% ');
  await command('cc decl.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n20\r\n');
  await command('write decl.c int main(void) { int a = 2, a; return a; }', 'at286% ');
  await command('cc decl.c', 'unsupported syntax');
  await command('rm decl.c', 'at286% ');
  await command('write switch.c int main(void) { int i = 0; int n = 0;', 'at286% ');
  await command('append switch.c while (i<3) { i = i + 1; switch (i) {', 'at286% ');
  await command('append switch.c case 1: continue; case 2: n = n + 2;', 'at286% ');
  await command("append switch.c case 3: switch ('x') { case 'x': n = n + 3; break; default: n = 99; } break;", 'at286% ');
  await command('append switch.c default: n = 99; } n = n + 1; }', 'at286% ');
  await command('append switch.c switch (7) { case 1: return 99; default: return n; } }', 'at286% ');
  await command('cc switch.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n10\r\n');
  await command('write switch.c int main(void) { switch (1) { case 1: return 0; case 1: return 1; } }', 'at286% ');
  await command('cc switch.c', 'unsupported syntax');
  await command('rm switch.c', 'at286% ');
  await command('ar t /lib/libc.a', 'strcmp.o');
  await command('write stdlib-test.c #include <stdio.h>', 'at286% ');
  await command('append stdlib-test.c #include <string.h>', 'at286% ');
  await command('append stdlib-test.c int main(int argc, char **argv) {', 'at286% ');
  await command('append stdlib-test.c fputs(argv[1], stdout); fputs("!\\n", stdout);', 'at286% ');
  await command('append stdlib-test.c if (strcmp(argv[1], "bsd") == 0) return 17;', 'at286% ');
  await command('append stdlib-test.c return 5 + strcmp("a", argv[1]); }', 'at286% ');
  await command('cc stdlib-test.c', 'bytes of 80286 code');
  await command('./a.out bsd', '\r\nbsd!\r\nat286% ');
  await command('echo $?', '\r\n17\r\n');
  await command('./a.out b', '\r\nb!\r\nat286% ');
  await command('echo $?', '\r\n4\r\n');
  await command('rm stdlib-test.c', 'at286% ');
  await command('write ids.c #include <unistd.h>', 'at286% ');
  await command('append ids.c int main(void) {', 'at286% ');
  await command('append ids.c if (getppid()!=2 || getuid()!=1000 || getgid()!=1000) return 1;', 'at286% ');
  if (splitShell) {
    await command('append ids.c if (geteuid()!=1000 || getegid()!=1000) return 1;', 'at286% ');
  }
  await command('append ids.c return getpid(); }', 'at286% ');
  await command('cc ids.c', 'bytes of 80286 code');
  const identityPid = await startJob(command, './a.out &');
  await command('wait ' + identityPid, 'at286% ');
  await command('echo $?', '\r\n' + identityPid + '\r\n');
  await command('rm ids.c', 'at286% ');
  await command('write calc.c #include <stdio.h>', 'at286% ');
  await command('append calc.c #include <stdlib.h>', 'at286% ');
  await command('append calc.c #include <string.h>', 'at286% ');
  await command('append calc.c int main(int argc, char **argv) {', 'at286% ');
  await command("append calc.c int n = atoi(argv[1]); putchar('A'); putchar('\\n');", 'at286% ');
  await command('append calc.c return (n / 5) * 10 + (n % 5) + strlen("ab\\t"); }', 'at286% ');
  await command('cc calc.c', 'bytes of 80286 code');
  await command('./a.out 23', '\r\nA\r\nat286% ');
  await command('echo $?', '\r\n46\r\n');
  await command('rm calc.c', 'at286% ');
  await command('write fib.c int fib(int n) { if (n <= 1) return n; return fib(n - 1) + fib(n - 2); }', 'at286% ');
  await command('append fib.c int main(void) { return fib(8); }', 'at286% ');
  await command('cc fib.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n21\r\n');
  await command('rm fib.c', 'at286% ');
  await command('write loop.c int main(void) { int n = 0; int sum = 0;', 'at286% ');
  await command('append loop.c for (;;) { n = n + 1; if (n == 3) continue; if (n == 6) break; sum = sum + n; }', 'at286% ');
  await command('append loop.c return sum; }', 'at286% ');
  await command('cc loop.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n12\r\n');
  await command('rm loop.c', 'at286% ');
  await command('write filter.c #include <stdio.h>', 'at286% ');
  await command('append filter.c int main(void) { int ch = getchar();', 'at286% ');
  await command('append filter.c while (ch != EOF) { putchar(ch); ch = getchar(); } return 0; }', 'at286% ');
  await command('cc filter.c', 'bytes of 80286 code');
  await command('echo stream | ./a.out', '\r\nstream\r\nat286% ');
  await command('echo input file > sample.txt', 'at286% ');
  await command('./a.out < sample.txt', '\r\ninput file\r\nat286% ');
  await command('cat < sample.txt | ./a.out > output.txt', 'at286% ');
  await command('cmp sample.txt output.txt', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('rm sample.txt', 'at286% ');
  await command('rm output.txt', 'at286% ');
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('./a.out\r\n'));
  await waitFor('native prompt input', () => guest.terminal.includes('./a.out\r\n'));
  tcp(guest, 24, Buffer.from('raw\x04'));
  await waitFor('native foreground read', () => guest.terminal.endsWith('\r\nrawat286% '));
  await command('rm filter.c', 'at286% ');
  await command("write flood.c int main(void) { for (;;) putchar('x'); }", 'at286% ');
  await command('cc flood.c', 'bytes of 80286 code');
  await command('./a.out | head', 'sh: pipe or output file full');
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('./a.out > /dev/null\r\n'));
  await waitFor('native null output', () => guest.terminal.includes('./a.out > /dev/null\r\n'));
  await new Promise((resolve) => setTimeout(resolve, 300));
  assert.ok(!guest.terminal.endsWith('at286% '));
  tcp(guest, 24, Buffer.from([3]));
  await waitFor('interrupt redirected process', () => guest.terminal.endsWith('at286% '));
  await command('rm flood.c', 'at286% ');
  if (cfBoot && splitShell) {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('read -p "Input? " PREFIX ANSWER\r\n'));
    await waitFor('read prompt over Telnet', () => guest.terminal.endsWith('\r\nInput? '));
    tcp(guest, 24, Buffer.from('  ready  from Telnet  \r\n'));
    await waitFor('read line over Telnet', () => guest.terminal.endsWith('at286% '));
    await command('echo "$? [$PREFIX] [$ANSWER]"', '\r\n0 [ready] [from Telnet]\r\n');
    await command('read -t 1 -p "Wait? " ANSWER', '\r\nWait? \r\nat286% ');
    await command('echo "$? [$ANSWER]"', '\r\n1 [from Telnet]\r\n');
    await command('IFS=:', 'at286% ');
    await command("echo 'key:with spaces:and colon' | read PREFIX ANSWER", 'at286% ');
    await command('echo "$? [$PREFIX] [$ANSWER]"', '\r\n0 [key] [with spaces:and colon]\r\n');
    await command('unset IFS', 'at286% ');
    await command('unset ANSWER', 'at286% ');
    await command('unset PREFIX', 'at286% ');
    console.log('Passed: read splits Telnet input into fields and preserves the variable on timeout.');
    await command('write /spool/loop.sh echo loop-ready', 'at286% ');
    await command('append /spool/loop.sh while true; do', 'at286% ');
    await command('append /spool/loop.sh true', 'at286% ');
    await command('append /spool/loop.sh done', 'at286% ');
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('sh /spool/loop.sh\r\n'));
    await waitFor('shell loop', () => guest.terminal.includes('\r\nloop-ready\r\n'));
    tcp(guest, 24, Buffer.from([255, 244]));
    await waitFor('Telnet interrupt of shell loop', () => guest.terminal.endsWith('^C\r\nat286% '));
    await command('echo $?', '\r\n130\r\n');
    await command('rm /spool/loop.sh', 'at286% ');
    console.log('Passed: Telnet Interrupt Process cancels a busy shell loop.');
  }
  await command('mkdir bin', 'at286% ');
  await command('cc -o bin/fold /usr/src/usr.bin/fold/fold.c', 'cc: wrote bin/fold');
  await command('which fold', '/home/guest/bin/fold');
  await command('echo 12345678 | fold 3', '\r\n123\r\n456\r\n78\r\nat286% ');
  await command('which fold', 'Command not found', games);
  await command('rm bin/fold', 'at286% ');
  await command('rmdir bin', 'at286% ');
  await command('rm /tmp/hello', 'at286% ');
  await command('rm notes', 'at286% ');
  await command('cat notes', 'No such file');
  await command('false', 'at286% ');
  await command('echo $?', '\r\n1\r\n');
  await command(': unused', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('true', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  const faultTestPid = await startJob(command, 'spin');
  await command('fault', 'user task faulted');
  await command('ps', String(faultTestPid).padStart(3) + ' ttyp0 R    spin');
  await command('kill ' + faultTestPid, 'at286% ');
  await command('wait ' + faultTestPid, 'at286% ');
  assert.ok(!(await command('ps', '  2 ttyp0 R')).includes(String(faultTestPid).padStart(3) + ' ttyp0 R'));
  await command('write reconnect.txt saved in the guest home', 'at286% ');
  if (splitShell) {
    await command('write .profile echo logged in with profile', 'at286% ');
    await command('append .profile export PATH=/spool', 'at286% ');
  }
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('exit\r\n'));
  await waitFor('logout', () => guest.terminal.includes('logout'));
  await new Promise((resolve) => setTimeout(resolve, 150));
  const reconnected = newClient(32003);
  await login(reconnected, 'guest');
  if (splitShell) await checkLoginProfile(command, reconnected);
  await command('cat reconnect.txt', 'saved in the guest home', reconnected);
  games.terminal = '';
  tcp(games, 24, Buffer.from('exit\r\n'));
  await waitFor('games logout', () => games.terminal.includes('logout'));
  await new Promise((resolve) => setTimeout(resolve, 150));
  const secondGuest = newClient(32004);
  await login(secondGuest, 'guest');
  if (splitShell) await command('rm .profile', 'at286% ', secondGuest);
  await command('cat reconnect.txt', 'saved in the guest home', secondGuest);
  reconnected.terminal = '';
  tcp(reconnected, 24, Buffer.from('ed reconnect.txt\r\n'));
  await waitFor('home editor', () => reconnected.terminal.endsWith('* '));
  await command('write second.txt from a parallel login', 'at286% ', secondGuest);
  await command('wq', 'home changed, retry', reconnected);
  await command('cat second.txt', 'from a parallel login', reconnected);
  await command('rm second.txt', 'at286% ', reconnected);
  await command('rm reconnect.txt', 'at286% ', reconnected);
  const pastHistory = await command('last', 'guest\tttyp0', operator);
  assert.match(pastHistory, splitShell
    ? /guest\tttyp0\t\d{4}-\d{2}-\d{2} \d{2}:\d{2} - \d{4}-\d{2}-\d{2} \d{2}:\d{2}\r\n/
    : /guest\tttyp0\t\d+ - \d+\r\n/);
  await command('whoami', 'operator', operator);
  if (process.env.BSD286_DOS_SOURCE) {
    await command('srcmount', 'Mounted read-only /usr/src overlay', operator);
    const manual = await command('uuencode /usr/share/man/man1/jot.1 JOT.1', '\r\nend\r\n', operator);
    const original = readFileSync('manuals/jot.1', 'utf8').replace(/\r?\n/g, '\r\n');
    assert.deepEqual(decodeUu(manual, 'JOT.1'), Buffer.from(original));
    await command('cc -o dostrue /usr/src/freebsd-2.2.8/usr.bin/true/true.c', 'cc: wrote dostrue', operator);
    await command('./dostrue', 'at286% ', operator);
    await command('echo $?', '\r\n0\r\n', operator);
    await command('make bootstrap', 'Assembled /usr/obj/FULL286.COM', operator, 12000);
    const exported = await command('uuencode /usr/obj/FULL286.COM FULL286.COM', '\r\nend\r\n', operator, 20000);
    assert.deepEqual(decodeUu(exported, 'FULL286.COM'), readFileSync('build/286BSD.COM'));
    console.log('Passed: byte-identical guest assembly from the FreeDOS companion file without an IDE disk.');
  }
  if (process.env.BSD286_BOOTSTRAP) {
    const builder = operator;
    await command('srcmount', 'Mounted read-only /usr/src overlay', builder);
    builder.terminal = '';
    tcp(builder, 24, Buffer.from('man 1 ls\r\n'));
    await waitFor('FreeBSD reference manual', () => builder.terminal.includes('Reference manual page') &&
      builder.terminal.includes('list directory contents') && builder.terminal.includes('--More--'));
    tcp(builder, 24, Buffer.from('q'));
    await waitFor('quit FreeBSD reference manual', () => builder.terminal.endsWith('at286% '));
    await command('ls /usr/src/sys/kern', 'kernel.asm', builder);
    await command(splitShell ? "find /usr/src/sys/kern -name 'mem*.inc'" : 'find /usr/src/sys/kern -name mem*.inc',
      '\r\n/usr/src/sys/kern/memory.inc\r\n', builder);
    await command('cd /usr/src/sys/kern', 'at286% ', builder);
    await command('head -n 3 kernel.asm', 'cpu 286', builder);
    builder.terminal = '';
    tcp(builder, 24, Buffer.from([255, 250, 31, 0, 80, 0, 5, 255, 240]));
    tcp(builder, 24, Buffer.from('more kernel.asm\r\n'));
    await waitFor('source disk pager', () => builder.terminal.includes('cpu 286') && builder.terminal.includes('--More--'));
    builder.terminal = '';
    tcp(builder, 24, Buffer.from(' '));
    await waitFor('source disk pager continuation', () => builder.terminal.includes('include "abi.inc"') && builder.terminal.includes('--More--'));
    tcp(builder, 24, Buffer.from('q'));
    await waitFor('source disk pager quit', () => builder.terminal.endsWith('at286% '));
    tcp(builder, 24, Buffer.from([255, 250, 31, 0, 80, 0, 24, 255, 240]));
    await command('cd /home/operator', 'at286% ', builder);
    await command('ls /usr/src/ports', 'expand.c', builder);
    await command('mkdir bin', 'at286% ', builder);
    await command('cc -o bin/colrm /usr/src/ports/colrm.c', 'cc: wrote bin/colrm', builder);
    await command('echo 123456 | colrm 2 4', '\r\n156\r\nat286% ', builder);
    await command('cc -o bin/expand /usr/src/ports/expand.c', 'cc: wrote bin/expand', builder);
    await command("write tab.c int main(void) { putchar('a'); putchar('\\t'); puts(\"b\"); return 0; }", 'at286% ', builder);
    await command('cc tab.c', 'bytes of 80286 code', builder);
    await command('./a.out | expand 4', '\r\na   b\r\nat286% ', builder);
    await command('cc -o bin/rev80 /usr/src/ports/rev80.c', 'cc: wrote bin/rev80', builder);
    const sample = '1234567890'.repeat(8);
    const reversed = [...sample].reverse().join('');
    await command('echo ' + sample + ' | rev80', '\r\n' + reversed + '\r\nat286% ', builder);
    await command('cc -o bin/rot13 /usr/src/ports/rot13.c', 'cc: wrote bin/rot13', builder);
    await command('echo Hello, 286BSD! | rot13', '\r\nUryyb, 286OFQ!\r\nat286% ', builder);
    await command('echo Zac | rot13 1', '\r\nAbd\r\nat286% ', builder);
    await command('rm tab.c', 'at286% ', builder);
    await command('rm bin/colrm', 'at286% ', builder);
    await command('rm bin/expand', 'at286% ', builder);
    await command('rm bin/rev80', 'at286% ', builder);
    await command('rm bin/rot13', 'at286% ', builder);
    await command('rmdir bin', 'at286% ', builder);
    await command('sh /usr/src/ports/install.sh', 'Built userland targets', builder);
    await command('jot 4 -2', '\r\n-2\r\n-1\r\n0\r\n1\r\nat286% ', builder);
    await command('jot 3 3', '\r\n3\r\n4\r\n5\r\nat286% ', builder);
    await command('jot 0', 'at286% ', builder);
    await command('echo $?', '\r\n1\r\n', builder);
    await command('write /tmp/spaces.c int main() { puts("         a        b"); return 0; }', 'at286% ', builder);
    await command('cc /tmp/spaces.c', 'bytes of 80286 code', builder);
    await command('./a.out | unexpand', '\r\n\t a        b\r\nat286% ', builder);
    await command('rm /tmp/spaces.c', 'at286% ', builder);
    for (const name of ['colrm', 'expand', 'fold', 'jot', 'rev80', 'rot13', 'unexpand']) {
      await command('rm bin/' + name, 'at286% ', builder);
    }
    await command('rmdir bin', 'at286% ', builder);
    await command('cc -o bsd-echo /usr/src/ports/echo.c', 'cc: wrote bsd-echo', builder);
    await command('./bsd-echo alpha beta', '\r\nalpha beta\r\nat286% ', builder);
    await command('./bsd-echo -n alpha beta', '\r\nalpha betaat286% ', builder);
    await command('./bsd-echo alpha beta\\c', '\r\nalpha betaat286% ', builder);
    await command('rm bsd-echo', 'at286% ', builder);
    await command('cc -o fmt /usr/src/ports/fmt.c', 'cc: wrote fmt', builder);
    const words = Array(8).fill('1234567890');
    const wrapped = ['\r\n', words.slice(0, 6).join(' '), '\r\n',
      words.slice(6).join(' '), '\r\nat286% '].join('');
    await command('echo ' + words.join(' ') + ' | ./fmt', wrapped, builder);
    await command('rm fmt', 'at286% ', builder);
    await command('cc -o catn /usr/src/ports/catn.c', 'cc: wrote catn', builder);
    await command('write /tmp/letters alpha', 'at286% ', builder);
    await command('echo >> /tmp/letters', 'at286% ', builder);
    await command('append /tmp/letters beta', 'at286% ', builder);
    await command('./catn -n < /tmp/letters', '\r\n     1\talpha\r\n     2\t\r\n     3\tbeta\r\nat286% ', builder);
    await command('./catn -b < /tmp/letters', '\r\n     1\talpha\r\n\r\n     2\tbeta\r\nat286% ', builder);
    await command('rm /tmp/letters', 'at286% ', builder);
    await command('rm catn', 'at286% ', builder);
    await command('cc -o file2c /usr/src/ports/file2c.c', 'cc: wrote file2c', builder);
    await command('echo ABC | ./file2c BEGIN END', '\r\nBEGIN\r\n65,66,67,10\r\nEND\r\nat286% ', builder);
    await command('rm file2c', 'at286% ', builder);
    if (splitShell) {
      await command('cc -o printf /usr/src/ports/extra/printf.c', 'cc: wrote printf', builder);
      await command('./printf %s=%d%%\\n i286 -32768', '\r\ni286=-32768%\r\nat286% ', builder);
      await command('./printf A\\tB\\n', '\r\nA\tB\r\nat286% ', builder);
      await command('./printf %z', 'at286% ', builder);
      await command('echo $?', '\r\n1\r\n', builder);
      await command('rm printf', 'at286% ', builder);
    }
    await command('cc -o oldtrue /usr/src/freebsd-2.2.8/usr.bin/true/true.c', 'cc: wrote oldtrue', builder);
    await command('./oldtrue', 'at286% ', builder);
    await command('echo $?', '\r\n0\r\n', builder);
    await command('cc -o oldfalse /usr/src/freebsd-2.2.8/usr.bin/false/false.c', 'cc: wrote oldfalse', builder);
    await command('./oldfalse', 'at286% ', builder);
    await command('echo $?', '\r\n1\r\n', builder);
    await command('cc -o oldyes /usr/src/freebsd-2.2.8/usr.bin/yes/yes.c', 'cc: wrote oldyes', builder);
    const pipe = await command('./oldyes proof | head -n 3', '\r\nproof\r\nproof\r\nproof\r\nat286% ', builder);
    assert.equal(pipe.split('\r\n').filter((line) => line === 'proof').length, 3);
    await command('./oldyes proof | head -n 0', '\r\nat286% ', builder);
    await command('./oldyes proof | head -n 3 | uniq -c', '\r\n   3 proof\r\nat286% ', builder);
    for (const [args, output] of [['', 'y'], [' 286bsd', '286bsd']]) {
      builder.terminal = '';
      tcp(builder, 24, Buffer.from('./oldyes' + args + '\r\n'));
      await waitFor('original FreeBSD yes' + args, () => builder.terminal.includes(`\r\n${output}\r\n${output}\r\n`));
      tcp(builder, 24, Buffer.from([3]));
      await waitFor('interrupt yes', () => builder.terminal.endsWith('at286% '));
    }
    const exportLine = 'uuencode /usr/obj/FULL286.COM FULL286.COM';
    await command('make bootstrap', 'Assembled /usr/obj/FULL286.COM', builder, 12000);
    await command('file /usr/obj/FULL286.COM', 'DOS COM executable', builder);
    const expectedCrc = execFileSync('cksum', ['build/286BSD.COM'], { encoding: 'utf8' }).split(/\s+/, 2).join(' ');
    await command('cksum /usr/obj/FULL286.COM', expectedCrc, builder);
    const output = await command(exportLine, '\r\nend\r\n', builder, 20000);
    const full = decodeUu(output, 'FULL286.COM');
    assert.deepEqual(full, readFileSync('build/286BSD.COM'));
    await command('make bootstrap 12000', 'Assembled /usr/obj/FULL286.COM', builder, 12000);
    const variant = decodeUu(await command(exportLine, '\r\nend\r\n', builder, 20000), 'FULL286.COM');
    const originalDivisor = full.indexOf(Buffer.from([0xb8, 0x9c, 0x2e, 0xe6, 0x40]));
    assert.ok(originalDivisor >= 3 && originalDivisor < 99);
    full.writeUInt16LE(12000, originalDivisor + 1);
    assert.deepEqual(variant, full);
    await command('sed s/11932/12000/ /usr/src/sys/i286/clock.s > fullclk.s', 'at286% ', builder);
    await command('make bootstrap fullclk.s', 'Assembled /usr/obj/FULL286.COM', builder, 12000);
    const fromSource = decodeUu(await command(exportLine, '\r\nend\r\n', builder, 20000), 'FULL286.COM');
    assert.deepEqual(fromSource, variant);
    await command('rm fullclk.s', 'at286% ', builder);
    writeFileSync('build/full-guest-kernel.com', variant);
    console.log('Passed: original FreeBSD C source builds, two-pass full kernel assembly, and guest-selected PIT divisor.');
  }
  if (process.env.BSD286_TEST_BUILD) {
    const builder = operator;
    await command('cat /usr/src/Makefile', 'world: buildworld buildkernel', builder);
    await command('as /usr/src/sys/i286/clock.s', 'bytes assembled', builder);
    await command('make world', 'Linked /usr/obj/286BSD.COM', builder);
    await command('/tmp/hello', 'Hello from the 286BSD source tree.', builder);
    await command('/tmp/status', 'at286% ', builder);
    await command('echo $?', '\r\n42\r\n', builder);
    await command('/tmp/true', 'at286% ', builder);
    await command('echo $?', '\r\n0\r\n', builder);
    await command('/tmp/false', 'at286% ', builder);
    await command('echo $?', '\r\n1\r\n', builder);
    await command('write branch.c int main(void) { int x = 3; if (x == 3) { x = 11; } else { x = 7; } return x; }', 'at286% ', builder);
    await command('cc branch.c', 'bytes of 80286 code', builder);
    await command('./a.out', 'at286% ', builder);
    await command('echo $?', '\r\n11\r\n', builder);
    await command('/tmp/fact', 'at286% ', builder);
    await command('echo $?', '\r\n120\r\n', builder);
    await command('ls -l /usr/obj', '286BSD.COM', builder);
    await command('file /usr/obj/286BSD.COM', 'DOS COM executable', builder);
    const exportLine = 'uuencode /usr/obj/286BSD.COM 286BSD.COM';
    const stock = decodeUu(await command(exportLine, '\r\nend\r\n', builder, 20000));
    assert.deepEqual(stock, readFileSync('build/286BSD.COM'));
    const expectedCrc = execFileSync('cksum', ['build/286BSD.COM'], { encoding: 'utf8' }).split(/\s+/, 2).join(' ');
    await command('cksum /usr/obj/286BSD.COM', expectedCrc, builder);
    await command('sed s/11932/12000/ /usr/src/sys/i286/clock.s > local.s', 'at286% ', builder);
    await command('write local.mk buildkernel: local.s', 'at286% ', builder);
    await command('make -f local.mk buildkernel', 'Linked /usr/obj/286BSD.COM', builder);
    const edited = decodeUu(await command(exportLine, '\r\nend\r\n', builder, 20000));
    const oldDivisor = Buffer.from([0xb8, 0x9c, 0x2e, 0xe6, 0x40]);
    const newDivisor = Buffer.from([0xb8, 0xe0, 0x2e, 0xe6, 0x40]);
    const instruction = stock.indexOf(oldDivisor);
    assert.ok(instruction >= 3 && instruction < 99);
    newDivisor.copy(stock, instruction);
    assert.deepEqual(edited, stock);
    writeFileSync('build/guest-kernel.com', edited);
    console.log('Passed: make world, byte-identical stock rebuild, and edited guest kernel export.');
  }
  console.log('Passed: three simultaneous Telnet sessions, terminal job control, BSD paths and utilities, kernel logs, native C, and reconnect.');
}

async function checkWorkerPool() {
  assert.ok(cfBoot && splitShell, 'the worker pool needs the disk-loaded server');
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  arp();
  await waitFor('ARP reply', () => guestMac);
  await login(guest, 'guest');
  await login(games, 'games');
  async function sleeper(run) {
    const output = await run('sleep 60 &', 'started PID ');
    return Number(output.match(/started PID (\d+)/)[1]);
  }
  const local = [await sleeper(consoleCommand), await sleeper(consoleCommand)];
  const runGuest = (line, marker) => command(line, marker, guest);
  const runGames = (line, marker) => command(line, marker, games);
  const guests = [await sleeper(runGuest), await sleeper(runGuest), await sleeper(runGuest)];
  const gamers = [await sleeper(runGames), await sleeper(runGames), await sleeper(runGames)];
  assert.equal(new Set([...local, ...guests, ...gamers]).size, 8);
  const jobs = (output) => [...output.matchAll(/\r\n *(\d+) tty[vp]\d [A-Z] /g)]
    .map(match => Number(match[1])).sort((a, b) => a - b);
  assert.deepEqual(jobs(await consoleCommand('jobs', 'at286% ')), local.sort((a, b) => a - b));
  assert.deepEqual(jobs(await runGuest('jobs', 'at286% ')), guests.sort((a, b) => a - b));
  assert.deepEqual(jobs(await runGames('jobs', 'at286% ')), gamers.sort((a, b) => a - b));
  await runGames('kill ' + guests[0], 'at286% ');
  await runGames('echo $?', '\r\n1\r\n');
  await runGames('sleep 60 &', 'at286% ');
  await runGames('echo $?', '\r\n1\r\n');
  tcp(guest, 17);
  await waitFor('guest logout', () => guest.finished);
  const replacement = await sleeper(consoleCommand);
  assert.ok(guests.includes(replacement));
  assert.deepEqual(jobs(await runGames('jobs', 'at286% ')), gamers);
  console.log('Passed: three terminals share eight worker slots, keep ownership, and reclaim the slots on logout.');
}

async function checkForegroundInput(client) {
  const source = '/usr/foreground-input.c';
  const program = '/usr/foreground-input';
  await consoleCommand('write ' + source + ' #include <stdio.h>', 'at286% ');
  await consoleCommand('append ' + source + ' #include <unistd.h>', 'at286% ');
  await consoleCommand('append ' + source + ' int main(int argc, char **argv) { int ch;', 'at286% ');
  await consoleCommand('append ' + source + ' puts("Ready"); sleep(argc == 1 ? 2 : 30);', 'at286% ');
  await consoleCommand('append ' + source + ' while ((ch = getchar()) != EOF) putchar(ch); return 0; }', 'at286% ');
  await consoleCommand('cc -o ' + program + ' ' + source, 'cc: wrote ' + program);

  async function start(argumentsText = '') {
    client.terminal = '';
    tcp(client, 24, Buffer.from(program + argumentsText + '\r\n'));
    await waitFor('foreground reader to start', () => client.terminal.includes('\r\nReady\r\n'));
  }

  const text = '0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOP';
  await start();
  tcp(client, 24, Buffer.from(text + '\x04'));
  await waitFor('all foreground input', () => client.terminal.endsWith('\r\n' + text + 'at286% '), 7000);
  await command('echo $?', '\r\n0\r\n', client);
  await start(' interrupt');
  tcp(client, 24, Buffer.from('01234567890123456789\x03'));
  await waitFor('interrupt with the foreground queue full', () => client.terminal.endsWith('at286% '));
  await command('echo $?', '\r\n130\r\n', client);
  await consoleCommand('rm ' + source + ' ' + program, 'at286% ');
  console.log('Passed: Telnet input survives a full worker queue and Ctrl-C still interrupts the worker.');
}

async function checkTelnetCapacity(expected) {
  assert.ok(cfBoot && splitShell, 'Telnet capacity requires the disk-loaded server');
  assert.ok(expected === 3 || expected === 7);
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  assert.match(serial, new RegExp('proc: ' + (expected + 1) + ' shells and 8 worker slots'));
  await consoleCommand('echo "$USER:$LOGNAME:$SHELL"', '\r\nroot:root:/bin/sh\r\n');
  await consoleCommand('ifconfig ne0', 'inet 10.0.2.25 netmask');
  assert.equal(dhcpMessages, 2);
  guestIp[3] = 25;
  arp();
  await waitFor('ARP reply', () => guestMac);
  await consoleCommand('swapctl', 'CF partition, 4 resident worker banks');
  await consoleCommand('test -c /dev/ttyp6', 'at286% ');
  await consoleCommand('echo $?', '\r\n0\r\n');
  await consoleCommand('mkdir -p /spool/bin', 'at286% ');
  await consoleCommand('cc -o /spool/bin/profile-hello /root/hello.c', 'cc: wrote /spool/bin/profile-hello');
  const connected = [];
  for (let tty = 0; tty < expected; tty++) {
    const client = newClient(33000 + tty);
    await login(client, 'guest');
    await command('tty', '/dev/ttyp' + tty, client);
    await command('echo "$USER:$LOGNAME:$SHELL"', '\r\nguest:guest:/bin/sh\r\n', client);
    if (tty === 0) {
      await command('make', 'cc: wrote hello', client);
      await command('./hello', '\r\nHello from the guest home.\r\n', client);
      await command('make clean', 'rm -f hello', client);
      await command('test ! -e hello && echo clean', '\r\nclean\r\n', client);
      console.log('Passed: a new guest can build and clean the example in its home directory.');
    }
    await command('profile-hello', '\r\nHello from the 80286.\r\n', client);
    connected.push(client);
  }
  const first = connected[0];
  await checkForegroundInput(first);
  if (expected === 7) {
    const second = connected[1];
    for (let i = 0; i < 14; i++) {
      await command(`VAR${i}=${'a'.repeat(96)}`, 'at286% ', first);
      await command(`VAR${i}=${'b'.repeat(96)}`, 'at286% ', second);
    }
    await command('echo "${#VAR13}:$VAR13"', '\r\n96:' + 'a'.repeat(96) + '\r\n', first);
    await command('echo "${#VAR13}:$VAR13"', '\r\n96:' + 'b'.repeat(96) + '\r\n', second);
    await consoleCommand('echo "local=${VAR13:-unset}"', '\r\nlocal=unset\r\n');
  }
  first.terminal = '';
  tcp(first, 24, Buffer.from("PS1='demo# '\r\n"));
  await waitFor('custom prompt', () => first.terminal.endsWith('demo# '));
  await command('tty', '/dev/ttyp1', connected[1]);
  first.terminal = '';
  tcp(first, 24, Buffer.from('echo "$PS1"\r\n'));
  await waitFor('prompt variable', () => first.terminal.endsWith('\r\ndemo# \r\ndemo# '));
  await command('unset PS1', 'at286% ', first);
  const listing = await consoleCommand('who', 'at286% ');
  assert.equal((listing.match(/guest\tttyp[0-6]/g) || []).length, expected);
  const overflow = newClient(33000 + expected);
  tcp(overflow, 2);
  await new Promise(resolve => setTimeout(resolve, 250));
  assert.equal(overflow.guestSequence, undefined, 'The server accepted a session beyond capacity');
  const last = connected.at(-1);
  await command('exec 5> /spool/last-terminal', 'at286% ', last);
  await command('echo last-output >&5', 'at286% ', last);
  await command('echo other-output >&5', 'sh: bad file descriptor', first);
  tcp(last, 17);
  await waitFor('last terminal closed', () => last.finished);
  const replacement = newClient(33100);
  await login(replacement, 'operator');
  await command('echo "$USER:$LOGNAME:$SHELL"', '\r\noperator:operator:/bin/sh\r\n', replacement);
  await command('tty', '/dev/ttyp' + (expected - 1), replacement);
  await command('echo new-output >&5', 'sh: bad file descriptor', replacement);
  await consoleCommand('cat /spool/last-terminal', '\r\nlast-output\r\n');
  await consoleCommand('rm /spool/last-terminal', 'at286% ');
  console.log('Passed: numbered output descriptors belonged to their Telnet session and closed on logout.');
  console.log('Passed: ' + expected + ' Telnet sessions, capacity enforced, and a slot reused after logout.');
}

async function checkTftpd() {
  await waitFor('local shell', () => serial.endsWith('at286% '), 9000);
  await consoleCommand('ifconfig ne0', 'inet 10.0.2.25 netmask');
  guestIp[3] = 25;
  arp();
  await waitFor('ARP reply', () => guestMac);
  await consoleCommand('mkdir /usr/bootfiles', 'at286% ');
  await consoleCommand('mv /spool/tftp.bin /usr/bootfiles/tftp.bin', 'at286% ');
  await consoleCommand('cc -o /usr/tftpd /usr/src/ports/extra/tftpd.c', 'cc: wrote /usr/tftpd');
  await consoleCommand('/usr/tftpd /usr/bootfiles 69', 'tftpd: cannot bind socket');
  await consoleCommand('inetd tftp off', '\r\ntftp off\r\n');
  await consoleCommand('/usr/tftpd /usr/bootfiles 69 &', 'at286% ');
  await new Promise(resolve => setTimeout(resolve, 100));
  await consoleCommand('inetd tftp on', 'inetd: need root console and free port');
  await consoleCommand('inetd tftp', '\r\ntftp off\r\n');
  await new Promise(resolve => setTimeout(resolve, 120));

  const serverPort = 69;
  function request(op, filename, mode = 'octet') {
    const body = Buffer.concat([Buffer.from([0, op]), Buffer.from(filename + '\0' + mode + '\0')]);
    sendUdp(body, serverPort, tftpdClientPort);
  }
  async function next() {
    await waitFor('TFTP reply from the native server', () => tftpdReplies.length);
    return tftpdReplies.shift();
  }
  function expectError(reply, code, from, to = tftpdClientPort) {
    assert.equal(reply.from, from);
    assert.equal(reply.to, to);
    assert.equal(reply.data.readUInt16BE(0), 5);
    assert.equal(reply.data.readUInt16BE(2), code);
    assert.equal(reply.data.at(-1), 0);
  }
  function ack(port, block, requestPort = tftpdClientPort) {
    const body = Buffer.from([0, 4, block >> 8, block & 255]);
    sendUdp(body, port, requestPort);
  }
  function expectData(reply, from, block, bytes) {
    assert.equal(reply.from, from);
    assert.equal(reply.to, tftpdClientPort);
    assert.equal(reply.data.readUInt16BE(0), 3);
    assert.equal(reply.data.readUInt16BE(2), block);
    assert.deepEqual(reply.data.subarray(4), bytes);
  }

  request(1, 'absent');
  expectError(await next(), 1, serverPort);
  request(1, '../etc/passwd');
  expectError(await next(), 4, serverPort);
  request(1, 'tftp.bin', 'netascii');
  expectError(await next(), 4, serverPort);
  request(2, 'tftp.bin');
  expectError(await next(), 4, serverPort);
  request(1, 'tftp.bin', 'OcTeT');
  const file = readFileSync(testTftpd);
  const first = await next();
  const transferPort = first.from;
  assert.notEqual(transferPort, serverPort);
  expectData(first, transferPort, 1, file.subarray(0, 512));
  ack(transferPort, 1, tftpdWrongPort);
  expectError(await next(), 5, transferPort, tftpdWrongPort);
  expectData(await next(), transferPort, 1, file.subarray(0, 512));
  ack(transferPort, 1);
  expectData(await next(), transferPort, 2, file.subarray(512));
  ack(transferPort, 2);
  expectData(await next(), transferPort, 3, Buffer.alloc(0));
  ack(transferPort, 3);
  await new Promise(resolve => setTimeout(resolve, 60));

  request(1, 'tftp.bin');
  const second = await next();
  assert.notEqual(second.from, transferPort);
  expectData(second, second.from, 1, file.subarray(0, 512));
  ack(second.from, 1);
  expectData(await next(), second.from, 2, file.subarray(512));
  ack(second.from, 2);
  expectData(await next(), second.from, 3, Buffer.alloc(0));
  ack(second.from, 3);
  await consoleCommand('kill $!', 'at286% ');
  await consoleCommand('inetd tftp on', '\r\ntftp on\r\n');
  console.log('Passed: TFTP port 69 changed hands safely and the native daemon matched the entire binary file.');
}
try {
  const capacity = process.env.BSD286_TEST_TELNET_CAPACITY;
  if (capacity) await checkTelnetCapacity(Number(capacity));
  else if (process.env.BSD286_TEST_WORKER_POOL === '1') await checkWorkerPool();
  else if (testDhcpLease) await checkDhcpLease();
  else if (testNetmask) await checkNetmask();
  else if (process.env.BSD286_TEST_HOSTNAME === '1') await checkHostname();
  else if (testUdpSocket) await checkNativeUdp();
  else if (testTftpPut) await checkTftpPut();
  else if (testTftpd) await checkTftpd();
  else if (testSyslog) await checkSyslog();
  else if (tcpLoopbackTest === '1' || noNic) await checkTcpLoopback();
  else if (testTcpConnect) await checkNativeTcp();
  else if (testFetch) await checkFetch();
  else if (testFinger) await checkFinger();
  else if (testFtpGet) await checkFtpGet();
  else if (testPoll) await checkPoll();
  else if (testNc) await checkNc();
  else if (testTelnetClient) await checkTelnetClient();
  else if (testTraceroute) await checkTraceroute();
  else if (testTcpListen) await checkTcpListen();
  else if (testInetd) await checkInetd();
  else await runTests();
} finally {
  qemu.kill();
  await closed;
}
