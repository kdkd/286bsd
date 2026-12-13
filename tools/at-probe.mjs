import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { closeSync, constants, openSync, readFileSync, readSync, writeFileSync, writeSync } from 'node:fs';
import { setTimeout as pause } from 'node:timers/promises';
import { parseArgs } from 'node:util';
import { decodeUu } from './uu.mjs';

const { values } = parseArgs({ options: {
  serial: { type: 'string' },
  image: { type: 'string' },
  'cf-image': { type: 'string' },
  disk: { type: 'string' },
  ram: { type: 'string' },
  baud: { type: 'string', default: '115200' },
  'boot-wait': { type: 'string' },
  'command-wait': { type: 'string' },
  'wait-for-prompt': { type: 'boolean' },
  live: { type: 'boolean' },
  'serial-log': { type: 'string' },
  'dos-loader': { type: 'string' },
  'dos-image': { type: 'string' },
  'byte-delay': { type: 'string' },
  prompt: { type: 'string', default: 'at286% ' },
  command: { type: 'string', multiple: true },
  'check-status': { type: 'boolean' },
  put: { type: 'string' },
  to: { type: 'string' },
  get: { type: 'string' },
  out: { type: 'string' },
  export: { type: 'string' },
} });
const cfImage = values['cf-image'];
if ([values.serial, values.image, cfImage].filter(Boolean).length !== 1 || (values.disk && !values.image) ||
    Boolean(values.put) !== Boolean(values.to) || Boolean(values.get) !== Boolean(values.out)) {
  throw new Error('Usage: node tools/at-probe.mjs (--serial DEVICE | --image FLOPPY [--disk IDE] | --cf-image DISK) ' +
    '[--ram SIZE] [--baud RATE] [--boot-wait SECONDS] [--command-wait SECONDS] [--byte-delay MS] ' +
    '[--dos-loader NAME.COM [--dos-image NAME.IMG] | --wait-for-prompt] [--live] [--serial-log FILE] ' +
    '[--prompt TEXT] [--put LOCAL --to GUEST] [--command LINE]... [--check-status] [--get GUEST --out LOCAL] [--export FILE]');
}
if (!['1200', '2400', '4800', '9600', '19200', '38400', '57600', '115200'].includes(values.baud)) {
  throw new Error('Unsupported serial baud rate');
}
if (values.ram !== undefined && (values.serial || !/^[1-9]\d*[KMG]?$/i.test(values.ram))) {
  throw new Error('Use --ram with a QEMU image and a memory size such as 4M');
}
const bootWait = Number(values['boot-wait'] ?? (values.serial ? 240 : 30));
const commandWait = Number(values['command-wait'] ?? (values.serial ? 120 : 12));
const minByteDelay = Math.max(8, Math.ceil(12000 / Number(values.baud)));
const defaultByteDelay = values.serial && Number(values.baud) <= 9600 ? 100 : minByteDelay;
const byteDelay = Number(values['byte-delay'] ?? defaultByteDelay);
const dosLoader = values['dos-loader'];
const dosImage = values['dos-image'];
if (!Number.isInteger(bootWait) || bootWait < 1 || bootWait > 900) {
  throw new Error('Use --boot-wait with 1 to 900 seconds');
}
if (!Number.isInteger(commandWait) || commandWait < 1 || commandWait > 86400) {
  throw new Error('Use --command-wait with 1 to 86400 seconds');
}
if (!Number.isInteger(byteDelay) || byteDelay < minByteDelay || byteDelay > 500 ||
    (values['byte-delay'] !== undefined && !values.serial)) {
  throw new Error('Use --byte-delay on a serial device with ' + minByteDelay + ' to 500 milliseconds');
}
if (dosLoader !== undefined && (!values.serial || !/^[A-Z\d_-]{1,8}\.COM$/i.test(dosLoader))) {
  throw new Error('--dos-loader requires a serial device and an 8.3 COM filename on drive C');
}
if (dosImage !== undefined && (!dosLoader || !/^[A-Z\d_-]{1,8}\.IMG$/i.test(dosImage))) {
  throw new Error('--dos-image requires --dos-loader and an 8.3 IMG filename on drive C');
}
if (values['wait-for-prompt'] && dosLoader) {
  throw new Error('Use --wait-for-prompt to wait for 286BSD without launching a DOS loader');
}
if (values.get && !/^\/[a-zA-Z0-9/_.-]{1,62}$/.test(values.get)) {
  throw new Error('--get requires an absolute 286BSD path of up to 63 bytes');
}

