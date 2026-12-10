import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { setTimeout as pause } from 'node:timers/promises';

const [, , emulator, image] = process.argv;
assert.ok(emulator && image, 'Pass the emulator and experimental VGA cache image');

async function check(adapter) {
  const guest = spawn(emulator, [
    '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
    '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-nic', 'none',
    '-vga', adapter, '-drive', `file=${image},if=ide,format=raw,snapshot=on`,
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  const closed = once(guest, 'close');
  let output = '';
  guest.stdout.setEncoding('latin1');
  guest.stdout.on('data', text => { output += text; });

  async function prompt() {
    const deadline = Date.now() + 12000;
    while (!output.endsWith('at286% ') && guest.exitCode === null && Date.now() < deadline) {
      await pause(25);
    }
    assert.ok(output.endsWith('at286% '), output);
    return output;
  }

  async function command(line) {
    output = '';
    guest.stdin.write(line + '\r');
    return prompt();
  }

  async function cacheHits() {
    const output = await command('diskctl cache');
    const hits = output.match(/VGA CF cache hits (\d+), capacity (\d+) KiB/);
    assert.equal(Boolean(hits), adapter === 'std', output);
    if (hits) assert.equal(Number(hits[2]), 64);
    return Number(hits?.[1] ?? 0);
  }

  async function checksum(path = '/usr/share/man/whatis') {
    const output = await command('cksum ' + path);
    const checksum = output.match(/\r\n(\d+ \d+) ([^\r\n]+)\r\n/);
    assert.ok(checksum, output);
    assert.equal(checksum[2], path);
    return checksum[1];
  }

  async function ataReads() {
    const output = await command('diskctl io');
    const reads = output.match(/(\d+) sectors read/);
    assert.ok(reads, output);
    return Number(reads[1]);
  }

  async function sourceRead(sum) {
    assert.match(await command('srcmount'), /Mounted read-only \/usr\/src overlay/);
    const path = '/usr/src/sys/kern/Makefile.at';
    const source = await checksum(path);
    const reads = await ataReads();
    const hits = await cacheHits();
    assert.equal(await checksum(path), source);
    const repeatReads = await ataReads() - reads;
    if (adapter === 'std') assert.ok(await cacheHits() > hits);
    return { sum, source, repeatReads };
  }

  try {
    await prompt();
    const sum = await checksum();
    const before = await cacheHits();
    assert.equal(await checksum(), sum);
    const saved = await cacheHits() - before;
    if (adapter === 'none') return await sourceRead(sum);

    assert.ok(saved > 0, 'Repeated root reads did not use VGA memory');
    await command('write /tmp/vgaflip.c int main(void) { if (vga(0,0,0,0,0)) return 2; return vga(1,0,0,0,0); }');
    assert.match(await command('cc -o /spool/vgaflip /tmp/vgaflip.c'), /cc: wrote/);
    await command('/spool/vgaflip');
    assert.match(await command('echo $?'), /\r\n0\r\n/);

    const afterGraphics = await cacheHits();
    assert.equal(await checksum(), sum);
    assert.equal(await cacheHits(), afterGraphics);
    assert.equal(await checksum(), sum);
    assert.equal(await cacheHits() - afterGraphics, saved);

    await command('echo before > /spool/cache-test');
    assert.match(await command('cat /spool/cache-test'), /\r\nbefore\r\n/);
    await command('echo after > /spool/cache-test');
    assert.match(await command('cat /spool/cache-test'), /\r\nafter\r\n/);
    assert.equal(await cacheHits() - afterGraphics, saved);
    return await sourceRead(sum);
  } finally {
    guest.kill();
    await closed;
  }
}

const withVga = await check('std');
const withoutVga = await check('none');
assert.equal(withVga.sum, withoutVga.sum);
assert.equal(withVga.source, withoutVga.source);
assert.ok(withVga.repeatReads < withoutVga.repeatReads);
console.log('Passed: a repeated source read used ' + withVga.repeatReads + ' ATA sectors with VGA and ' +
  withoutVga.repeatReads + ' without VGA.');
console.log('Passed: VGA cache matches disk data, purges on graphics entry, and leaves writable spool files on disk.');
console.log('Passed: the same image reads the root files without a VGA adapter.');
