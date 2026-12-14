import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { closeSync, mkdtempSync, openSync, readFileSync, readSync, rmSync, writeFileSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import { sectorBytes, shellLayoutMagic, shellLayoutOffset, shellLba, terminalCount,
  vtSwapGeometryOffset, vtSwapLba } from './cf-layout.mjs';

const qemu = process.argv[2] ?? 'qemu-system-i386';
const cf = process.argv[3] === 'virtual-cf';
const splitShell = process.env.BSD286_CF_SPLIT === '1';
const arenaSectors = splitShell ? 128 : 127;
const arenaKiB = arenaSectors + (splitShell ? 30 : 24);
const virtual = cf || process.argv[3] === 'virtual';
const scratch = mkdtempSync(join(tmpdir(), '286bsd-vga-'));
const serial = join(scratch, 'serial.txt');
const video = join(scratch, 'vga.bin');
const disk = cf ? process.argv[4] : virtual ? 'build/boot-at-test.img' : 'build/boot-test.img';
if (cf && splitShell) {
  const fixture = join(scratch, 'ansi-attrs');
  writeFileSync(fixture, '\x1b[0m\x1b[31;44mA\x1b[7mB\x1b[7mC\x1b[27mD\x1b[0mE\r\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'ansi-attrs', fixture]);
}
const guest = spawn(qemu, [
  '-machine', 'isapc', '-cpu', '486', '-m', cf ? '1M' : '9M', '-boot', cf ? 'c' : 'a', '-no-reboot',
  '-drive', 'file=' + disk + (cf ? ',if=ide,format=raw' : ',if=floppy,format=raw,readonly=on'),
  '-display', 'none', '-monitor', 'stdio', '-serial', 'file:' + serial,
], { stdio: ['pipe', 'ignore', 'inherit'] });
const closed = once(guest, 'close');
let processError;
guest.on('error', (error) => { processError = error; });

async function readWhen(path, ready) {
  const deadline = Date.now() + 5000;
  while (Date.now() < deadline && guest.exitCode === null) {
    if (processError) throw processError;
    let bytes;
    try {
      bytes = readFileSync(path);
    } catch (error) {
      if (error.code !== 'ENOENT') throw error;
    }
    if (bytes && ready(bytes)) return bytes;
    await pause(25);
  }
  throw new Error('Timed out waiting for ' + path);
}

async function key(name) {
  guest.stdin.write('sendkey ' + name + ' 25\n');
  await pause(60);
}

async function withDamagedByte(path, offset, check) {
  const fd = openSync(path, 'r+');
  const savedByte = Buffer.alloc(1);
  try {
    assert.equal(readSync(fd, savedByte, 0, 1, offset), 1);
    assert.equal(writeSync(fd, Buffer.from([savedByte[0] ^ 0x80]), 0, 1, offset), 1);
    try {
      await check();
    } finally {
      assert.equal(writeSync(fd, savedByte, 0, 1, offset), 1);
    }
  } finally {
    closeSync(fd);
  }
}

async function checkConsole() {
  for (const name of ['e', 'c', 'h', 'o', 'spc', 'h', 'e', 'l', 'o', 'left', 'l', 'ret']) await key(name);
  await readWhen(serial, (bytes) => bytes.includes('\r\nhello\r\n'));
  for (const name of ['up', 'ret']) await key(name);
  await readWhen(serial, (bytes) => bytes.toString().split('\r\nhello\r\n').length === 3);
  guest.stdin.write('pmemsave 0xb8000 4000 "' + video + '"\n');
  const image = await readWhen(video, (bytes) => bytes.length === 4000);
  const rows = Array.from({ length: 25 }, (_, row) => {
    const start = row * 160;
    return Array.from({ length: 80 }, (_, col) => String.fromCharCode(image[start + col * 2])).join('').trimEnd();
  });
  assert.equal(rows.filter((row) => row === 'hello').length, 2);
  assert.ok(rows.includes('at286% echo hello'));
  assert.ok(rows.some((row) => row.includes('atkbdc0: AT keyboard at 0x60/0x64')));
  for (const name of ['t', 'o', 'p', 'ret']) await key(name);
  await readWhen(serial, (bytes) => bytes.includes('286BSD top (q to quit)'));
  await key('q');
  await readWhen(serial, (bytes) => bytes.toString().endsWith('at286% '));
  for (const name of ['e', 'd', 'i', 't', 'spc', 'v', 'g', 'a', 'ret']) await key(name);
  await readWhen(serial, (bytes) => bytes.includes('Ctrl-W Save  Ctrl-X Exit'));
  for (const name of ['h', 'e', 'l', 'o', 'left', 'l', 'ret', 'o', 'k']) await key(name);
  await readWhen(serial, (bytes) => bytes.includes('\x1b[2;1Hoko\x1b[K\x1b[2;3H'));
  const frame = join(scratch, 'edit.bin');
  guest.stdin.write('pmemsave 0xb8000 4000 "' + frame + '"\n');
  const screen = await readWhen(frame, (bytes) => bytes.length === 4000);
  const row = (index) => screen.subarray(index * 160, (index + 1) * 160)
    .filter((_, offset) => offset % 2 === 0).toString().trimEnd();
  assert.equal(row(0), 'hell',
    JSON.stringify({ rows: Array.from({ length: 25 }, (_, index) => row(index)),
      serial: readFileSync(serial, 'latin1').slice(-700) }));
  assert.equal(row(1), 'oko');
  assert.equal(row(24), 'Ctrl-W Save  Ctrl-X Exit');
  await key('ctrl-w');
  await readWhen(serial, (bytes) => bytes.includes('Saved\x1b[K'));
  await key('ctrl-x');
  await readWhen(serial, (bytes) => bytes.toString().endsWith('at286% '));
  for (const name of ['c', 'a', 't', 'spc', 'v', 'g', 'a', 'ret']) await key(name);
  await readWhen(serial, (bytes) => bytes.includes('cat vga\r\nhell\r\noko'));
  for (const name of ['r', 'e', 'b', 'o', 'o', 't', 'ret']) await key(name);
  const result = await Promise.race([closed, pause(5000, undefined, { ref: false })]);
  assert.deepEqual(result, [0, null]);
  assert.ok(readFileSync(serial).includes('Rebooting'));
  console.log('Passed: AT keyboard editing, history, interactive top, VGA boot probes, full-screen editing, serial mirror, and reset.');
}

async function checkVirtualConsoles() {
  let dumps = 0;
  async function waitForPage(page, ready) {
    const deadline = Date.now() + 5000;
    const address = 0xb8000 + page * 4096;
    let cells;
    do {
      const frame = join(scratch, 'vt-' + dumps++ + '.bin');
      guest.stdin.write('pmemsave 0x' + address.toString(16) + ' 4000 "' + frame + '"\n');
      const bytes = await readWhen(frame, (data) => data.length === 4000);
      cells = bytes.filter((_, offset) => offset % 2 === 0).toString('latin1');
      if (ready(cells)) return bytes;
      await pause(35);
    } while (Date.now() < deadline);
    throw new Error('Unexpected ttyv' + page + ' contents: ' + cells.trimEnd().slice(-640));
  }
  async function type(text) {
    const names = { ' ': 'spc', '/': 'slash', '-': 'minus', '.': 'dot' };
    for (const character of text) await key(names[character] ?? character);
  }

  await key('alt-f2');
  await waitForPage(1, (cells) => cells.includes('/dev/ttyv1') && cells.includes('login: '));
  await type('guest');
  await key('ret');
  await waitForPage(1, (cells) => cells.includes('at286% ') &&
    (!splitShell || (cells.includes('guest@at286') && cells.includes('Terminal: /dev/ttyv1'))));
  await type('echo page');
  await key('alt-f4');
  await waitForPage(3, (cells) => cells.includes('/dev/ttyv3') && cells.includes('login: '));
  await type('games');
  await key('ret');
  await waitForPage(3, (cells) => cells.includes('at286% '));
  await key('alt-f1');
  await type('echo root');
  await key('ret');
  await readWhen(serial, (bytes) => bytes.includes('\r\nroot\r\n'));
  await type(splitShell ? 'ls -1 /dev' : 'ls /dev');
  await key('ret');
  const devices = await readWhen(serial, (bytes) => bytes.includes('\r\nttyv3\r\n'));
  assert.ok(!devices.includes('\r\nttyp0\r\n'));
  if (cf) {
    await type('meminfo');
    await key('ret');
    await readWhen(serial, (bytes) => bytes.includes(`Process arenas:      ${arenaKiB} KiB`));
    await type('swapctl');
    await key('ret');
    const status = await readWhen(serial, (bytes) => /console sectors written \d+, sectors read 0/.test(bytes));
    const written = Number(status.toString().match(/console sectors written (\d+)/)[1]);
    assert.ok(written > 0 && written < arenaSectors, status.toString());
    const diskBytes = readFileSync(disk);
    const firstSector = diskBytes.readUInt32LE(454);
    if (splitShell) {
      const shellBytes = diskBytes.readUInt16LE((firstSector + shellLba) * sectorBytes + 16);
      const templateSectors = 1 + Math.ceil(shellBytes / sectorBytes);
      const templateStatus = await readWhen(serial, (bytes) => /console template sectors read \d+\r\n/.test(bytes));
      const read = Number(templateStatus.toString().match(/console template sectors read (\d+)/)[1]);
      assert.ok(read >= templateSectors && written < templateSectors, templateStatus.toString());
      console.log(`Passed: ${read} CF template sectors read when parking a console.`);
    }
    console.log(`Passed: parking a console wrote ${written} of its ${arenaSectors} arena sectors.`);
    const swapStart = (firstSector + vtSwapLba) * sectorBytes;
    const swapEnd = swapStart + (terminalCount - 1) * arenaSectors * sectorBytes;
    const storedByte = diskBytes.subarray(swapStart, swapStart + arenaSectors * sectorBytes).findIndex((byte) => byte);
    assert.ok(storedByte >= 0, 'Expected a written console sector');
    await withDamagedByte(disk, swapStart + storedByte, async () => {
      await key('alt-f2');
      await type('echo recovered');
      await key('ret');
      await readWhen(serial, (bytes) => bytes.includes('\r\nrecovered\r\n'));
    });
    if (splitShell) {
      await key('alt-f4');
      const swapBefore = readFileSync(disk).subarray(swapStart, swapEnd);
      await withDamagedByte(disk, firstSector * sectorBytes + vtSwapGeometryOffset, async () => {
        await key('alt-f2');
        await type('echo parked');
        await key('ret');
        await waitForPage(3, (cells) => cells.split('parked').length === 3);
        assert.deepEqual(readFileSync(disk).subarray(swapStart, swapEnd), swapBefore);
      });
      await key('alt-f1');
      console.log('Passed: console swapping needs the expected disk geometry before writing any sector.');
      await withDamagedByte(disk, (firstSector + shellLba + 1) * sectorBytes, async () => {
        await key('alt-f2');
        await key('alt-f4');
        await type('echo intact');
        await key('ret');
        await waitForPage(3, (cells) => cells.split('intact').length === 3);
        await key('alt-f1');
      });
      console.log('Passed: a damaged template did not lose either console session.');
    }
    if (splitShell) {
      const marker = '--More--';
      await type('more /usr/src/docs/command-tour.md');
      await key('ret');
      const screen = await waitForPage(0, (cells) => cells.includes(marker));
      const cells = screen.filter((_, offset) => offset % 2 === 0).toString('latin1');
      const start = cells.indexOf(marker) * 2 + 1;
      for (let char = 0; char < marker.length; char++) assert.equal(screen[start + 2 * char], 0x70);
      await key('q');
      await readWhen(serial, (bytes) => bytes.toString().endsWith('at286% '));
      await type('cat /spool/ansi-attrs');
      await key('ret');
      const attributes = await waitForPage(0, (cells) => cells.includes('ABCDE'));
      const text = attributes.filter((_, offset) => offset % 2 === 0).toString('latin1');
      const row = text.indexOf('ABCDE') * 2 + 1;
      const colors = Array.from({length: 5}, (_, index) => attributes[row + 2 * index]);
      assert.deepEqual(colors, [0x14, 0x41, 0x41, 0x14, 0x07]);
      await type('rm /spool/ansi-attrs');
      await key('ret');
      await readWhen(serial, (bytes) => bytes.toString().endsWith('at286% '));
      console.log('Passed: the VGA pager uses reverse video, and SGR 7, 27 and 0 preserve or restore the selected colors.');
    }
    await type('edit /spool/note');
    await key('ret');
    await readWhen(serial, (bytes) => bytes.includes('Ctrl-W Save  Ctrl-X Exit'));
    await type('from the editor');
    if (splitShell) {
      await key('ctrl-f');
      await type('editor');
      await key('ret');
      await readWhen(serial, (bytes) => bytes.includes('Found\x1b[K'));
      await key('ctrl-g');
      await type('1');
      await key('ret');
      await waitForPage(0, (cells) => cells.includes('Line selected'));
    }
    await key('ctrl-w');
    await readWhen(serial, (bytes) => bytes.includes('Saved\x1b[K'));
    await key('ctrl-x');
    await readWhen(serial, (bytes) => bytes.toString().endsWith('at286% '));
    await type('cat /spool/note');
    await key('ret');
    await readWhen(serial, (bytes) => bytes.includes('cat /spool/note\r\nfrom the editor'));
    await type('bro');
    await key('tab');
    await type('/spool');
    await key('ret');
    await waitForPage(0, (cells) => cells.includes('> note') && cells.includes('Enter Open'));
    await key('q');
    await waitForPage(0, (cells) => cells.startsWith('at286% '));
  }
  await key('alt-f2');
  await type('one');
  await key('ret');
  await waitForPage(1, (cells) => cells.split('pageone').length === 3);
  assert.ok(!readFileSync(serial).includes('pageone'));

  if (cf && splitShell) {
    const diskBytes = readFileSync(disk);
    const partition = diskBytes.readUInt32LE(454);
    const header = (partition + shellLba) * sectorBytes;
    const layout = header + shellLayoutOffset;
    const locations = layout + shellLayoutMagic.length;
    assert.deepEqual(diskBytes.subarray(layout, locations), shellLayoutMagic);
    const editorSectors = diskBytes.readUInt16LE(header + 22);
    const editorLba = diskBytes.readUInt16LE(locations + 2);
    const editorStart = (partition + editorLba) * sectorBytes;
    assert.ok(editorSectors > 0, 'Expected a disk-backed editor overlay');

    async function readSwapInfo() {
      const start = readFileSync(serial).length;
      await type('swapctl');
      await key('ret');
      const output = (await readWhen(serial, (bytes) => /console overlay sectors read \d+\r\n/.test(bytes.subarray(start))))
        .subarray(start).toString();
      return {
        writes: Number(output.match(/console sectors written (\d+)/)[1]),
        reads: Number(output.match(/console overlay sectors read (\d+)/)[1]),
      };
    }

    await key('alt-f1');
    const before = await readSwapInfo();
    await key('alt-f2');
    await type('edit saved');
    await key('ret');
    await waitForPage(1, (cells) => cells.includes('Ctrl-W Save  Ctrl-X Exit'));
    await type('parked text');
    await key('alt-f4');
    await key('alt-f1');
    const saved = await readSwapInfo();
    assert.equal(saved.reads - before.reads, editorSectors);
    assert.ok(saved.writes > before.writes);
    console.log(`Passed: parking the editor wrote ${saved.writes - before.writes} arena sectors after checking ${editorSectors} overlay sectors.`);
    await key('alt-f4');
    await withDamagedByte(disk, editorStart + 128, async () => {
      await key('alt-f2');
      await type('echo other console');
      await key('ret');
      await waitForPage(3, (cells) => cells.split('other console').length === 3);
    });
    console.log('Passed: a damaged editor overlay did not switch away from the usable console.');
    await key('alt-f2');
    await key('ctrl-w');
    await waitForPage(1, (cells) => cells.includes('parked text') && cells.includes('Saved'));
    await key('ctrl-x');
    await type('cat saved');
    await key('ret');
    await waitForPage(1, (cells) => {
      const command = cells.indexOf('cat saved');
      return command >= 0 && cells.indexOf('parked text', command) > command;
    });
    console.log('Passed: a parked console resumed its active editor and saved the original buffer.');

    await type('edit saved');
    await key('ret');
    await waitForPage(1, (cells) => cells.includes('Ctrl-W Save  Ctrl-X Exit'));
    await type('safe ');
    await withDamagedByte(disk, editorStart + 128, async () => {
      await key('alt-f4');
      await key('alt-f2');
      await key('ctrl-w');
      await waitForPage(1, (cells) => cells.includes('safe parked text') && cells.includes('Saved'));
    });
    await key('ctrl-x');
    console.log('Passed: an overlay damaged during parking was saved from RAM and resumed intact.');
  }

  await type('exit');
  await key('ret');
  await waitForPage(1, (cells) => cells.includes('logout') && cells.includes('/dev/ttyv1') && cells.includes('login: '));
  await key('alt-f4');
  await type('whoami');
  await key('ret');
  const identity = 'at286% whoami'.padEnd(80) + 'games'.padEnd(80) + 'at286% ';
  await waitForPage(3, (cells) => cells.includes(identity));
  console.log('Passed: AT virtual consoles, independent VGA pages and edit state, login and logout, and the ttyv0 serial mirror.');
  if (cf) console.log(`Passed: CF console swap with ${arenaKiB} KiB of resident arenas and recovery from a damaged swap image.`);
}

try {
  await readWhen(serial, (bytes) => bytes.includes('at286% '));
  if (virtual) await checkVirtualConsoles();
  else await checkConsole();
} finally {
  guest.kill();
  await closed.catch(() => {});
  rmSync(scratch, { recursive: true, force: true });
}
