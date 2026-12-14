import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { setTimeout as pause } from 'node:timers/promises';

const [qemu, image, program] = process.argv.slice(2);
const instructions = 'vendor/freebsd-2.2.8/games/wump/wump.info';
for (const [name, path] of [['wump', program], ['wump.info', instructions]])
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', image, name, path]);
const guest = spawn(qemu, [
  '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-display', 'none',
  '-monitor', 'none', '-serial', 'stdio', '-boot', 'c', '-no-reboot',
  '-drive', `file=${image},if=ide,format=raw`,
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let output = '';
guest.stdout.setEncoding('latin1').on('data', chunk => { output += chunk; });

async function expect(pattern, offset = 0) {
  const deadline = Date.now() + 30000;
  while (!pattern.test(output.slice(offset)) && guest.exitCode === null && Date.now() < deadline)
    await pause(30);
  const text = output.slice(offset);
  assert.match(text, pattern);
  return text;
}

function send(input) {
  const offset = output.length;
  guest.stdin.write(input);
  return offset;
}

const shell = /at286% /;
const turn = /Move or shoot\? \(m-s\) /;
const replay = /Care to play another game\? \(y-n\) /;
const prompt = /Instructions\? \(y-n\) /;

try {
  await expect(shell);
  await expect(prompt, send('/usr/wump -b 0 -p 0\r'));
  const first = await expect(turn, send('y\r\n'));
  assert.match(first, /Welcome to the game of Hunt the Wumpus/);
  assert.match(first, /20 rooms and 3 tunnels/);
  const tunnel = first.match(/tunnels to rooms (\d+),/)[1];
  const moved = await expect(/Move or shoot\?|Care to play another game\?/, send(`m ${tunnel}\r`));
  assert.match(moved, new RegExp(`You are in room ${tunnel} of the cave|Care to play another game`));
  await expect(shell, send(replay.test(moved) ? 'n\r' : 'q\r'));
  await expect(/\r\n0\r\nat286% /, send('echo $?\r'));

  const invalid = await expect(shell, send('/usr/wump -r 8\r'));
  assert.match(invalid, /such a small cave/);
  await expect(/\r\n1\r\nat286% /, send('echo $?\r'));
  await expect(prompt, send('/usr/wump -r250 -t25 -b0 -p0\r'));
  const large = await expect(turn, send('n\r'));
  assert.match(large, /250 rooms and 25 tunnels/);
  await expect(shell, send('q\r'));
  console.log('Passed: Wumpus instructions, terminal input, a cave move, and room and tunnel limits.');
} finally {
  guest.kill();
  await closed;
}
