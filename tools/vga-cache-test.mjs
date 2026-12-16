import assert from 'node:assert/strict';
import { execFileSync, spawn, spawnSync } from 'node:child_process';
import { once } from 'node:events';
import { copyFileSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [, , emulator, image] = process.argv;
assert.ok(emulator && image, 'Pass the emulator and experimental VGA cache image');

async function withQemu(adapter, disk, snapshot, exercise) {
  const guest = spawn(emulator, [
    '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'c', '-no-reboot',
    '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-nic', 'none',
    '-vga', adapter, '-drive', `file=${disk},if=ide,format=raw,snapshot=${snapshot ? 'on' : 'off'}`,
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

  try {
    await prompt();
    return await exercise(command);
  } finally {
    guest.kill();
    await closed;
  }
}

const graphicsTest = 'int main(void) { if (vga(0,0,0,0,0)) return 2; return vga(1,0,0,0,0); }';
const bankSource = '/usr/src/sys/kern/kernel.asm';
const makeGraphicsTest = [
  'write /tmp/vgaflip.c ' + graphicsTest,
  'cc -o /spool/vgaflip /tmp/vgaflip.c',
];

async function check(adapter, command) {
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
    return { sum, source, repeatReads, bankSum: await checksum(bankSource) };
  }

  const sum = await checksum();
  const before = await cacheHits();
  assert.equal(await checksum(), sum);
  const saved = await cacheHits() - before;
  if (adapter === 'none') {
    assert.match(await command('diskctl vga on'), /VGA cache unavailable/);
    assert.match(await command('echo $?'), /\r\n1\r\n/);
    return await sourceRead(sum);
  }

  assert.ok(saved > 0, 'Repeated root reads did not use VGA memory');
  const warm = await cacheHits();
  assert.match(await command('diskctl vga off'), /VGA CF cache disabled/);
  assert.equal(await checksum(), sum);
  assert.equal(await checksum(), sum);
  assert.match(await command('diskctl vga on'), /VGA CF cache hits/);
  assert.equal(await cacheHits(), warm);
  const beforeCold = await ataReads();
  assert.equal(await checksum(), sum);
  const afterCold = await ataReads();
  assert.equal(await checksum(), sum);
  const afterWarm = await ataReads();
  assert.ok(afterCold - beforeCold > afterWarm - afterCold);
  assert.ok(await cacheHits() > warm);
  await command(makeGraphicsTest[0]);
  assert.match(await command(makeGraphicsTest[1]), /cc: wrote/);
  await command('/spool/vgaflip');
  assert.match(await command('echo $?'), /\r\n0\r\n/);

  const beforeGraphicsRead = await ataReads();
  assert.equal(await checksum(), sum);
  const afterGraphicsRead = await ataReads();
  assert.equal(afterGraphicsRead - beforeGraphicsRead, afterCold - beforeCold);
  assert.equal(await checksum(), sum);
  const afterGraphics = await cacheHits();

  await command('echo before > /spool/cache-test');
  assert.match(await command('cat /spool/cache-test'), /\r\nbefore\r\n/);
  await command('echo after > /spool/cache-test');
  assert.match(await command('cat /spool/cache-test'), /\r\nafter\r\n/);
  assert.equal(await cacheHits(), afterGraphics);
  return await sourceRead(sum);
}

const withVga = await withQemu('std', image, true, (command) => check('std', command));
const withoutVga = await withQemu('none', image, true, (command) => check('none', command));
assert.equal(withVga.sum, withoutVga.sum);
assert.equal(withVga.source, withoutVga.source);
assert.equal(withVga.bankSum, withoutVga.bankSum);
assert.ok(withVga.repeatReads < withoutVga.repeatReads);
console.log('Passed: a repeated source read used ' + withVga.repeatReads + ' ATA sectors with VGA and ' +
  withoutVga.repeatReads + ' without VGA.');
console.log('Passed: VGA cache matches disk data, purges on graphics entry, and leaves writable spool files on disk.');
console.log('Passed: the console can disable and reenable the cache without serving stale data.');
console.log('Passed: the same image reads the root files without a VGA adapter.');

const dosbox = process.env.BSD286_TEST_VGA_DOSBOX;
if (dosbox) {
  const scratch = mkdtempSync(join(tmpdir(), '286bsd-vga-'));
  const seed = join(scratch, 'seed.img');
  const lines = [
    ...makeGraphicsTest, 'srcmount', 'diskctl cache', 'cksum ' + bankSource,
    'diskctl cache', 'cksum ' + bankSource, 'diskctl cache',
    '/spool/vgaflip', 'echo graphics-status=$?', 'diskctl cache',
    'cksum ' + bankSource, 'diskctl cache', 'echo bank-test-complete',
  ];
  const workload = ['kernel.asm', 'proc.inc', 'spool.inc', 'vfs.inc', 'net.inc',
    'cc.inc', 'shell-vars.inc', 'cc-fd.inc', 'cc-expression.inc', 'files.inc']
    .map(file => 'cksum /usr/src/sys/kern/' + file);
  try {
    copyFileSync(image, seed);
    await withQemu('std', seed, false, async (command) => {
      await command('write /root/rc.local sh /spool/vgacheck');
      await command('sync');
    });
    const script = join(scratch, 'vgacheck');
    const benchmark = ['diskctl vga 256', ...workload, 'diskctl io', ...workload,
      'diskctl io', 'diskctl vga on', ...workload, 'diskctl io', ...workload,
      'diskctl io', 'echo benchmark-complete'];
    const cylinders = statSync(seed).size / (512 * 32 * 16);
    assert.ok(Number.isInteger(cylinders), 'Expected a 286BSD wide CF image');
    for (const [adapter, size, capacity] of [
      ['svga_et4000', 0.5, 128], ['svga_et4000', 1, 832], ['svga_et3000', 0.5, 64],
    ]) {
      const disk = join(scratch, 'test.img');
      const serial = join(scratch, `${adapter}-${size}.log`);
      copyFileSync(seed, disk);
      writeFileSync(script, [...lines, ...(capacity === 832 ? benchmark : []), ''].join('\n'));
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'vgacheck', script]);
      const trial = spawnSync(dosbox, [
        '-defaultconf', '-nogui', '-nomenu', '-fastlaunch', '-set', 'cputype=286',
        '-set', 'core=normal', '-set', `machine=${adapter}`, '-set', `vmemsize=${size}`,
        '-set', 'memsize=4', '-set', 'cycles=fixed 18000', '-set', 'sbtype=none',
        '-set', 'mididevice=none', '-set', `serial1=file file:${serial}`,
        '-c', `imgmount 2 "${disk}" -t hdd -fs none -size 512,32,16,${cylinders} -ide 1m`,
        '-c', 'boot -l c', '-time-limit', capacity === 832 ? '22' : '8',
      ], { encoding: 'utf8', timeout: 30000,
        env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' } });
      assert.equal(trial.status, 0, trial.error?.message ?? trial.stderr);
      const output = readFileSync(serial, 'latin1');
      if (capacity === 832) assert.match(output, /vga0: 1024 KiB banked, 832 KiB available for CF cache/);
      assert.match(output, /graphics-status=0\r\n/, output);
      assert.match(output, /bank-test-complete\r\n/, output);
      const matches = [...output.matchAll(/VGA CF cache hits (\d+), capacity (\d+) KiB/g)];
      assert.deepEqual(matches.slice(0, 5).map(match => Number(match[2])), Array(5).fill(capacity), output);
      const [beforeRead, cold, warm, afterGraphics, coldAgain] = matches.map(match => Number(match[1]));
      assert.ok(warm > cold, output);
      assert.equal(afterGraphics, warm, output);
      assert.equal(coldAgain - afterGraphics, cold - beforeRead, output);
      const checksums = output.split('bank-test-complete\r\n')[0]
        .split('\r\n').filter(line => line.endsWith(' ' + bankSource));
      assert.deepEqual(checksums, Array(3).fill(`${withVga.bankSum} ${bankSource}`), output);
      console.log(`Passed: DOSBox-X ${adapter} at ${size} MiB used ${capacity} KiB of VGA cache.`);
      if (capacity === 832) {
        const benchmark = output.split('bank-test-complete\r\n')[1];
        assert.match(benchmark, /benchmark-complete\r\n/, output);
        assert.deepEqual(matches.slice(5).map(match => Number(match[2])), [256, 832], benchmark);
        const reads = [...benchmark.matchAll(/(\d+) sectors read/g)].map(match => Number(match[1]));
        assert.equal(reads.length, 4, benchmark);
        const sums = [...benchmark.matchAll(/^\d+ \d+ \/usr\/src\/sys\/kern\/[^\r]+/gm)]
          .map(match => match[0]);
        const first = sums.slice(0, workload.length);
        assert.equal(first.length, workload.length, benchmark);
        assert.deepEqual(sums, [...first, ...first, ...first, ...first], benchmark);
        const small = reads[1] - reads[0];
        const large = reads[3] - reads[2];
        assert.ok(large < small, benchmark);
        const bytes = first.reduce((total, sum) => total + Number(sum.split(' ')[1]), 0);
        console.log(`Passed: repeating ${bytes} bytes of source reads took ${small} ATA sectors at 256 KiB and ${large} at 832 KiB.`);
      }
    }
  } finally {
    rmSync(scratch, { recursive: true, force: true });
  }
}
