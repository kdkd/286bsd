import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { copyFileSync, readFileSync, writeFileSync } from 'node:fs';
import { setTimeout as pause } from 'node:timers/promises';
import { bootLba, bootMagic, checksumWords, sectorBytes, shellBinary, updateSlotOffset } from './cf-layout.mjs';

const [qemu, stock, disk] = process.argv.slice(2);
assert.ok(qemu && stock && disk, 'Pass QEMU, a raw CF update image and a temporary disk path');
copyFileSync(stock, disk);
const image = readFileSync(stock);
const partition = image.readUInt32LE(454);
const block = lba => (partition + lba) * sectorBytes;

async function run(work) {
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', '8M', '-boot', 'c',
    '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-no-reboot',
    '-drive', 'file=' + disk + ',if=ide,format=raw',
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  const closed = new Promise(resolve => guest.once('close', resolve));
  let fault;
  guest.on('error', error => { fault = error; });
  guest.stdin.on('error', error => { fault ??= error; });
  let output = '';
  guest.stdout.setEncoding('ascii').on('data', chunk => {
    output += chunk;
    process.stdout.write(chunk);
  });
  async function command(line, pattern, timeout = 15000, waitForPrompt = true) {
    if (line) {
      output = '';
      guest.stdin.write(line + '\r');
    }
    const until = Date.now() + timeout;
    const ready = () => waitForPrompt ? output.endsWith('at286% ') : pattern.test(output);
    while (!ready() && Date.now() < until) {
      if (fault) throw fault;
      if (guest.exitCode !== null || guest.signalCode !== null) {
        const reason = guest.signalCode ?? 'status ' + guest.exitCode;
        const step = line ? 'running ' + JSON.stringify(line) : 'booting the CF image';
        throw new Error(`QEMU exited with ${reason} while ${step}: ${output.slice(-500)}`);
      }
      await pause(40);
    }
    assert.ok(ready(), output.slice(-500));
    if (pattern) assert.match(output, pattern);
    return output;
  }
  try {
    await command();
    await work(command);
  } finally {
    guest.kill();
    await closed;
  }
}

const checksum = /\r\n(\d+ \d+ \/usr\/src\/ports\/extra\/httpd\.c)\r\n/;
const resume = 'make -f /usr/src/BSDmakefile BUILD_MODE=resume buildworld';
const { values } = shellBinary(readFileSync('build/shell-cf-split.bin'));
const splitOrigin = values.get('native_exec_heap_origin');
const splitTag = values.get('native_exec_heap_tag');
const splitProgram = [
  'bits 16', 'cpu 286', `org ${splitOrigin - 8}`,
  `dw 0x286c,text_end-entry,0x8040,${splitTag}`,
  'entry:', 'cmp word [entry+2],0', 'jne failed',
  'mov byte [answer],0xcc', 'call answer', 'ret',
  'failed:', 'mov ax,1', 'ret',
  'answer:', 'mov ax,[entry]', 'ret',
  'times 25000 db 0x90', 'times 25000 db 0x90', 'text_end:', 'dw 42',
];
let source;
await run(async command => {
  await command('dmesg', /rootfs: CF slot A,/);
  await command('echo raw-user-state > /usr/raw-keep');
  for (const [index, line] of splitProgram.entries()) {
    await command(`${index === 0 ? 'write' : 'append'} /usr/split-probe.s ${line}`);
    await command('echo $?', /\r\n0\r\n/);
  }
  await command('as -O -b -o /usr/split-probe /usr/split-probe.s', /as: wrote/, 90000);
  await command('file /usr/split-probe', /separate instruction and data segments/);
  await command('size /usr/split-probe', /\r\n500\d\d 2 62 +\/usr\/split-probe\r\n/);
  await command('/usr/split-probe');
  await command('echo $?', /\r\n42\r\n/);
  await command('rm /usr/split-probe.s');
  await command('srcmount', /Mounted read-only/);
  source = (await command('cksum /usr/src/ports/extra/httpd.c', checksum)).match(checksum)[1];
  await command('cd /usr/src');
  await command('make installworld', /run buildworld first/);
  await command('echo $?', /\r\n1\r\n/);
  await command(resume, /no compiler checkpoint for this source image/);
  await command('echo $?', /\r\n1\r\n/);
  await command('write /usr/world-build time make buildworld');
  await command('write /usr/world-local sh /usr/world-build');
  await command('write /usr/world-start . /usr/world-local');
  await command('. /usr/world-start', /Saved the as overlay checkpoint\./, 1500000, false);
});