let upload;
if (values.put) {
  if (!/^\/(?:root|tmp|spool)\/[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,50}$/.test(values.to)) {
    throw new Error('--to requires a new file in /root, /tmp, or /spool');
  }
  const local = readFileSync(values.put, 'latin1');
  const lines = local.replace(/\r\n/g, '\n').split('\n');
  if (lines.at(-1) === '') lines.pop();
  if (lines.some((line) => !/^[ -~]{0,159}$/.test(line) || line === '.')) {
    throw new Error('Serial upload requires printable ASCII, at most 159 bytes per line, and no lone period');
  }
  const bytes = Buffer.from(lines.map((line) => line + '\r\n').join(''), 'ascii');
  const limit = values.to.startsWith('/spool/') ? 2815 : 511;
  if (bytes.length > limit) throw new Error(`Serial upload exceeds the guest file limit of ${limit} bytes with CRLF`);
  upload = { lines, bytes };
}
for (const line of values.command ?? []) {
  if (!/^[ -~]{1,159}$/.test(line)) throw new Error('--command requires one printable ASCII line of up to 159 bytes');
}

const prompt = values.prompt;
if (!/^[ -~]{1,159}$/.test(prompt)) {
  throw new Error('--prompt requires 1 to 159 printable ASCII bytes');
}
const escapedPrompt = prompt.replace(/[.*+?^$(){}|[\]\\]/g, '\\$&');
const bootPrompt = new RegExp('(?:^|[\\r\\n])(' + escapedPrompt + '|[A-Za-z]:\\\\[^\\r\\n>]*> *)$');
let transcript = '';
let fault;
let emulator;
let emulatorStatus;
let closed;
let serial;
let priorSerialMode;
let serialLog;
const sttyFlags = process.platform === 'linux' ? '-F' : '-f';
const incoming = Buffer.alloc(8192);

function receive(bytes) {
  transcript += bytes.toString('latin1');
  if (values.live) process.stdout.write(bytes);
  if (serialLog !== undefined && writeSync(serialLog, bytes) !== bytes.length) {
    throw new Error('Could not write the complete serial log entry');
  }
}

function showResponse(response) {
  if (!values.live) process.stdout.write(response);
}

function readSerial() {
  if (serial === undefined) return;
  try {
    let count;
    do {
      count = readSync(serial, incoming, 0, incoming.length, null);
      if (count) receive(incoming.subarray(0, count));
    } while (count === incoming.length);
  } catch (error) {
    if (error.code !== 'EAGAIN' && error.code !== 'EWOULDBLOCK') throw error;
  }
}

async function writeSerial(data) {
  for (let index = 0; index < data.length; index++) {
    const deadline = Date.now() + 1000;
    for (;;) {
      try {
        if (writeSync(serial, data, index, 1) === 1) break;
      } catch (error) {
        if (error.code !== 'EAGAIN' && error.code !== 'EWOULDBLOCK') throw error;
      }
      if (Date.now() >= deadline) throw new Error('Serial transmitter did not become ready');
      await pause(10);
    }
    await pause(byteDelay);
  }
}

async function waitForEcho(start, matches) {
  const deadline = Date.now() + 1000;
  do {
    readSerial();
    if (matches(transcript.slice(start))) return true;
    await pause(20);
  } while (Date.now() < deadline);
  return false;
}

