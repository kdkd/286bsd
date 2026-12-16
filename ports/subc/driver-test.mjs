import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const work = process.argv[2];
const disk = join(work, 'compiler.img');
const source = join(work, 'probe.c');
writeFileSync(source, 'int main(void) { return RESULT; }\n');
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'driver-probe.c', source]);

const guest = spawn(process.env.QEMU || 'qemu-system-i386', [
  '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-boot', 'c',
  '-drive', 'file=' + disk + ',format=raw,if=ide', '-nic', 'user,model=ne2k_isa',
  '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
], { stdio: ['pipe', 'pipe', 'inherit'] });
const closed = once(guest, 'close');
let output = '';
guest.stdout.setEncoding('latin1');
guest.stdout.on('data', text => { output += text; });
const prompt = /at286% $/;

async function expect(pattern) {
  const deadline = Date.now() + 90000;
  while (!pattern.test(output)) {
    assert.ok(guest.exitCode === null && Date.now() < deadline, output);
    await pause(20);
  }
  return output;
}

async function command(line) {
  output = '';
  guest.stdin.write(line + '\r');
  return expect(prompt);
}

async function status(code) {
  assert.match(await command('echo $?'), new RegExp('\\r\\n' + code + '\\r\\n'));
}

try {
  await expect(prompt);
  await command('srcmount');
  await command('cd /spool');
  await command("ash -c 'test -r driver-probe.c && test ! -r missing-driver-probe.c'");
  await status(0);
  assert.match(await command("ash -c 'command -v cc'"), /\r\n\/usr\/bin\/cc\r\n/);
  assert.match(await command("ash -c 'sed -n 1p driver-probe.c'"), /return RESULT/);
  await command("ash -c 'cmp -s driver-probe.c driver-probe.c'");
  await status(0);
  await command("ash -c 'cmp -s driver-probe.c /dev/null'");
  await status(1);
  await command("ash -c 'cmp -s driver-probe.c missing-driver-probe.c'");
  await status(2);
  assert.match(await command("ash -c 'cc -E -D RESULT=47 driver-probe.c'"), /return 47/);
  await status(0);
  await command("ash -c 'cc -c -DRESULT=47 driver-probe.c'");
  await status(0);
  assert.match(await command('file driver-probe.o'), /SubC.*object/);
  await command("ash -c 'cc -DRESULT=47 -o ./driver-probe.c driver-probe.c'");
  await status(2);
  await command("ash -c 'cc -DRESULT=47 -o driver-probe driver-probe.c'");
  await status(0);
  await command('./driver-probe');
  await status(47);
  await command("ash -c 'cc -o driver-probe driver-probe.c'");
  await status(1);
  await command('./driver-probe');
  await status(47);
} finally {
  guest.kill();
  await closed;
}

console.log('Passed: Ash can invoke cc to preprocess, compile and link, and a failed build preserves the executable.');
