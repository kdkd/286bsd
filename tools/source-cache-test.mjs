import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';

const [, , qemu, stockImage, cachedImage] = process.argv;
assert.ok(qemu && stockImage && cachedImage, 'Pass QEMU and both server images');
const source = '/usr/src/ports/extra/httpd.c';
const commands = [
  'top -b', 'cksum /etc/services', 'diskctl io', 'srcmount', 'diskctl io', 'cksum ' + source, 'diskctl io',
  'cksum ' + source, 'diskctl io', 'srcmount', 'diskctl io', 'cksum ' + source, 'diskctl io',
  'find /usr/src -name "*.inc" | wc -l', 'diskctl io',
  'find /usr/src -name "*.inc" | wc -l', 'diskctl io',
  'write /usr/cache-demo one', 'cat /usr/cache-demo',
  'write /usr/cache-demo two', 'cat /usr/cache-demo', 'vmstat -s',
];

function probe(image, ram) {
  const output = execFileSync(process.execPath, [
    'tools/at-probe.mjs', '--cf-image', image, '--ram', ram,
    ...commands.flatMap(command => ['--command', command]),
  ], { encoding: 'ascii', env: { ...process.env, QEMU: qemu } }).replaceAll('\r', '');
  const reads = Array.from(output.matchAll(/(\d+) sectors read/g), match => Number(match[1]));
  assert.equal(reads.length, 8, output);
  const sums = output.split('\n').filter(line => /^\d+ \d+ /.test(line) && line.endsWith(' ' + source));
  assert.equal(sums.length, 3, output);
  assert.deepEqual(sums, Array(3).fill(sums[0]), output);
  const memory = output.match(/(\d+)K kernel,/);
  assert.ok(memory, output);
  const files = Array.from(output.matchAll(/find [^\n]+\n *([0-9]+)\n/g), match => Number(match[1]));
  assert.equal(files.length, 2, output);
  assert.equal(files[0], files[1], output);
  assert.match(output, /\ncat \/usr\/cache-demo\none\n/);
  assert.match(output, /\ncat \/usr\/cache-demo\ntwo\n/);
  assert.match(output, /\n0 ATA transfer errors\n/);
  return { sum: sums[0], files: files[0], kernel: Number(memory[1]), mount: reads[1] - reads[0], cold: reads[2] - reads[1],
    warm: reads[3] - reads[2], remount: reads[5] - reads[4], walk: reads[6] - reads[5], warmWalk: reads[7] - reads[6] };
}

const stock = probe(stockImage, '8M');
const cached = probe(cachedImage, '8M');
assert.equal(cached.sum, stock.sum);
assert.equal(cached.files, stock.files);
assert.ok(cached.warmWalk < cached.walk);
assert.ok(cached.warmWalk < stock.warmWalk);
const lowStock = probe(stockImage, '1M');
const lowCached = probe(cachedImage, '1M');
const coreDelta = lowCached.kernel - lowStock.kernel;
assert.ok(stock.warm < lowStock.warm, 'Extended RAM should save repeat shell overlay reads');
assert.equal(cached.kernel - stock.kernel - coreDelta, 64);
assert.ok(cached.warm < stock.warm);
assert.equal(cached.mount, stock.mount);
assert.ok(cached.cold > cached.warm);
assert.equal(cached.cold, cached.remount);
assert.deepEqual([lowCached.sum, lowCached.files, lowCached.mount, lowCached.walk, lowCached.warmWalk],
  [lowStock.sum, lowStock.files, lowStock.mount, lowStock.walk, lowStock.warmWalk]);
// The source record can start at a different byte offset in the two images.
for (const phase of ['cold', 'warm', 'remount']) {
  assert.ok(Math.abs(lowCached[phase] - lowStock[phase]) <= 1);
}
const packed = probe(stockImage, '4480K');
const uncached = probe(stockImage, '4416K');
assert.equal(packed.sum, uncached.sum);
assert.equal(packed.kernel - uncached.kernel, 128);
assert.equal(packed.warm, stock.warm);
assert.ok(packed.warm < uncached.warm);
// The optional index bank must leave the earlier shell banks usable.
const packedWithOption = probe(cachedImage, '4480K');
const packedWithIndex = probe(cachedImage, '4544K');
assert.equal(packedWithOption.sum, packedWithIndex.sum);
assert.equal(packedWithOption.kernel - packed.kernel, coreDelta);
assert.equal(packedWithIndex.kernel - packedWithOption.kernel, 64);
assert.equal(packedWithOption.warmWalk, packed.warmWalk);
assert.equal(packedWithIndex.warmWalk, cached.warmWalk);
console.log('The first source-tree walk used ' + cached.walk + ' ATA reads with the cache and ' +
  stock.walk + ' without it. The repeat used ' + cached.warmWalk + ' and ' + stock.warmWalk + '.');
console.log('Repeated source checksum used ' + cached.warm + ' ATA reads with the cache and ' +
  stock.warm + ' without it.');
console.log('Mount used ' + cached.mount + ' ATA reads with the cache and ' + stock.mount +
  ' without it. Remount invalidates cached sectors, writes stay current, and the image falls back at 1 MiB.');
console.log('The shell overlay cache uses 128 KiB and starts with 3,456 KiB of extended RAM.');
console.log('With 3,520 KiB of extended RAM, the optional source index uses the next 64 KiB bank.');