async function send(line, verifyEcho = false) {
  const start = transcript.length;
  if (serial === undefined) {
    const data = Buffer.from(line + '\r');
    await new Promise((resolve, reject) => emulator.stdin.write(data, (error) => error ? reject(error) : resolve()));
    return start;
  }
  if (!verifyEcho || !line) {
    await writeSerial(Buffer.from(line + '\r'));
    return start;
  }
  const bytes = Buffer.from(line, 'ascii');
  for (let attempt = 0; attempt < 3; attempt++) {
    const echoStart = transcript.length;
    await writeSerial(bytes);
    if (await waitForEcho(echoStart, (echo) => echo === line)) {
      await writeSerial(Buffer.of(13));
      return echoStart;
    }
    const eraseStart = transcript.length;
    await writeSerial(Buffer.of(21));
    if (!await waitForEcho(eraseStart, (echo) => echo.endsWith('\x1b[K'))) {
      throw new Error('286BSD did not acknowledge clearing the mistyped serial line');
    }
  }
  throw new Error('286BSD serial echo did not match the command: ' + line);
}

async function exchange(line, suffix, timeout = 12000, { wakeSerial = false, verifyEcho = false } = {}) {
  if (fault) throw fault;
  if (line !== undefined) transcript = '';
  readSerial();
  const start = line === undefined ? 0 : await send(line, verifyEcho);
  const deadline = Date.now() + timeout;
  const context = line === undefined ? '' : ' after ' + (line || 'pressing Enter');
  let nextWake = Date.now() + 5000;
  for (;;) {
    if (fault) throw fault;
    readSerial();
    const response = transcript.slice(start);
    if (typeof suffix === 'string') {
      if (response.endsWith(suffix)) return response.slice(0, -suffix.length);
    } else {
      const match = response.match(suffix);
      if (match) return match[1];
    }
    if (emulatorStatus) {
      throw new Error('QEMU exited with ' + emulatorStatus + ' while waiting for 286BSD' + context +
        '\n' + response.slice(-1200));
    }
    if (Date.now() >= deadline) {
      throw new Error('Timed out waiting for 286BSD' + context + '\n' + response.slice(-1200));
    }
    if (wakeSerial && Date.now() >= nextWake) {
      await send('');
      nextWake = Date.now() + 5000;
    }
    await pause(20);
  }
}

function command(line, timeout = commandWait * 1000) {
  return exchange(line, prompt, timeout, { verifyEcho: true });
}

async function uploadText() {
  await command('test -e ' + values.to);
  const status = await command('echo $?');
  if (!status.endsWith('\r\n1\r\n')) throw new Error('Destination exists or could not be checked: ' + values.to);
  const editor = '* ';
  const editorInput = { verifyEcho: true };
  await exchange('ed ' + values.to, editor, undefined, editorInput);
  if (upload.lines.length) {
    await exchange('a', 'a\r\n', undefined, editorInput);
    for (const line of upload.lines) await exchange(line, line + '\r\n', undefined, editorInput);
    await exchange('.', editor, undefined, editorInput);
  }
  const saved = await command('wq');
  if (!saved.endsWith('\r\n' + upload.bytes.length + '\r\n')) {
    throw new Error('The guest reported an unexpected upload length');
  }
  const encoded = await command('uuencode ' + values.to + ' UPLOAD');
  if (!decodeUu(encoded, 'UPLOAD').equals(upload.bytes)) throw new Error('Serial upload failed read-back verification');
  console.log('Uploaded and verified ' + upload.bytes.length + ' bytes at ' + values.to);
}

async function retrieve(path, output) {
  const timeout = Math.max(240000, Math.ceil(1800000000 / Number(values.baud)));
  const encoded = await command('uuencode ' + path + ' EXPORT', timeout);
  const bytes = decodeUu(encoded, 'EXPORT');
  writeFileSync(output, bytes, { flag: 'wx' });
  console.log('Exported ' + bytes.length + ' bytes to ' + output);
}

