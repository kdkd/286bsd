import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createServer } from 'node:net';
import { setTimeout as pause } from 'node:timers/promises';

const [, , disk, qemu = 'qemu-system-i386'] = process.argv;
let socket, serial = '', wire = '';
const listener = createServer(peer => {
    assert.equal(socket, undefined);
    socket = peer;
    socket.setNoDelay(true);
    socket.setEncoding('latin1');
    socket.on('data', data => { wire += data; });
});
listener.listen(0, '127.0.0.1');
await once(listener, 'listening');
const port = listener.address().port;
const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
    '-device', 'ne2k_isa,netdev=lan,iobase=0x300,irq=9', '-netdev', 'user,id=lan',
    '-drive', 'file=' + disk + ',if=ide,format=raw,snapshot=on',
    '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const stopped = once(guest, 'close');
guest.stdout.setEncoding('latin1').on('data', data => { serial += data; });
async function wait(description, condition) {
    const end = Date.now() + 12000;
    while (Date.now() < end && guest.exitCode === null) {
        if (condition()) return;
        await pause(20);
    }
    throw Error(description + '\nTCP ' + JSON.stringify(wire) + '\nConsole ' + JSON.stringify(serial.slice(-1500)));
}

async function send(input) {
    for (const byte of input) {
        guest.stdin.write(byte);
        await pause(15);
    }
}

try {
    await wait('boot', () => serial.endsWith('at286% '));
    await send('cc -o /spool/irc /usr/src/ports/extra/irc.c\r');
    await wait('native IRC build', () => serial.includes('cc: wrote /spool/irc') && serial.endsWith('at286% '));
    await send("/spool/irc -p " + port + " 10.0.2.2 tester '#retro'\r");
    await wait('registration', () => wire.includes('NICK tester\r\nUSER tester 0 * :tester\r\n'));
    assert.ok(!wire.includes('JOIN'));
    socket.write(':fixture 001 tester :Welcome\r\nPING :keep');
    await pause(80);
    socket.write('-alive\r\n');
    await wait('initial join and PONG', () => wire.includes('JOIN #retro\r\nPONG :keep-alive\r\n'));
    socket.write('Z'.repeat(601) + '\r\n:other!u@host PRIVMSG #retro :Hello \x1b[31mworld\r\n');
    await wait('incoming line', () => serial.includes('Hello ?[31mworld'));
    assert.ok(!serial.includes('ZZZZZZZZ'), serial);
    assert.ok(!serial.includes('\x1b[31m'), serial);
    await send('message from the AT\r');
    await wait('channel message', () => wire.includes('PRIVMSG #retro :message from the AT\r\n'));
    await send('/msg other private reply\r');
    await wait('private message', () => wire.includes('PRIVMSG other :private reply\r\n'));
    await send('/join #bsd\r');
    await wait('channel switch', () => wire.includes('JOIN #bsd\r\n'));
    await send('/raw WHO #bsd\r');
    await wait('raw command', () => wire.includes('WHO #bsd\r\n'));
    await send('reply to bsd\r');
    await wait('active target', () => wire.includes('PRIVMSG #bsd :reply to bsd\r\n'));
    await send('/quit\r');
    await wait('quit', () => wire.includes('QUIT\r\n') && serial.endsWith('at286% '));
    const start = serial.length;
    await send('echo $?\r');
    await wait('exit status zero', () => serial.slice(start).includes('\r\n0\r\n'));
    console.log('Passed: IRC registration, fragmented PING, overlong lines, terminal controls, chat, channel selection and QUIT.');
} finally {
    guest.kill();
    socket?.destroy();
    listener.close();
    await stopped;
}
