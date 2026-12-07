import { readFileSync } from 'node:fs';
import { pack } from './pack.mjs';
import { checksumWords, sectorBytes, shellBinary } from './cf-layout.mjs';
import { writeGeneratedFile } from './generated-file.mjs';

const [input, output] = process.argv.slice(2);
const image = readFileSync(input);
const { bytes: shellBytes, sectors, values: exports, payloads, overlays } = shellBinary(image);

const values = [];
const payload = [];

function emitBytes(label, bytes) {
  payload.push(label + ':');
  for (let offset = 0; offset < bytes.length; offset += 24) {
    payload.push('    db ' + bytes.subarray(offset, offset + 24).join(','));
  }
  payload.push(label + '_end:');
}

for (const [label, value] of exports) values.push(label + ' equ ' + value);
for (const { type, label, value, end } of payloads) {
  const bytes = image.subarray(value, end);
  emitBytes(label, type === 3 ? pack(bytes) : bytes);
}

const shell = image.subarray(0, shellBytes);
const padded = Buffer.alloc(sectors * sectorBytes);
shell.copy(padded);
values.push(`shell_image_bytes equ ${shellBytes}`);
values.push(`shell_image_sectors equ ${sectors}`);
values.push(`shell_image_checksum equ ${checksumWords(padded)}`);
for (const { label, lba, count, padded } of overlays) {
  values.push(`${label}_lba equ ${lba}`, `${label}_sectors equ ${count}`,
    `${label}_checksum equ ${checksumWords(padded)}`);
}
payload.push('%ifndef CF_SPLIT_SHELL');
emitBytes('shell_packed', pack(shell));
payload.push('%endif');
writeGeneratedFile(output, [...values, '%macro shell_payload 0', ...payload, '%endmacro', ''].join('\n'));
