import {
  closeSync, fstatSync, fsyncSync, openSync, readSync, writeFileSync, writeSync,
} from 'node:fs';
import {
  checksumOffset, checksumWords, directoryFlag, generationOffset, groupCount, groupFiles,
  groupSectors, idOffset, legacySectors, lengthOffset, maxFileBytes, mtimeOffset, recordBytes,
  moveChecksumOffset, moveLba, moveMagic, parentIdOffset, parentSlotMask, parentSlotOffset,
  sectorBytes, spoolDirectoryMagic,
  spoolLba, spoolMagic, spoolWideMagic, volumeMagic, volumeSectors,
  wideGroupCount, wideVolumeSectors, maxVolumeSectors,
} from './cf-layout.mjs';

const spoolFormats = [spoolMagic, spoolDirectoryMagic, spoolWideMagic];

function readBytes(fd, position, length) {
  const bytes = Buffer.alloc(length);
  for (let offset = 0; offset < length;) {
    const count = readSync(fd, bytes, offset, length - offset, position + offset);
    if (!count) throw new Error('Unexpected end of file');
    offset += count;
  }
  return bytes;
}

function writeBytes(fd, bytes, position) {
  for (let offset = 0; offset < bytes.length;) {
    const count = writeSync(fd, bytes, offset, bytes.length - offset, position + offset);
    if (!count) throw new Error('Could not finish writing the image');
    offset += count;
  }
}

function findVolume(fd, sectors) {
  const first = readBytes(fd, 0, sectorBytes);
  if (first.subarray(0, volumeMagic.length).equals(volumeMagic)) {
    return { start: 0, length: sectors };
  }
  if (first.readUInt16LE(510) !== 0xaa55) throw new Error('Missing 286BSD volume or MBR');
  const entries = Array.from({ length: 4 }, (_, index) => {
    const offset = 446 + 16 * index;
    return {
      flag: first[offset], type: first[offset + 4],
      start: first.readUInt32LE(offset + 8), length: first.readUInt32LE(offset + 12),
    };
  });
  const matches = entries.filter(({ type }) => type === 0xda);
  const volume = matches[0];
  if (matches.length !== 1 || volume.flag || !volume.start ||
      volume.start + volume.length > sectors ||
      volume.start + Math.min(volume.length, maxVolumeSectors) > 0x10000000) {
    throw new Error('Expected one inactive 286BSD primary partition inside the image');
  }
  const end = volume.start + Math.min(volume.length, maxVolumeSectors);
  if (entries.some((entry) => entry !== volume && entry.type &&
      entry.start < end && entry.start + entry.length > volume.start)) {
    throw new Error('The 286BSD primary partition overlaps another partition');
  }
  const marker = readBytes(fd, volume.start * sectorBytes, volumeMagic.length);
  if (!marker.equals(volumeMagic)) throw new Error('Missing 286BSD volume marker');
  return volume;
}

function readBank(fd, lba, maximumVersion) {
  const bytes = readBytes(fd, lba * sectorBytes, sectorBytes);
  const signature = bytes.subarray(0, spoolMagic.length);
  const version = spoolFormats.findIndex((magic) => signature.equals(magic)) + 1;
  if (!version || version > maximumVersion) return null;
  const directories = version >= 2;
  const expected = bytes.readUInt16LE(checksumOffset);
  bytes.writeUInt16LE(0, checksumOffset);
  if (checksumWords(bytes) !== expected) return null;
  for (let slot = 1; slot <= groupFiles; slot++) {
    const offset = slot * recordBytes;
    const zero = bytes.indexOf(0, offset);
    if (bytes.readUInt16LE(offset + lengthOffset) > maxFileBytes ||
        zero < 0 || zero >= offset + (directories ? parentSlotOffset : lengthOffset)) return null;
  }
  return { bytes, version, directories, generation: bytes.readUInt16LE(generationOffset) };
}

function readDirectory(fd, volume) {
  if (volume.length > moveLba) {
    const intent = readBytes(fd, (volume.start + moveLba) * sectorBytes, sectorBytes);
    if (intent.subarray(0, moveMagic.length).equals(moveMagic)) {
      const checksum = intent.readUInt16LE(moveChecksumOffset);
      intent.writeUInt16LE(0, moveChecksumOffset);
      if (checksumWords(intent) === checksum) {
        throw new Error('Boot disk-loaded 286BSD 1.05 or later to recover a pending spool rename');
      }
    }
  }
  const wide = volume.length >= wideVolumeSectors;
  const count = wide ? wideGroupCount : volume.length >= volumeSectors ? groupCount : 1;
  const maximumVersion = wide ? 3 : 2;
  const entries = [];
  let version;
  for (let group = 0; group < count; group++) {
    const base = volume.start + spoolLba + group * groupSectors;
    let first = readBank(fd, base, maximumVersion);
    let second = readBank(fd, base + 1, maximumVersion);
    version ??= first?.version ?? second?.version;
    if (version && version < 3 && group >= groupCount) break;
    if (first && first.version !== version) first = null;
    if (second && second.version !== version) second = null;
    const next = first && second && ((second.generation - first.generation) << 16) > 0;
    const active = next || !first ? second : first;
    if (!active) continue;
    for (let slot = 1; slot <= groupFiles; slot++) {
      const offset = slot * recordBytes;
      const type = active.directories ? active.bytes[offset + parentSlotOffset] : 0;
      entries.push({
        name: active.bytes.toString('latin1', offset, active.bytes.indexOf(0, offset)),
        length: active.bytes.readUInt16LE(offset + lengthOffset), offset,
        slot: group * (groupFiles + 1) + slot,
        id: active.bytes.readUInt16LE(offset + idOffset),
        parentSlot: type & parentSlotMask,
        parentId: active.directories ? active.bytes.readUInt16LE(offset + parentIdOffset) : 0,
        directory: Boolean(type & directoryFlag),
        data: (base + 2 + (slot - 1) * recordBytes) * sectorBytes,
        nextBank: (base + Number(active === first)) * sectorBytes, active,
      });
    }
  }
  if (!entries.length) throw new Error('No readable spool directory groups');
  return { entries, directories: version >= 2 };
}