try {
  if (values['serial-log'] !== undefined) serialLog = openSync(values['serial-log'], 'wx');
  if (values.serial) {
    serial = openSync(values.serial, constants.O_RDWR | constants.O_NOCTTY | constants.O_NONBLOCK);
    priorSerialMode = execFileSync('stty', [sttyFlags, values.serial, '-g'], { encoding: 'utf8' }).trim();
    execFileSync('stty', [sttyFlags, values.serial, values.baud, 'raw', 'cs8', '-parenb', '-cstopb',
      '-echo', 'clocal', '-hupcl', '-crtscts']);
  } else {
    const drives = cfImage ? ['-drive', `file=${cfImage},if=ide,format=raw,snapshot=on`] : [
      '-drive', `file=${values.image},if=floppy,format=raw,readonly=on`,
      ...(values.disk ? ['-drive', `file=${values.disk},if=ide,index=2,format=raw,snapshot=on`] : []),
    ];
    const ram = values.ram ?? (cfImage ? '1M' : '9M');
    emulator = spawn(process.env.QEMU || 'qemu-system-i386', ['-machine', 'isapc', '-cpu', '486', '-m', ram,
      '-boot', cfImage ? 'c' : 'a',
      '-display', 'none', '-monitor', 'none', '-no-reboot', '-serial', 'stdio',
      ...drives]);
    closed = once(emulator, 'close').then(([code, signal]) => {
      emulatorStatus = signal ?? 'status ' + code;
    }, (error) => { fault ??= error; });
    emulator.stdin.on('error', (error) => { fault ??= error; });
    emulator.stdout.on('data', (data) => {
      try { receive(data); }
      catch (error) { fault ??= error; }
    });
    emulator.stderr.on('data', (data) => { process.stderr.write(data); });
  }
  if (dosLoader) {
    const initialPrompt = await exchange('', bootPrompt, bootWait * 1000, { wakeSerial: true });
    if (initialPrompt !== prompt) {
      const loader = 'C:\\' + dosLoader + ' /B:' + values.baud;
      await exchange(loader + (dosImage ? ' /I:' + dosImage : ''), prompt, bootWait * 1000);
    }
  } else if (values['wait-for-prompt']) {
    showResponse(await exchange(undefined, prompt, commandWait * 1000));
  } else {
    await exchange('', prompt, bootWait * 1000, { wakeSerial: Boolean(values.serial) });
  }
  if (!values['wait-for-prompt']) {
    for (const line of ['uname -a', 'meminfo', 'dmesg', 'stty speed']) {
      showResponse(await command(line));
    }
  }
  if (upload) await uploadText();
  for (const line of values.command ?? []) {
    showResponse(await command(line));
    if (values['check-status']) {
      const response = await command('echo $?');
      const status = response.match(/\r?\n(\d+)\r?\n$/)?.[1];
      if (status === undefined) throw new Error('Could not read the guest exit status after ' + line);
      if (status !== '0') throw new Error('Guest exit status ' + status + ' after ' + line);
    }
  }
  if (values.get) await retrieve(values.get, values.out);
  if (values.export) {
    const assembly = await command('make bootstrap', (values['command-wait'] === undefined ? 120 : commandWait) * 1000);
    showResponse(assembly);
    if (!assembly.includes('Assembled /usr/obj/FULL286.COM')) throw new Error('Guest assembly failed');
    await retrieve('/usr/obj/FULL286.COM', values.export);
  }
} finally {
  if (emulator) {
    emulator.kill();
    await closed;
  }
  try {
    if (priorSerialMode) execFileSync('stty', [sttyFlags, values.serial, priorSerialMode]);
  } finally {
    if (serial !== undefined) closeSync(serial);
    if (serialLog !== undefined) closeSync(serialLog);
  }
}
