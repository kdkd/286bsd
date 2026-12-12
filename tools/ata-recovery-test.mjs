import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, rmSync } from 'node:fs';
import { connect } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { createInterface } from 'node:readline';
import { setTimeout as pause } from 'node:timers/promises';

const [, , qemu, image] = process.argv;
assert.ok(qemu && image, 'Pass QEMU and a raw CF workstation image');
const scratch = mkdtempSync(join(tmpdir(), '286ata-'));
const socket = join(scratch, 'qmp');
const guest = spawn(qemu, [
  '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
  '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-qmp', 'unix:' + socket + ',server=on,wait=off',
  '-drive', 'id=stall,file=' + image + ',if=ide,format=raw,snapshot=on',
], { stdio: ['pipe', 'pipe', 'inherit'] });
let launchError;
guest.on('error', error => { launchError = error; });
const closed = new Promise(resolve => guest.once('close', resolve));
let serial = '';
guest.stdout.setEncoding('ascii').on('data', chunk => serial += chunk);

async function waitFor(condition, label, limit = 15000) {
  const deadline = Date.now() + limit;
  while (!condition()) {
    if (launchError) throw launchError;
    if (guest.exitCode !== null || Date.now() >= deadline)
      throw new Error('Waiting for ' + label + ': ' + serial.slice(-800));
    await pause(25);
  }
}

async function command(line, limit) {
  serial = '';
  guest.stdin.write(line + '\r');
  await waitFor(() => serial.endsWith('at286% '), line, limit);
  return serial;
}

let monitor;
let lines;
try {
  await waitFor(() => serial.endsWith('at286% '), 'the initial prompt');
  const checksumCommand = 'cksum /usr/src/sys/kern/user.inc';
  assert.match(await command('srcmount'), /Mounted read-only/);
  const expected = await command(checksumCommand);
  assert.match(expected, /\r\n\d+ \d+ \/usr\/src\/sys\/kern\/user\.inc\r\n/);

  monitor = connect(socket);
  await once(monitor, 'connect');
  lines = createInterface({ input: monitor });
  const messages = lines[Symbol.asyncIterator]();
  assert.ok(JSON.parse((await messages.next()).value).QMP);
  async function execute(request, args = {}) {
    monitor.write(JSON.stringify({ execute: request, arguments: args }) + '\n');
    for (;;) {
      const answer = JSON.parse((await messages.next()).value);
      if (answer.event) continue;
      assert.equal(answer.error, undefined, JSON.stringify(answer));
      return answer.return;
    }
  }
  await execute('qmp_capabilities');
  async function throttle(rate) {
    const answer = await execute('human-monitor-command', {
      'command-line': 'block_set_io_throttle stall ' + rate + ' 0 0 0 0 0',
    });
    assert.equal(answer.trim(), '');
  }

  await throttle(64);
  const failed = await command(checksumCommand, 90000);
  assert.notEqual(failed, expected, 'The throttle must cause a read failure');
  await throttle(0);
  assert.equal(await command(checksumCommand), expected, failed);
  assert.match(await command('vmstat -s'), /[1-9]\d* ATA transfer errors/);
  console.log('Passed: ATA reads recover after an emulated timeout without rebooting.');
} finally {
  lines?.close();
  monitor?.destroy();
  guest.kill();
  await closed;
  rmSync(scratch, { recursive: true, force: true });
}
