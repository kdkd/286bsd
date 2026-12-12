import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import {
  closeSync, constants, copyFileSync, ftruncateSync, mkdtempSync, openSync, readFileSync, readSync, rmSync,
  writeFileSync, writeSync,
} from 'node:fs';
import { once } from 'node:events';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [source, qemu = 'qemu-system-i386'] = process.argv.slice(2);
assert.ok(source, 'Provide a disk-loaded CF boot image');
const scratch = mkdtempSync(join(tmpdir(), '286bsd-bmp-'));
const image = join(scratch, 'disk.img');
const uart = join(scratch, 'uart');
const screenshot = join(scratch, 'screen.ppm');

const width = 97;
const height = 63;
const stride = (width + 3) & ~3;
const offset = 75;
const colors = [[0, 0, 0], [255, 0, 0], [0, 255, 0], [0, 0, 255]];

function makeBitmap(topDown) {
  const bytes = Buffer.alloc(offset + stride * height);
  bytes.write('BM');
  bytes.writeUInt32LE(bytes.length, 2);
  bytes.writeUInt32LE(offset, 10);
  bytes.writeUInt32LE(40, 14);
  bytes.writeInt32LE(width, 18);
  bytes.writeInt32LE(topDown ? -height : height, 22);
  bytes.writeUInt16LE(1, 26);
  bytes.writeUInt16LE(8, 28);
  bytes.writeUInt32LE(colors.length, 46);
  for (const [index, [red, green, blue]] of colors.entries()) {
    bytes.set([blue, green, red, 0], 54 + 4 * index);
  }
  for (let y = 0; y < height; y++) {
    const row = offset + stride * (topDown ? y : height - 1 - y);
    for (let x = 0; x < width; x++) {
      bytes[row + x] = y < 31 ? (x < 48 ? 1 : 2) : (x < 48 ? 3 : 0);
    }
  }
  return bytes;
}

function addFatFixture() {
  const bytesPerSector = 512;
  const sectors = 16384;
  const bsd = readFileSync(image);
  const start = bsd.length / bytesPerSector;
  const dosImage = join(scratch, 'dos.img');
  const fd = openSync(dosImage, 'wx');
  ftruncateSync(fd, sectors * bytesPerSector);
  closeSync(fd);
  execFileSync('mformat', ['-i', dosImage, '-t', '32', '-h', '16', '-n', '32', '-c', '2', '-H', String(start), '::']);
  for (const [name, length] of [['WORK.BIN', 32767], ['BROKEN.BIN', 2048]]) {
    const local = join(scratch, name);
    const data = Buffer.from(Array.from({ length }, (_, index) => (index * 47 + (index >> 8)) & 255));
    writeFileSync(local, data);
    execFileSync('mcopy', ['-i', dosImage, local, '::/' + name]);
  }
  const dos = readFileSync(dosImage);
  const fatStart = dos.readUInt16LE(14) * bytesPerSector;
  const fatSize = dos.readUInt16LE(22) * bytesPerSector;
  const fatCopies = dos[16];
  const root = fatStart + fatSize * fatCopies;
  const broken = dos.indexOf('BROKEN  BIN', root);
  assert.ok(broken >= root && broken < root + dos.readUInt16LE(17) * 32);
  const cluster = dos.readUInt16LE(broken + 26);
  for (let index = 0; index < fatCopies; index++) {
    dos.writeUInt16LE(0xffff, fatStart + index * fatSize + 2 * cluster);
  }

  const partitionTypes = [4, 6, 14];
  const entries = [446, 462, 478, 494];
  const slot = entries.find(offset => partitionTypes.includes(bsd[offset + 4])) ??
    entries.find(offset => bsd[offset + 4] === 0);
  assert.ok(slot, 'The VGA test needs a partition slot for its FAT16 fixture');
  bsd.fill(0, slot, slot + 16);
  bsd[slot + 4] = 6;
  bsd.writeUInt32LE(start, slot + 8);
  bsd.writeUInt32LE(sectors, slot + 12);
  writeFileSync(image, Buffer.concat([bsd, dos]));
}