await run(async command => {
  await command('dmesg', /rootfs: CF slot A,/);
  await command('srcmount', /Mounted read-only/);
  await command(resume, /compiler checkpoint belongs to another directory/);
  await command('echo $?', /\r\n1\r\n/);
  await command('cd /usr/src');
  await command('mv /usr/build/cc.ovl /usr/build/cc.hold');
  await command(resume, /compiler checkpoint is missing cc\.ovl/);
  await command('echo $?', /\r\n1\r\n/);
  await command('mv /usr/build/cc.hold /usr/build/cc.ovl');
  await command('mv /usr/build/as.ovl /usr/build/as.hold');
  const compilerChecksum = 'cksum /usr/build/cc.ovl /usr/build/cc-lib.ovl';
  const before = await command(compilerChecksum);
  const resumed = await command(resume, /as: wrote \/spool\/spoolget\.com/, 1500000);
  assert.match(resumed, /Reusing the completed compiler build\./);
  assert.match(resumed, /Reusing the completed resident map\./);
  assert.match(resumed, /Reusing the completed make overlay\./);
  assert.match(resumed, /as: wrote \/usr\/build\/as\.sym/);
  assert.doesNotMatch(resumed, /native-link-cc|cc-layout\.sym|assemble-make\.s/);
  await command('echo $?', /\r\n0\r\n/);
  assert.equal(await command(compilerChecksum), before);
  await command('cmp /usr/build/as.hold /usr/build/as.ovl');
  await command('echo $?', /\r\n0\r\n/);
  await command('rm /usr/build/as.hold');
  await command('rm /usr/world-build /usr/world-local /usr/world-start');
  await command('test -s /usr/build/linked-kernel.com');
  await command('echo $?', /\r\n0\r\n/);
  await command('make installworld', /The alternate CF boot slot is ready/, 90000);
  await command('echo $?', /\r\n0\r\n/);
  await command('sync');
});

const saved = readFileSync(disk);
const updatedHeader = block(updateSlotOffset + bootLba);
assert.ok(saved.subarray(updatedHeader, updatedHeader + bootMagic.length).equals(bootMagic));
const end = updatedHeader + (1 + saved.readUInt16LE(updatedHeader + 16)) * sectorBytes;
assert.equal(checksumWords(saved.subarray(updatedHeader + sectorBytes, end)), saved.readUInt16LE(updatedHeader + 18));
assert.notDeepEqual(saved.subarray(updatedHeader + sectorBytes, end), image.subarray(block(bootLba + 1), block(bootLba + 1) + end - updatedHeader - sectorBytes));
assert.deepEqual(saved.subarray(block(128), block(837)), image.subarray(block(128), block(837)));
assert.deepEqual(saved.subarray(0, 512), image.subarray(0, 512));

await run(async command => {
  await command('dmesg', /rootfs: CF slot B,/);
  await command('cat /usr/raw-keep', /\r\nraw-user-state\r\n/);
  await command('/usr/split-probe');
  await command('echo $?', /\r\n42\r\n/);
  await command('srcmount', /Mounted read-only/);
  const after = await command('cksum /usr/src/ports/extra/httpd.c', checksum);
  assert.equal(after.match(checksum)[1], source);
  await command('write /tmp/slot.c #define TAG "AT"');
  await command("append /tmp/slot.c char tag[] = TAG; int main(void){return sizeof(TAG)==3 && tag[1]=='T' ? 27 : 1;}");
  await command('cc -o /tmp/slot /tmp/slot.c', /cc: wrote/, 90000);
  await command('/tmp/slot');
  await command('echo $?', /\r\n27\r\n/);
  await command('date', /\r\n[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9:]{8}\r\n/);
  await command('cd /usr/src');
  await command('make installworld', /hold Shift/);
  await command('echo $?', /\r\n1\r\n/);
  await command('vmstat -s', /0 ATA transfer errors/);
});
assert.deepEqual(readFileSync(disk).subarray(block(updateSlotOffset)), saved.subarray(block(updateSlotOffset)));
const damaged = readFileSync(disk);
damaged[updatedHeader + sectorBytes + 300] ^= 1;
writeFileSync(disk, damaged);
await run(async command => {
  await command('dmesg', /rootfs: CF slot A,/);
  await command('cat /usr/raw-keep', /\r\nraw-user-state\r\n/);
});
console.log('Raw CF native update, preserved user files, and boot fallback passed.');
