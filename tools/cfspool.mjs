import {
  closeSync, fstatSync, fsyncSync, openSync, writeFileSync,
} from 'node:fs';
import { readBytes, writeBytes } from './cf-image-io.mjs';
import { packRebuild } from './cf-repack.mjs';
import {
  bootDosOnly, bootFlags, bootLba, bootMagic, bootMax, checksumOffset, checksumWords, directoryFlag, generationOffset, groupCount, groupFiles,
  extentSectors, groupSectors, idOffset, minSpoolSectors, lengthOffset, maxFileBytes, mtimeOffset, recordBytes,
  moveChecksumOffset, moveLba, moveMagic, parentIdOffset, parentSlotMask, parentSlotOffset,
  sectorBytes, spoolDirectoryMagic,
  spoolLba, spoolMagic, spoolWideMagic, volumeMagic, volumeSectors,
  wideGroupCount, wideVolumeSectors, maxVolumeSectors,
} from './cf-layout.mjs';

const spoolFormats = [spoolMagic, spoolDirectoryMagic, spoolWideMagic];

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
    if (zero < 0 || zero >= offset + (directories ? parentSlotOffset : lengthOffset)) return null;
  }
  return { bytes, version, directories, generation: bytes.readUInt16LE(generationOffset) };
}

function readDirectory(fd, volume, requireAll = false) {
  if (volume.length > moveLba) {
    const intent = readBytes(fd, (volume.start + moveLba) * sectorBytes, sectorBytes);
    if (intent.subarray(0, moveMagic.length).equals(moveMagic)) {
      const checksum = intent.readUInt16LE(moveChecksumOffset);
      intent.writeUInt16LE(0, moveChecksumOffset);
      if (checksumWords(intent) === checksum) {
        throw new Error('Boot the matching disk-loaded 286BSD kernel to recover a pending spool rename');
      }
    }
  }
  const wide = volume.length >= wideVolumeSectors;
  const count = wide ? wideGroupCount : volume.length >= volumeSectors ? groupCount : 1;
  const maximumVersion = wide ? 3 : 2;
  const entries = [];
  let groups = 0;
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
    if (!active) {
      if (requireAll) throw new Error(`Spool group ${group + 1} has no valid directory bank`);
      continue;
    }
    groups++;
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
        data: (base + 2 + (slot - 1) * extentSectors) * sectorBytes,
        nextBank: (base + Number(active === first)) * sectorBytes, active,
      });
    }
  }
  if (!entries.length) throw new Error('No readable spool directory groups');
  return { entries, directories: version >= 2, groups };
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

function readFileEntry(fd, entry, path) {
  if (!entry || entry.directory) throw new Error(`Expected a file named ${path}`);
  return readBytes(fd, entry.data, entry.length);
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
  if (!bank[offset]) bank[mtimeOffset + groupFiles * 4 + offset / recordBytes - 1] = 0;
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

function readVolume(fd) {
  const stat = fstatSync(fd);
  const { size } = stat;
  if (!stat.isFile() || !size || size % sectorBytes) {
    throw new Error('Expected a sector-aligned regular image file');
  }
  return { size, volume: findVolume(fd, size / sectorBytes) };
}

function checkImage(fd, volume, entries, groups) {
  const bootAt = (volume.start + bootLba) * sectorBytes;
  const header = readBytes(fd, bootAt, sectorBytes);
  const kernelSectors = header.readUInt16LE(16);
  if (!header.subarray(0, bootMagic.length).equals(bootMagic) ||
      kernelSectors < 1 || kernelSectors > bootMax || bootLba + 1 + kernelSectors > volume.length) {
    throw new Error('Invalid CF boot header');
  }
  const kernel = readBytes(fd, bootAt + sectorBytes, kernelSectors * sectorBytes);
  if (checksumWords(kernel) !== header.readUInt16LE(18)) throw new Error('CF kernel checksum mismatch');

  const volumeEnd = (volume.start + volume.length) * sectorBytes;
  const paths = new Set();
  for (const entry of entries) {
    if (!entry.name) continue;
    const path = entryPath(entry, entries);
    if (!path) throw new Error(`Invalid parent for spool entry ${entry.name}`);
    if (paths.has(path)) throw new Error(`Duplicate spool path ${path}`);
    if (entry.data + entry.length > volumeEnd) throw new Error(`Spool path ${path} extends past the volume`);
    paths.add(path);
  }
  console.log(`Verified ${kernelSectors} kernel sectors, ${groups} spool groups, and ${paths.size} spool entries.`);
  if (header[bootFlags] & bootDosOnly) console.log('This image boots with its companion FreeDOS loader.');
}

function main(args) {
  const [command, path, guestPath, local] = args;
  const list = command === 'ls';
  const check = command === 'check';
  const put = command === 'put';
  const pack = command === 'pack';
  const packNet = command === 'pack-net';
  if (!(list || check || put || pack || packNet || command === 'get') || args.length !== (list || check ? 2 : pack ? 3 : 4)) {
    throw new Error('Usage: node tools/cfspool.mjs ls IMAGE | check IMAGE | get IMAGE PATH NEW-FILE | put IMAGE PATH FILE | pack IMAGE NEW-IMAGE | pack-net BUILD-IMAGE SERVER NEW-IMAGE');
  }
  const parts = list || check || pack || packNet ? [] : guestPath.split('/');
  if (parts.length && (guestPath.length > 56 || parts.some((part) =>
    !part || /[^\x20-\x7e]/.test(part) || part === '.' || part === '..'))) {
    throw new Error('Use a relative spool path of up to 56 ASCII bytes');
  }
  const fd = openSync(path, put ? 'r+' : 'r');
  try {
    const { size, volume } = readVolume(fd);
    if (volume.length < minSpoolSectors) throw new Error('This volume has no spool directory');
    const { entries, directories, groups } = readDirectory(fd, volume, check);
    if (check) {
      checkImage(fd, volume, entries, groups);
      return;
    }
    const root = { slot: 0, id: 0 };
    if (packNet) {
      const parent = findChild(entries, root, 'build');
      if (!parent?.directory) throw new Error('Build the server shell in /usr/build first');
      const target = openSync(guestPath, 'r');
      try {
        const server = readVolume(target);
        readDirectory(target, server.volume);
        packRebuild(target, server.size, server.volume, local,
          name => readFileEntry(fd, findChild(entries, parent, name), `build/${name}`), true);
      } finally {
        closeSync(target);
      }
      return;
    }
    if (pack) {
      packRebuild(fd, size, volume, guestPath,
        name => readFileEntry(fd, findChild(entries, root, name), name));
      return;
    }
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
    let parent = root;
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
      writeFileSync(local, readFileEntry(fd, match, guestPath), { flag: 'wx' });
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