copyFileSync(source, image);
for (const [name, bytes] of [
  ['bottom.bmp', makeBitmap(false)],
  ['top.bmp', makeBitmap(true)],
  ['short.bmp', makeBitmap(true).subarray(0, 112)],
]) {
  const file = join(scratch, name);
  writeFileSync(file, bytes);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', image, name, file]);
}
addFatFixture();

execFileSync('mkfifo', [uart + '.in', uart + '.out']);
const serialIn = openSync(uart + '.in', constants.O_RDWR | constants.O_NONBLOCK);
const serialOut = openSync(uart + '.out', constants.O_RDWR | constants.O_NONBLOCK);
const guest = spawn(qemu, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
  '-drive', 'file=' + image + ',if=ide,format=raw',
  '-display', 'none', '-monitor', 'none', '-serial', 'pipe:' + uart, '-qmp', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let processError;
guest.on('error', error => { processError = error; });

let serial = '';
const serialBytes = Buffer.alloc(4096);
function readSerial() {
  try {
    for (;;) {
      const size = readSync(serialOut, serialBytes, 0, serialBytes.length, null);
      if (!size) return;
      serial += serialBytes.toString('latin1', 0, size);
    }
  } catch (error) {
    if (!['EAGAIN', 'EWOULDBLOCK'].includes(error.code)) throw error;
  }
}

let greeting = false;
let incoming = '';
let nextId = 0;
const replies = new Map();
guest.stdout.setEncoding('utf8');
guest.stdout.on('data', chunk => {
  incoming += chunk;
  let lineEnd;
  while ((lineEnd = incoming.indexOf('\n')) >= 0) {
    const message = JSON.parse(incoming.slice(0, lineEnd));
    incoming = incoming.slice(lineEnd + 1);
    if (message.QMP) greeting = true;
    const handler = replies.get(message.id);
    if (handler) {
      replies.delete(message.id);
      handler(message);
    }
  }
});

function execute(command, args = {}) {
  const id = ++nextId;
  return new Promise((resolve, reject) => {
    const timeout = setTimeout(() => reject(new Error('QMP timeout: ' + command)), 4000);
    replies.set(id, response => {
      clearTimeout(timeout);
      if (response.error) reject(new Error(JSON.stringify(response.error)));
      else resolve(response.return);
    });
    guest.stdin.write(JSON.stringify({ execute: command, arguments: args, id }) + '\n');
  });
}

async function waitFor(label, check) {
  const deadline = Date.now() + 12000;
  while (Date.now() < deadline && guest.exitCode === null) {
    if (processError) throw processError;
    readSerial();
    const result = await check();
    if (result) return result;
    await pause(25);
  }
  throw new Error('Waiting for ' + label + ': ' + JSON.stringify(serial.slice(-700)));
}

async function capture() {
  await execute('screendump', { filename: screenshot });
  const data = readFileSync(screenshot);
  const header = data.toString('ascii', 0, 60).match(/^P6\s+(\d+)\s+(\d+)\s+255\n/);
  assert.ok(header, 'Expected a QEMU PPM screenshot');
  return {
    width: Number(header[1]),
    height: Number(header[2]),
    pixels: data.subarray(header[0].length),
  };
}

function colorAt(frame, x, y, expected) {
  const column = Math.floor(x * frame.width / 320);
  const row = Math.floor(y * frame.height / 200);
  const offset = 3 * (row * frame.width + column);
  return expected.every((value, channel) => Math.abs(frame.pixels[offset + channel] - value) <= 7);
}

async function waitForBitmap(label) {
  return waitFor(label, async () => {
    const shot = await capture();
    return colorAt(shot, 125, 80, colors[1]) && colorAt(shot, 185, 80, colors[2]) &&
      colorAt(shot, 125, 120, colors[3]) && colorAt(shot, 185, 120, colors[0]) &&
      colorAt(shot, 30, 30, colors[0]) && shot;
  });
}

async function waitForEditor(label) {
  return waitFor(label, async () => {
    const shot = await capture();
    if (!colorAt(shot, 315, 11, [224, 229, 232]) || !colorAt(shot, 315, 185, [224, 229, 232])) return false;
    let ink = 0;
    for (let x = 8; x < 72; x++) {
      for (let y = 8; y < 16; y++) {
        if (colorAt(shot, x, y, [20, 33, 52])) ink++;
      }
    }
    return ink > 10;
  });
}

async function checkDesktop() {
  const selection = [39, 87, 162];
  const listBackground = [20, 33, 52];
  const path = '/spool/Workspace';
  serial = '';
  for (const command of [
    'mkdir ' + path, 'mkdir ' + path + '/Docs',
    'write ' + path + '/README workstation',
    'write ' + path + '/Docs/Inside nested-editor-file',
    'cp /spool/bottom.bmp ' + path + '/picture.bmp',
  ]) {
    serial = '';
    writeSync(serialIn, command + '\r');
    await waitFor(command, () => serial.endsWith('at286% '));
  }
  writeSync(serialIn, 'desk ' + path + '\r');
  const parent = await waitFor('file browser', async () => {
    const shot = await capture();
    return colorAt(shot, 315, 27, selection) && colorAt(shot, 315, 35, listBackground) && shot;
  });
  let titlePixels = 0;
  for (let x = 0; x < 96; x++) {
    for (let y = 0; y < 8; y++) {
      if (colorAt(parent, x, y, [220, 231, 243])) titlePixels++;
    }
  }
  assert.ok(titlePixels > 20, 'The BIOS font did not render the title');
  writeSync(serialIn, '\x1b[B');
  await waitFor('selection moves down', async () => {
    const shot = await capture();
    return colorAt(shot, 315, 27, listBackground) && colorAt(shot, 315, 35, selection);
  });
  writeSync(serialIn, '\x1b[A\r');
  await waitFor('nested directory', async () => {
    const shot = await capture();
    const rowBytes = shot.width * (shot.height / 25) * 3;
    return colorAt(shot, 315, 27, selection) &&
      !shot.pixels.subarray(rowBytes, 2 * rowBytes).equals(parent.pixels.subarray(rowBytes, 2 * rowBytes));
  });
  serial = '';
  writeSync(serialIn, '\r');
  await waitForEditor('nested file opens in the graphical editor');
  await execute('input-send-event', { events: [
    { type: 'rel', data: { axis: 'x', value: -118 } },
    { type: 'rel', data: { axis: 'y', value: -88 } },
  ] });
  await waitFor('cursor moves over the text', async () => colorAt(await capture(), 42, 12, [255, 255, 255]));
  await execute('input-send-event', { events: [{ type: 'btn', data: { button: 'left', down: true } }] });
  await waitFor('click places the editor caret', async () => colorAt(await capture(), 47, 15, [20, 33, 52]));
  await execute('input-send-event', { events: [{ type: 'btn', data: { button: 'left', down: false } }] });
  const savedCopy = path + '/Docs/abcdefghijklmnopqrstuvwxyz012345';
  writeSync(serialIn, 'X\x17\x0f' + savedCopy + '\r\x18');
  await waitFor('editor returns to its directory', async () => colorAt(await capture(), 315, 27, selection));
  writeSync(serialIn, 'q');
  await waitFor('browser returns to the shell', () => serial.endsWith('at286% '));

  serial = '';
  for (const file of [path + '/Docs/Inside', savedCopy]) {
    serial = '';
    writeSync(serialIn, 'cat ' + file + '\r');
    await waitFor('graphical edit saved to CF', () => serial.includes('nesteXd-editor-file') && serial.endsWith('at286% '));
  }
  serial = '';
  writeSync(serialIn, 'rm ' + savedCopy + '\r');
  await waitFor('save-as copy removed after verification', () => serial.endsWith('at286% '));

  writeSync(serialIn, 'desk ' + path + '\r');
  await waitFor('browser reopens', async () => colorAt(await capture(), 315, 27, selection));
  writeSync(serialIn, '\x1b[B\x1b[B\r');
  await waitForBitmap('bitmap opened from the file browser');
  serial = '';
  writeSync(serialIn, 'q');
  await waitFor('bitmap viewer returns to the selected file', async () => colorAt(await capture(), 315, 43, selection));
  writeSync(serialIn, 'q');
  await waitFor('browser returns to the shell', () => serial.endsWith('at286% '));

  serial = '';
  writeSync(serialIn, 'desk ' + path + '\r');
  await waitFor('browser ready for a new directory', async () => colorAt(await capture(), 315, 27, selection));
  writeSync(serialIn, 'm');
  await waitFor('directory name prompt', () => serial.includes('Name: '));
  writeSync(serialIn, 'Created\r');
  await waitFor('browser resumes after mkdir', async () => colorAt(await capture(), 315, 27, selection));
  serial = '';
  writeSync(serialIn, 'q');
  await waitFor('browser quits', () => serial.endsWith('at286% '));
  serial = '';
  writeSync(serialIn, 'ls -1 ' + path + '\r');
  await waitFor('directory exists', () => serial.includes('\r\nCreated\r\n') && serial.endsWith('at286% '));
  console.log('Passed: desk opens nested files, places the editor caret by mouse, saves edits and copies, and creates a directory.');
}

async function checkMouse() {
  const white = [255, 255, 255];
  const background = [20, 33, 52];
  const selection = [39, 87, 162];
  serial = '';
  writeSync(serialIn, 'desk /spool/Workspace\r');
  await waitFor('mouse pointer', async () => colorAt(await capture(), 160, 100, white));
  await execute('input-send-event', { events: [
    { type: 'rel', data: { axis: 'x', value: -80 } },
    { type: 'rel', data: { axis: 'y', value: -64 } },
  ] });
  await waitFor('mouse movement with its old pixels restored', async () => {
    const shot = await capture();
    return colorAt(shot, 80, 36, white) && colorAt(shot, 160, 100, background);
  });

  function left(down) {
    return execute('input-send-event', { events: [{ type: 'btn', data: { button: 'left', down } }] });
  }
  await left(true);
  await waitFor('mouse selects README', async () => colorAt(await capture(), 315, 36, selection));
  await left(false);
  await pause(60);
  await left(true);
  await left(false);
  await waitForEditor('mouse double-click opens README');
  writeSync(serialIn, '\x18');
  await waitFor('mouse-opened editor returns to the file browser', async () => colorAt(await capture(), 315, 36, selection));
  await left(false);
  writeSync(serialIn, 'q');
  await waitFor('keyboard works after leaving graphics', () => serial.endsWith('at286% '));
  console.log('Passed: PS/2 mouse movement, cursor restoration, click selection, and double-click open.');
}

async function checkNativeGraphics(textHeight) {
  const directory = '/spool/VgaApps';
  const program = directory + '/vgademo';
  serial = '';
  writeSync(serialIn, 'mkdir ' + directory + '\r');
  await waitFor('native applications directory', () => serial.endsWith('at286% '));
  serial = '';
  writeSync(serialIn, 'cc -o ' + program + ' /usr/src/usr.bin/vgademo/vgademo.c\r');
  await waitFor('guest compiles vgademo', () =>
    serial.includes('cc: wrote ' + program) && serial.endsWith('at286% '));

  function nativeFrame() {
    return waitFor('native VGA frame and pointer', async () => {
      const shot = await capture();
      return colorAt(shot, 315, 11, [33, 125, 136]) && colorAt(shot, 315, 100, [20, 33, 52]) &&
        colorAt(shot, 160, 100, [255, 255, 255]);
    });
  }

  serial = '';
  writeSync(serialIn, 'desk ' + directory + '\r');
  const selected = async () => colorAt(await capture(), 315, 27, [39, 87, 162]);
  await waitFor('desktop lists the compiled program', selected);
  writeSync(serialIn, 'x');
  await nativeFrame();
  await execute('input-send-event', { events: [{ type: 'btn', data: { button: 'left', down: false } }] });
  await execute('input-send-event', { events: [
    { type: 'rel', data: { axis: 'x', value: 20 } },
    { type: 'rel', data: { axis: 'y', value: 8 } },
  ] });
  await waitFor('native program polls the pointer', async () => colorAt(await capture(), 180, 108, [255, 255, 255]));
  for (const down of [true, false]) {
    await execute('input-send-event', { events: [{ type: 'btn', data: { button: 'left', down } }] });
  }
  await waitFor('native program exits on a mouse click', () => serial.includes('Press a key to return to Files'));
  writeSync(serialIn, 'q');
  await waitFor('native program returns to its selection', selected);
  writeSync(serialIn, 'q');
  await waitFor('desk returns to shell after running native program', () => serial.endsWith('at286% '));

  for (const key of ['q', '\x03', '\x1a']) {
    serial = '';
    writeSync(serialIn, program + '\r');
    await nativeFrame();
    writeSync(serialIn, key);
    await waitFor('native program restores the console', async () =>
      serial.endsWith('at286% ') && (await capture()).height === textHeight);
  }

  serial = '';
  writeSync(serialIn, program + ' &\r');
  await waitFor('background program is denied the display', () =>
    serial.includes('vgademo: run in the foreground on ttyv0'));
  assert.equal((await capture()).height, textHeight);
  console.log('Passed: a native VGA program runs from desk, uses the mouse and keyboard, and restores text on exit, interrupt, and stop.');
}

async function checkClipboard() {
  const workspace = '/spool/Workspace';
  const from = workspace + '/Docs';
  const to = workspace + '/Created';
  async function command(line, expected = '') {
    serial = '';
    writeSync(serialIn, line + '\r');
    await waitFor(line, () => serial.includes(expected) && serial.endsWith('at286% '));
  }
  await command('cp /spool/bottom.bmp ' + from + '/copy.bmp');
  await command('write ' + from + '/occupied source');
  await command('write ' + to + '/occupied keep');
  await command('mkdir ' + from + '/Nested');
  await command('write ' + from + '/Nested/Leaf move-subtree');

  serial = '';
  writeSync(serialIn, 'desk ' + from + '\r');
  await waitFor('clipboard source listing', async () => colorAt(await capture(), 315, 27, [39, 87, 162]));
  const parent = '\x1b[D';
  const down = '\x1b[B';
  const moveToDestination = parent + down.repeat(3) + '\r';
  const moveToSource = parent + '\r';
  writeSync(serialIn, '\x18' + moveToDestination + '\x16' + moveToSource);
  writeSync(serialIn, '\x03' + moveToDestination + '\x16' + moveToSource);
  writeSync(serialIn, down + '\x03' + moveToDestination + '\x16q');
  await waitFor('desktop copy and cut finish', () => serial.endsWith('at286% '));

  await command('cat ' + to + '/Inside', 'nesteXd-editor-file');
  await command('ls -1 ' + from, '\r\ncopy.bmp\r\n');
  assert.ok(!serial.includes('\r\nInside\r\n'), 'Moved file still exists at the source');
  await command('cmp -s ' + from + '/copy.bmp ' + to + '/copy.bmp');
  await command('echo $?', '\r\n0\r\n');
  await command('cat ' + to + '/occupied', '\r\nkeep\r\n');

  serial = '';
  writeSync(serialIn, 'desk ' + from + '\r');
  await waitFor('directory clipboard listing', async () => colorAt(await capture(), 315, 27, [39, 87, 162]));
  writeSync(serialIn, down.repeat(2) + '\x18' + moveToDestination + '\x16q');
  await waitFor('desktop directory move finishes', () => serial.endsWith('at286% '));
  await command('cat ' + to + '/Nested/Leaf', 'move-subtree');
  await command('ls -1 ' + from, '\r\ncopy.bmp\r\n');
  assert.ok(!serial.includes('\r\nNested\r\n'), 'Moved directory still exists at the source');
  console.log('Passed: desk copies a multi-sector file, moves a file and directory, and preserves an existing paste destination.');
}

async function checkReadOnlyImport() {
  const imported = '/spool/Imported';
  const sources = '/usr/src/usr.bin/vgademo';
  async function command(line, expected = '') {
    serial = '';
    writeSync(serialIn, line + '\r');
    await waitFor(line, () => serial.includes(expected) && serial.endsWith('at286% '));
  }
  const waitForDesk = label => waitFor(label, async () => colorAt(await capture(), 315, 4, [32, 52, 80]));
  async function goTo(path) {
    serial = '';
    writeSync(serialIn, '\x0c');
    await waitFor('desktop location prompt', () => serial.includes('Path: '));
    writeSync(serialIn, path + '\r');
    await waitForDesk(path);
  }
  await command('mkdir ' + imported);
  await command('mount_msdos', 'Mounted primary FAT16 partition');
  serial = '';
  writeSync(serialIn, 'desk /mnt/dos\r');
  await waitForDesk('FAT16 listing');
  writeSync(serialIn, '\x03');
  await goTo(imported);
  writeSync(serialIn, '\x16');
  await goTo('/mnt/dos');
  writeSync(serialIn, '\x1b[B\x03');
  await goTo(imported);
  writeSync(serialIn, '\x16');
  await goTo(sources);
  writeSync(serialIn, '\x03');
  await goTo(imported);
  writeSync(serialIn, '\x16q');
  await waitFor('desktop imports finish', () => serial.endsWith('at286% '));

  await command('cmp -s /mnt/dos/WORK.BIN ' + imported + '/WORK.BIN');
  await command('echo $?', '\r\n0\r\n');
  await command('ls -1 ' + imported, '\r\nvgademo.c\r\n');
  assert.ok(!serial.includes('BROKEN.BIN'), 'A truncated source published a partial copy');
  await command('cmp -s ' + sources + '/vgademo.c ' + imported + '/vgademo.c');
  await command('echo $?', '\r\n0\r\n');
  console.log('Passed: desk imports exact FAT16 and stock files and leaves no partial file after a broken FAT chain.');
}

let passed = false;
try {
  await waitFor('monitor greeting', () => greeting);
  await execute('qmp_capabilities');
  await waitFor('initial prompt', () => serial.endsWith('at286% '));
  writeSync(serialIn, 'clear\recho console-sentinel\r');
  await waitFor('text sentinel', () => serial.includes('\r\nconsole-sentinel\r\n') && serial.endsWith('at286% '));
  const before = await capture();
  const textBytes = before.width * 32 * 3;

  for (const name of ['bottom.bmp', 'top.bmp']) {
    serial = '';
    writeSync(serialIn, 'viewbmp /spool/' + name + '\r');
    const frame = await waitForBitmap(name + ' colors');
    assert.equal(frame.width % 320, 0);
    assert.equal(frame.height % 200, 0);
    writeSync(serialIn, 'q');
    await waitFor('text console restored', () => serial.endsWith('at286% '));
    const restored = await capture();
    assert.equal(restored.width, before.width);
    assert.equal(restored.height, before.height);
    assert.ok(restored.pixels.subarray(0, textBytes).equals(before.pixels.subarray(0, textBytes)),
      'The original console text or font changed');
  }

  serial = '';
  writeSync(serialIn, 'viewbmp /spool/short.bmp\r');
  await waitFor('truncated bitmap rejected', () =>
    serial.includes('viewbmp: expected an uncompressed 8-bit BMP') && serial.endsWith('at286% '));
  console.log('Passed: VGA displays padded BMP rows in both orientations and restores text pixels.');
  await checkDesktop();
  await checkMouse();
  await checkClipboard();
  await checkReadOnlyImport();
  await checkNativeGraphics(before.height);
  passed = true;
} finally {
  guest.kill();
  await closed;
  closeSync(serialIn);
  closeSync(serialOut);
  if (passed) rmSync(scratch, { recursive: true });
  else console.error('VGA test files retained in ' + scratch);
}
