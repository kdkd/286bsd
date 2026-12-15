import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { sectorBytes, sourceLba } from './cf-layout.mjs';

const source = '/usr/src/ports/extra/httpd.c';
const commands = [
  'top -b', 'cksum /etc/services', 'diskctl io', 'srcmount', 'diskctl io', 'cksum ' + source, 'diskctl io',
  'cksum ' + source, 'diskctl io', 'srcmount', 'diskctl io', 'cksum ' + source, 'diskctl io',
  'find /usr/src -name "*.inc" | wc -l', 'diskctl io',
  'find /usr/src -name "*.inc" | wc -l', 'diskctl io',
  'write /usr/cache-demo one', 'cat /usr/cache-demo',
  'write /usr/cache-demo two', 'cat /usr/cache-demo', 'vmstat -s',
];

function measure(output) {
  output = output.replaceAll('\r', '');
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

export async function verifySourceCache(run) {
  const probe = async (variant, ram) => measure(await run(variant, ram, commands));
  const stock = await probe('stock', '8M');
  const cached = await probe('cached', '8M');
  assert.equal(cached.sum, stock.sum);
  assert.equal(cached.files, stock.files);
  assert.ok(cached.warmWalk < cached.walk);
  assert.ok(cached.warmWalk < stock.warmWalk);
  const lowStock = await probe('stock', '1M');
  const lowCached = await probe('cached', '1M');
  const coreDelta = lowCached.kernel - lowStock.kernel;
  assert.ok(stock.warm < lowStock.warm, 'Extended RAM should save repeat shell overlay reads');
  assert.equal(cached.kernel - stock.kernel - coreDelta, 64);
  assert.ok(cached.warm < stock.warm);
  assert.equal(cached.mount, stock.mount);
  assert.ok(cached.cold > cached.warm);
  assert.equal(cached.cold, cached.remount);
  assert.deepEqual({ ...lowCached, kernel: lowStock.kernel }, lowStock);
  const shellCached = await probe('stock', '4672K');
  const uncached = await probe('stock', '4608K');
  assert.equal(shellCached.sum, uncached.sum);
  assert.equal(shellCached.kernel - uncached.kernel, 192);
  assert.equal(shellCached.warm, stock.warm);
  assert.ok(shellCached.warm < uncached.warm);
  // The optional index bank must leave the earlier shell banks usable.
  const shellCachedWithOption = await probe('cached', '4672K');
  const shellAndIndexCached = await probe('cached', '4736K');
  assert.equal(shellCachedWithOption.sum, shellAndIndexCached.sum);
  assert.equal(shellCachedWithOption.kernel - shellCached.kernel, coreDelta);
  assert.equal(shellAndIndexCached.kernel - shellCachedWithOption.kernel, 64);
  assert.equal(shellCachedWithOption.warmWalk, shellCached.warmWalk);
  assert.equal(shellAndIndexCached.warmWalk, cached.warmWalk);
  console.log('The first source-tree walk used ' + cached.walk + ' ATA reads with the cache and ' +
    stock.walk + ' without it. The repeat used ' + cached.warmWalk + ' and ' + stock.warmWalk + '.');
  console.log('Repeated source checksum used ' + cached.warm + ' ATA reads with the cache and ' +
    stock.warm + ' without it.');
  console.log('Mount used ' + cached.mount + ' ATA reads with the cache and ' + stock.mount +
    ' without it. Remount invalidates cached sectors, writes stay current, and the image falls back at 1 MiB.');
  console.log('The shell overlay cache uses 192 KiB and starts with 3,648 KiB of extended RAM.');
  console.log('With 3,712 KiB of extended RAM, the optional source index uses the next 64 KiB bank.');
}

export async function verifySourceCatalog(run, image) {
  const path = '/usr/src/tools/ia16-utsname.inc';
  const header = sourceLba * sectorBytes;
  const recordBytes = 64;
  const cacheCapacity = 65536 / recordBytes;
  const count = image.readUInt16LE(header + 20);
  let index = cacheCapacity;
  for (; index < count; ++index) {
    const nameAt = header + sectorBytes + index * recordBytes + 1;
    if (image.subarray(nameAt, nameAt + 58).toString('ascii').split('\0')[0] === path) break;
  }
  assert.ok(index < count, 'The test pathname must be beyond the 64 KiB cache');
  const source = readFileSync('tools/ia16-utsname.inc', 'ascii').replace(/\r?\n/g, '\r\n');
  const checksum = execFileSync('cksum', { input: source, encoding: 'ascii' }).trim();
  for (const [variant, ram] of [['stock', '1M'], ['cached', '8M']]) {
    const output = await run(variant, ram, ['srcmount', 'cksum ' + path, 'vmstat -s']);
    assert.ok(output.includes(`Mounted read-only /usr/src overlay, ${count} entries`), output);
    assert.ok(output.includes(`${checksum} ${path}\r\n`), output);
    assert.match(output, /0 ATA transfer errors/);
  }
  console.log(`Verified source record ${index} of ${count} with and without the index cache.`);
}
