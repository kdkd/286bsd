import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [, , qemu, image, capacity = '256'] = process.argv;
assert.ok(qemu && image, 'Pass QEMU and the extended RAM cache image');
const scratch = mkdtempSync(join(tmpdir(), '286bsd-ram-cache-'));
const source = '/usr/src/sys/kern/kernel.asm';
const root = '/usr/share/man/whatis';

function probe(ram, commands) {
  const disk = join(scratch, ram + '.img');
  copyFileSync(image, disk);
  return execFileSync(process.execPath, [
    'tools/at-probe.mjs', '--cf-image', disk, '--ram', ram,
    ...commands.flatMap(command => ['--command', command]),
  ], { encoding: 'ascii', env: { ...process.env, QEMU: qemu } }).replaceAll('\r', '');
}

function checksums(output, path) {
  return output.split('\n').filter(line => /^\d+ \d+ /.test(line) && line.endsWith(' ' + path));
}

try {
  const low = probe('1M', ['meminfo', 'diskctl ram on', 'echo $?', 'srcmount', 'cksum ' + source]);
  assert.doesNotMatch(low, /RAM (?:CF|read) cache/);
  assert.match(low, /echo \$\?\n1\n/);

  const high = probe('6M', [
    'meminfo', 'srcmount', 'diskctl ram off', 'diskctl io', 'cksum ' + source,
    'diskctl io', 'diskctl ram on', 'cksum ' + source, 'diskctl cache',
    'diskctl io', 'cksum ' + source, 'diskctl io', 'diskctl cache',
    'cksum ' + root, 'cksum ' + root, 'diskctl cache',
    'echo before > /spool/cache-test', 'cat /spool/cache-test',
    'echo after > /spool/cache-test', 'cat /spool/cache-test', 'diskctl cache',
    'srcmount', 'diskctl io', 'cksum ' + source, 'diskctl io',
  ]);
  assert.match(high, /disk0: extended RAM read cache enabled/);
  assert.match(high, new RegExp(`CF read cache: +${capacity} KiB extended`));
  assert.match(high, /RAM CF cache disabled/);
  assert.match(high, /\nbefore\n/);
  assert.match(high, /\nafter\n/);
  const sums = checksums(low, source);
  assert.equal(sums.length, 1, low);
  assert.deepEqual(checksums(high, source), Array(4).fill(sums[0]), high);
  const rootSums = checksums(high, root);
  assert.equal(rootSums.length, 2, high);
  assert.equal(rootSums[0], rootSums[1], high);
  const hits = [...high.matchAll(new RegExp(`RAM CF cache hits (\\d+), capacity ${capacity} KiB`, 'g'))].map(match => Number(match[1]));
  assert.equal(hits.length, 5, high);
  assert.ok(hits[2] > hits[1] && hits[3] > hits[2] && hits[4] === hits[3], high);
  const reads = [...high.matchAll(/(\d+) sectors read/g)].map(match => Number(match[1]));
  assert.equal(reads.length, 6, high);
  const uncached = reads[1] - reads[0];
  const warm = reads[3] - reads[2];
  assert.ok(warm < uncached && warm < reads[5] - reads[4], high);
  console.log('Repeated source checksum used ' + warm + ' ATA reads with the RAM cache and ' +
    uncached + ' without it.');
  console.log('The cache preserves the root and source data, and the image boots with 1 MiB RAM.');
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
