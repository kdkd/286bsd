import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { crc32, gunzipSync, gzipSync } from 'node:zlib';

const [scratch, program] = process.argv.slice(2);
const disk = join(scratch, 'disk.img');
const extracted = join(scratch, 'extracted');
const input = Buffer.concat(Array.from({ length: 1024 }, (_, index) =>
  createHash('sha256').update(String(index)).digest()));

// Follow a 32 KiB stored block with a fixed-code match at distance 32768.
const bits = [];
function append(value, width, code = false) {
  for (let index = 0; index < width; index++) {
    bits.push((value >>> (code ? width - index - 1 : index)) & 1);
  }
}
append(3, 3);          // Final fixed Huffman block.
append(197, 8, true);  // Literal/length symbol 285, a 258-byte match.
append(29, 5, true);
append(8191, 13);      // Distance symbol 29 with the largest extra value.
append(0, 7, true);    // End of block.
const fixed = Buffer.alloc(Math.ceil(bits.length / 8));
for (const [index, bit] of bits.entries()) fixed[index >>> 3] |= bit << (index & 7);
const first = Buffer.concat([input, input.subarray(0, 258)]);
const trailer = Buffer.alloc(8);
trailer.writeUInt32LE(crc32(first), 0);
trailer.writeUInt32LE(first.length, 4);
const header = Buffer.from([31, 139, 8, 0, 0, 0, 0, 0, 0, 255]);
const stored = Buffer.from([0, 0, 128, 255, 127]);
const second = Buffer.from('286BSD disk-backed history\n'.repeat(192));
const expected = Buffer.concat([first, second]);
const archive = Buffer.concat([header, stored, input, fixed, trailer, gzipSync(second)]);
assert.deepEqual(gunzipSync(archive), expected);

const damaged = Buffer.from(archive);
damaged[damaged.length - 8] ^= 1;
for (const [name, data] of [['archive.gz', archive], ['damaged.gz', damaged]]) {
  const path = join(scratch, name);
  writeFileSync(path, data);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'gunzip', program]);
const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk,
  '--command', '/usr/gunzip -c /usr/archive.gz > /usr/output',
  '--command', '/usr/gunzip -t /usr/damaged.gz; test "$?" -eq 1',
  '--command', 'ls -a1 /usr', '--check-status', '--get', '/usr/output', '--out', extracted],
  { encoding: 'latin1' });
assert.match(serial, /extended memory = 0 KiB/);
assert.doesNotMatch(serial, /\r\n\.gunzip-[0-7]+\r\n/);
assert.deepEqual(readFileSync(extracted), expected);
console.log('Passed: gunzip uses CF history with no extended memory, spans a 32 KiB match, and detects a bad CRC.');
