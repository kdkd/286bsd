import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [qemu, image, program] = process.argv.slice(2);
const directory = dirname(image);
const prompt = 'at286% ';

function spool(args) {
  return execFileSync(process.execPath, ['tools/cfspool.mjs', args[0], image, ...args.slice(1)], { encoding: 'utf8' });
}

function put(name, data) {
  const file = join(directory, name);
  writeFileSync(file, data);
  spool(['put', name, file]);
}

const ascending = Array.from({ length: 6000 }, (_, i) => `${String(i + 1).padStart(5, '0')}\n`);
const descending = [...ascending].reverse().join('');
const longA = 'a'.repeat(4095);
const longZ = 'z'.repeat(4095);
const longRecords = Array.from({ length: 16 }, (_, i) => `${String.fromCharCode(65 + i).repeat(4000)}\n`);
const stableRows = Array.from({ length: 4500 }, (_, i) => `${i % 5}:${String(i).padStart(5, '0')}\n`).reverse();
put('numbers', descending);
put('keys', '3:pear\n2:plum\n-7:apple\n2:orange\n');
put('months', 'Dec\nApr\nJan\n');
put('blanks', '\n'.repeat(35000));
put('simple', 'b\na\nb\n');
put('left', 'a\nd\ng\n');
put('right', 'b\nd\ne\n');
put('long', `${longZ}\n${longA}`);
put('long-runs', [...longRecords].reverse().join(''));
put('stable', stableRows.join(''));
put('toolong', 'b'.repeat(4096) + '\n');
spool(['put', 'gsort', program]);

const guest = spawn(qemu, [
  '-machine', 'isapc', '-cpu', '486', '-m', '4M', '-boot', 'c', '-no-reboot',
  '-display', 'none', '-serial', 'stdio', '-monitor', 'none',
  '-drive', `file=${image},if=ide,format=raw`,
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let output = '';
guest.stdout.setEncoding('latin1').on('data', (chunk) => { output += chunk; });

async function command(line, expected) {
  if (line) {
    output = '';
    guest.stdin.write(line + '\r');
  }
  const deadline = Date.now() + 60000;
  while (guest.exitCode === null && !output.endsWith(prompt) && Date.now() < deadline)
    await pause(25);
  assert.ok(output.endsWith(prompt), `${line || 'boot'}\n${output}`);
  if (expected) assert.match(output, expected, line);
}

async function status(code) {
  await command('echo $?', new RegExp(`\r\n${code}\r\n`));
}

try {
  await command();
  await command('/usr/gsort /usr/numbers > /usr/sorted');
  await status(0);
  await command('cat /usr/numbers | /usr/gsort -r > /usr/descending');
  await status(0);
  await command('/usr/gsort -cu /usr/sorted');
  await status(0);
  await command('/usr/gsort -c /usr/numbers', /disorder/);
  await status(1);
  await command('/usr/gsort -u /usr/blanks > /usr/blankout');
  await status(0);
  await command('/usr/gsort -n -s -t : -k 1,1 /usr/keys', /\r\n-7:apple\r\n2:plum\r\n2:orange\r\n3:pear\r\n/);
  await command('/usr/gsort -M /usr/months', /\r\nJan\r\nApr\r\nDec\r\n/);
  await command('/usr/gsort -mu /usr/left /usr/right', /\r\na\r\nb\r\nd\r\ne\r\ng\r\n/);
  await command('/usr/gsort -k 65537 /usr/simple', /invalid field specification/);
  await status(2);
  await command('/usr/gsort -u -o /spool/simple /usr/simple');
  await status(0);
  await command('/usr/gsort -o /usr/simple /usr/toolong', /input line exceeds 4095 bytes/);
  await status(2);
  await command('/usr/gsort /usr/long > /usr/longout');
  await status(0);
  await command('/usr/gsort -u -o /usr/long-sorted /usr/long-runs');
  await status(0);
  await command('/usr/gsort -s -n -t : -k 1,1 /usr/stable > /usr/stable-sorted');
  await status(0);
  await command('vmstat -s', /0 ATA transfer errors/);
} finally {
  guest.kill();
  await closed;
}

function readOutput(name) {
  const file = join(directory, name + '.out');
  spool(['get', name, file]);
  return readFileSync(file, 'ascii');
}

assert.equal(readOutput('sorted'), ascending.join(''));
assert.equal(readOutput('descending'), descending);
assert.equal(readOutput('simple'), 'a\nb\n');
assert.equal(readOutput('blankout'), '\n');
assert.equal(readOutput('longout'), `${longA}\n${longZ}\n`);
assert.equal(readOutput('long-sorted'), longRecords.join(''));
assert.equal(readOutput('stable-sorted'), stableRows.sort((a, b) => a.charCodeAt(0) - b.charCodeAt(0)).join(''));
assert.doesNotMatch(spool(['ls']), /\tsort[0-9a-v]{6}$/m);
console.log('GNU sort passed CF runs, pipelines, merge, key comparison, and staged output');