function entryPath(entry, entries) {
  let path = entry.name;
  const visited = new Set();
  while (entry.parentSlot) {
    if (visited.has(entry.slot)) return null;
    visited.add(entry.slot);
    const parent = entries.find((item) => item.slot === entry.parentSlot &&
      item.id === entry.parentId && item.name && item.directory);
    if (!parent) return null;
    path = `${parent.name}/${path}`;
    entry = parent;
  }
  return entry.parentId === 0 ? path : null;
}

function findChild(entries, parent, name) {
  const matches = entries.filter((item) => item.name === name &&
    item.parentSlot === parent.slot && item.parentId === parent.id);
  if (matches.length > 1) throw new Error(`Ambiguous spool name: ${name}`);
  return matches[0];
}

function importFile(fd, local, name, entry, parent) {
  const source = openSync(local, 'r');
  let bytes;
  let mtime;
  try {
    const stat = fstatSync(source);
    if (!stat.isFile() || stat.size > maxFileBytes) {
      throw new Error(`Input must be a regular file of at most ${maxFileBytes} bytes`);
    }
    bytes = readBytes(source, 0, stat.size);
    mtime = stat.mtime;
  } finally {
    closeSync(source);
  }

  writeBytes(fd, bytes, entry.data);
  fsyncSync(fd);
  const { active, offset, nextBank } = entry;
  const generation = (active.generation + 1) & 0xffff;
  const bank = active.bytes;
  bank.fill(0, offset, offset + recordBytes);
  bank.write(name, offset, 'ascii');
  if (active.directories) {
    bank[offset + parentSlotOffset] = parent.slot;
    bank.writeUInt16LE(parent.id, offset + parentIdOffset);
  }
  bank.writeUInt16LE(bytes.length, offset + lengthOffset);
  bank.writeUInt16LE(generation, offset + idOffset);
  const stamp = mtimeOffset + 4 * (offset / recordBytes - 1);
  const year = mtime.getUTCFullYear();
  if (year >= 1980 && year <= 2107) {
    const date = ((year - 1980) << 9) | ((mtime.getUTCMonth() + 1) << 5) | mtime.getUTCDate();
    const time = (mtime.getUTCHours() << 11) | (mtime.getUTCMinutes() << 5) | (mtime.getUTCSeconds() >> 1);
    bank.writeUInt16LE(time, stamp);
    bank.writeUInt16LE(date, stamp + 2);
  } else {
    bank.fill(0, stamp, stamp + 4);
  }
  bank.writeUInt16LE(generation, generationOffset);
  bank.writeUInt16LE(checksumWords(bank), checksumOffset);
  writeBytes(fd, bank, nextBank);
  fsyncSync(fd);
}

function main(args) {
  const [command, path, guestPath, local] = args;
  const list = command === 'ls';
  const put = command === 'put';
  if (!(list || put || command === 'get') || args.length !== (list ? 2 : 4)) {
    throw new Error('Usage: node tools/cfspool.mjs ls IMAGE | get IMAGE PATH NEW-FILE | put IMAGE PATH FILE');
  }
  const parts = list ? [] : guestPath.split('/');
  if (!list && (guestPath.length > 56 || parts.some((part) =>
    !part || /[^\x20-\x7e]/.test(part) || part === '.' || part === '..'))) {
    throw new Error('Use a relative spool path of up to 56 ASCII bytes');
  }
  const fd = openSync(path, put ? 'r+' : 'r');
  try {
    const stat = fstatSync(fd);
    if (!stat.isFile() || !stat.size || stat.size % sectorBytes) {
      throw new Error('Expected a sector-aligned regular image file');
    }
    const volume = findVolume(fd, stat.size / sectorBytes);
    if (volume.length < legacySectors) throw new Error('This volume has no spool directory');
    const { entries, directories } = readDirectory(fd, volume);
    if (list) {
      for (const entry of entries) {
        if (!entry.name) continue;
        const name = entryPath(entry, entries);
        if (name) console.log(`${entry.length}\t${name}${entry.directory ? '/' : ''}`);
      }
      return;
    }
    if (!directories && parts.length > 1) throw new Error('This image uses a flat spool directory');
    const name = parts.pop();
    let parent = { slot: 0, id: 0 };
    for (const directory of parts) {
      parent = findChild(entries, parent, directory);
      if (!parent?.directory) throw new Error(`Spool directory missing: ${directory}`);
    }
    const match = findChild(entries, parent, name);
    if (put) {
      if (match) throw new Error(`File exists: ${guestPath}`);
      const entry = entries.find((item) => item.name === '');
      if (!entry) throw new Error('The spool directory is full');
      importFile(fd, local, name, entry, parent);
    } else {
      if (!match || match.directory) throw new Error(`Expected a file named ${guestPath}`);
      writeFileSync(local, readBytes(fd, match.data, match.length), { flag: 'wx' });
    }
  } finally {
    closeSync(fd);
  }
}

try {
  main(process.argv.slice(2));
} catch (error) {
  console.error(`cfspool: ${error.message}`);
  process.exitCode = 1;
}
