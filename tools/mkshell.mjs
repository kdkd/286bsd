import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { pack } from './pack.mjs';
import { checksumWords, networkStore, sectorBytes, shellBinary } from './cf-layout.mjs';
import { writeGeneratedFile } from './generated-file.mjs';

export function shellSource(image, info = shellBinary(image), {
  storePrefixPath, residentRelinks = [], diskNetStore = false,
} = {}) {
  const { bytes: shellBytes, sectors, values: exports, payloads, overlays } = info;

  const values = [];
  const payload = [];
  const diskStore = diskNetStore || storePrefixPath ? networkStore(image, info) : null;

  function emitBytes(label, bytes) {
    payload.push(label + ':');
    for (let offset = 0; offset < bytes.length; offset += 24) {
      payload.push('    db ' + bytes.subarray(offset, offset + 24).join(','));
    }
    payload.push(label + '_end:');
  }

  function value(label, original, relocated) {
    if (relocated) values.push('%ifdef RELOCATE_RESIDENT', `${label} equ kernel_${relocated}`, '%else');
    values.push(`${label} equ ${original}`);
    if (relocated) values.push('%endif');
  }

  for (const [label, original] of exports) value(label, original, residentRelinks.includes(label) ? label : null);
  for (const { type, label, value, end } of payloads) {
    const bytes = image.subarray(value, end);
    if (label === 'store_payload' && overlays.length) {
      if (diskStore) {
        if (storePrefixPath) values.push('%ifndef REBUILT_NET_STORE');
        values.push('%define CF_NET_DISK_STORE 1', `net_runtime_bytes equ ${diskStore.length}`,
          `net_runtime_checksum equ ${checksumWords(diskStore.padded)}`);
        if (storePrefixPath) {
          values.push('%endif');
          payload.push('store_payload:', `    incbin "${storePrefixPath}"`, 'store_payload_end:');
        } else {
          emitBytes(label, pack(diskStore.catalog));
        }
        continue;
      }
      payload.push('%ifdef REBUILT_STORE', 'store_payload:', '    incbin "/spool/store.pak"',
        'store_payload_end:', '%else');
      emitBytes(label, pack(bytes));
      payload.push('%endif');
      continue;
    }
    emitBytes(label, type === 3 ? pack(bytes) : bytes);
  }

  const shell = image.subarray(0, shellBytes);
  const padded = Buffer.alloc(sectors * sectorBytes);
  shell.copy(padded);
  value('shell_image_bytes', shellBytes, residentRelinks.length ? 'image_bytes' : null);
  values.push(`shell_image_sectors equ ${sectors}`);
  values.push(`shell_image_checksum equ ${checksumWords(padded)}`);
  for (const { label, lba, count, padded } of overlays) {
    values.push(`${label}_lba equ ${lba}`, `${label}_sectors equ ${count}`,
      `${label}_checksum equ ${checksumWords(padded)}`);
  }
  if (overlays.length === 0) emitBytes('shell_packed', pack(shell));
  return [...values, '%macro shell_payload 0', ...payload, '%endmacro', ''].join('\n');
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  const [, , input, output, option] = process.argv;
  if (option && option !== '--disk-net-store') throw new Error('Unknown shell source option: ' + option);
  writeGeneratedFile(output, shellSource(readFileSync(input), undefined, { diskNetStore: Boolean(option) }));
}
