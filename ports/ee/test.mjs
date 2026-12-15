import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { setTimeout as pause } from 'node:timers/promises';

const [qemu, image, program] = process.argv.slice(2);
if (program) execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', image, 'ee', program]);
const editor = program ? '/usr/ee' : 'ee';
const guest = spawn(qemu, [
  '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-display', 'none',
  '-monitor', 'none', '-serial', 'stdio', '-boot', 'c', '-no-reboot',
  '-drive', `file=${image},if=ide,format=raw`,
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let output = '';
guest.stdout.setEncoding('latin1').on('data', (chunk) => { output += chunk; });

function visible(offset) {
  return output.slice(offset).replace(/\x1b\[[0-?]*[ -/]*[@-~]/g, '');
}

async function expect(pattern, offset = 0) {
  const deadline = Date.now() + 45000;
  while (!pattern.test(visible(offset)) && guest.exitCode === null && Date.now() < deadline)
    await pause(30);
  assert.match(visible(offset), pattern);
}

function send(input) {
  const offset = output.length;
  guest.stdin.write(input);
  return offset;
}

async function prompt(command) {
  await expect(/at286% /, send(command + '\r'));
}

async function openEditor(path = '/usr/ee-note') {
  await expect(/beginning *of *line|search *prompt|file *read|new *file/i,
    send(`${editor} ${path}\r`));
}

async function leaveMenu() {
  await expect(/leave *editor|main *menu/i, send('\x1b'));
  await expect(/save *changes|leave *menu/i, send('a'));
}

async function save() {
  await leaveMenu();
  await expect(/at286% /, send('a'));
}

try {
  await expect(/at286% /);
  if (!program) {
    await expect(/\r\n\/usr\/bin\/ee\r\nat286% /, send('which ee\r'));
    await expect(/\r\n\/usr\/share\/man\/man1\/ee\.1\r\nat286% /, send('man -w ee\r'));
  }
  await openEditor();
  send('286BSD ee\r\nsecond line');
  await pause(250);
  send('\x1b[D!');
  await pause(250);
  await save();
  await expect(/286BSD ee\r\nsecond lin!e\r\n/, send('cat /usr/ee-note\r'));
  await expect(/at286% /, output.lastIndexOf('second lin!e'));

  await prompt('chmod +x /usr/ee-note');
  await openEditor();
  send('again\r');
  await pause(250);
  await save();
  const saved = send('cat /usr/ee-note\r');
  await expect(/again\r\n286BSD ee\r\nsecond lin!e\r\nat286% /, saved);
  await expect(/\r\nexecutable:0\r\nat286% /, send('test -x /usr/ee-note; echo executable:$?\r'));
  const listing = send('ls -1A /usr\r');
  await expect(/at286% /, listing);
  assert.doesNotMatch(visible(listing), /\r\n\.ee[a-z0-9]+\r\n/i);

  await openEditor('/root/ee-home-note');
  send('saved in a home snapshot');
  await pause(250);
  await save();
  await expect(/\r\nsaved in a home snapshot\r\nat286% /, send('cat /root/ee-home-note\r'));

  const before = send('md5 -q /etc/passwd\r');
  await expect(/\r\n[0-9a-f]{32}\r\nat286% /, before);
  const checksum = visible(before).match(/\r\n([0-9a-f]{32})\r\n/)[1];
  await expect(/beginning *of *line|search *prompt|file *read/i,
    send(`${editor} /etc/passwd\r`));
  send('x');
  await pause(250);
  await leaveMenu();
  await expect(/unable *to *create *file/i, send('a'));
  await leaveMenu();
  await expect(/at286% /, send('b'));
  await expect(new RegExp(`\r\n${checksum}\r\nat286% `), send('md5 -q /etc/passwd\r'));
  console.log('Passed: ee cursor movement, home and CF saves, execute permission, and read-only file protection.');
} finally {
  guest.kill();
  await closed;
}
