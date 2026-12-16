import { closeSync, fsyncSync, openSync, unlinkSync } from 'node:fs';
import { readBytes, writeBytes } from './cf-image-io.mjs';
import {
  atEditorLba, bootDosOnly, bootFlags, bootLba, bootMagic, bootMax, checksumWords, dosComMax, filesOverlayLba, legacyShellBuildLba,
  netRuntimeLba, rootLba, sectorBytes,
  shellBuildEnd, shellBuildLba, shellEnd, shellExtraLba, shellLayoutMagic, shellLayoutOffset, shellLba, shellMagic, sourceLba,
  pipelineLba, sourceRecordLimit, terminalCount, volumeMagic, vtSwapGeometryOffset, vtSwapLba, vtSwapMagic,
} from './cf-layout.mjs';

const workstationMagic = Buffer.from('286BSD-CF-LINK1\0');
const serverMagic = Buffer.from('286BSD-CF-LINK2\0');
const rootMagic = Buffer.from('286BSD-ROOT-v3\0');
const sourceMagic = Buffer.from('286BSD-SRCFS-v2\0');
export const overlayFiles = [
  'cc.ovl', 'editor.ovl', 'filters.ovl', 'admin.ovl', 'as.ovl', 'language.ovl',
  'cc-lib.ovl', 'make.ovl', 'pager.ovl', 'files.ovl', 'as-storage.ovl', 'pipeline.ovl',
];
const bootLimit = bootLba + 1 + bootMax;

function startsWith(bytes, magic, offset = 0) {
  return bytes.subarray(offset, offset + magic.length).equals(magic);
}

function linkedKernelLayout(kernel, server) {
  const linkMagic = server ? serverMagic : workstationMagic;
  const footer = kernel.length - (linkMagic.length + 16);
  if (footer < 0 || !startsWith(kernel, linkMagic, footer)) {
    throw new Error('Expected a loader built by a native-linked-kernel target');
  }

  const info = kernel.subarray(footer + linkMagic.length);
  const word = offset => info.readUInt16LE(offset);
  function field(offset, length) {
    const start = word(offset);
    if (!start || !length || start + length > footer) {
      throw new Error('Invalid linked kernel layout');
    }
    return kernel.subarray(start, start + length);
  }

  const count = word(6);
  if (count !== overlayFiles.length + Number(server)) {
    throw new Error(server ? 'Expected a linked server kernel' : 'Expected a linked workstation kernel');
  }
  const layout = field(4, count * 6);
  const swap = field(8, word(10));
  const root = field(12, word(14));
  const vt = startsWith(swap, vtSwapMagic, vtSwapGeometryOffset);
  if (!startsWith(swap, volumeMagic) || swap.length !== vtSwapGeometryOffset + (vt ? 6 : 0) ||
      !startsWith(root, rootMagic) || root.length !== rootMagic.length + 32) {
    throw new Error('Invalid linked kernel media signatures');
  }

  const overlays = overlayFiles.map((file, index) => {
    const offset = index * 6;
    return { file, lba: layout.readUInt16LE(offset), count: layout.readUInt16LE(offset + 2),
      checksum: layout.readUInt16LE(offset + 4) };
  });
  let runtime;
  if (server) {
    const offset = overlays.length * 6;
    runtime = {
      lba: layout.readUInt16LE(offset),
      length: layout.readUInt16LE(offset + 2),
      checksum: layout.readUInt16LE(offset + 4),
    };
  }
  return { shellBytes: word(0), shellChecksum: word(2), swap, root, vt, overlays, runtime };
}

function paddedPayload(bytes, count, checksum, name) {
  if (!bytes.length || !count || bytes.length > count * sectorBytes) {
    throw new Error(`${name} does not fit its allocated sectors`);
  }
  const padded = Buffer.alloc(count * sectorBytes);
  bytes.copy(padded);
  if (checksumWords(padded) !== checksum) throw new Error(`${name} does not match the linked kernel checksum`);
  return padded;
}

function checkSourceRanges(read, volumeBytes, writes) {
  const headerAt = sourceLba * sectorBytes;
  const header = read(headerAt, sectorBytes);
  const count = header.readUInt16LE(20);
  const indexAt = headerAt + sectorBytes;
  const indexBytes = count * 64;
  const first = sourceLba + 1 + Math.ceil(indexBytes / sectorBytes);
  if (!startsWith(header, sourceMagic) || !count || count > sourceRecordLimit ||
      header.readUInt16LE(22) !== first || first * sectorBytes > volumeBytes) {
    throw new Error('Invalid CF source index');
  }

  const records = read(indexAt, indexBytes);
  for (let row = 0; row < indexBytes; row += 64) {
    const size = records.readUInt16LE(row + 60);
    if (!size) continue;
    const position = records.readUInt16LE(row + 62);
    const start = (position & 0x7fff) * sectorBytes + (position >>> 15) * 256 + records[row + 59];
    const end = start + size;
    if (end > volumeBytes) throw new Error('CF source record extends past the volume');
    const clash = writes.find(change => change.start < end && start < change.start + change.bytes.length);
    if (clash) {
      const name = records.subarray(row + 1, row + 59).toString('ascii').split('\0', 1)[0];
      throw new Error(`${clash.name} overlaps source file ${name}`);
    }
  }
}

export function packRebuild(fd, size, volume, output, readArtifact, server = false) {
  const kernel = readArtifact('linked-kernel.com');
  const built = linkedKernelLayout(kernel, server);
  const volumeAt = volume.start * sectorBytes;
  const volumeBytes = volume.length * sectorBytes;
  function read(position, length) {
    if (position + length > volumeBytes) throw new Error('CF layout extends past the volume');
    return readBytes(fd, volumeAt + position, length);
  }

  const diskSwap = read(0, sectorBytes);
  if (startsWith(diskSwap, vtSwapMagic, vtSwapGeometryOffset) !== built.vt ||
      !startsWith(diskSwap, built.swap)) {
    throw new Error('Linked kernel and CF image use different swap layouts');
  }
  if (!read(rootLba * sectorBytes, built.root.length).equals(built.root)) {
    throw new Error('Linked kernel and CF image have different root data');
  }

  const count = Math.ceil(kernel.length / sectorBytes);
  const boot = read(bootLba * sectorBytes, sectorBytes);
  if (!startsWith(boot, bootMagic)) throw new Error('CF boot area has no kernel header');
  const externalLoader = count > bootMax;
  if (externalLoader && (!server || volume.start !== 0 || kernel.length > dosComMax)) {
    throw new Error('Linked kernel uses ' + kernel.length + ' bytes and CF boot area holds ' + bootMax * sectorBytes);
  }
  const writes = [{ name: 'Boot header', start: bootLba * sectorBytes, bytes: boot }];
  if (externalLoader) {
    boot[bootFlags] |= bootDosOnly;
  } else {
    boot[bootFlags] &= ~bootDosOnly;
    const bootData = Buffer.alloc(count * sectorBytes);
    kernel.copy(bootData);
    boot.writeUInt16LE(count, 16);
    boot.writeUInt16LE(checksumWords(bootData), 18);
    writes.push({ name: 'Linked kernel', start: (bootLba + 1) * sectorBytes, bytes: bootData });
  }

  const shell = read(shellLba * sectorBytes, sectorBytes);
  if (!startsWith(shell, shellMagic) || !startsWith(shell, shellLayoutMagic, shellLayoutOffset)) {
    throw new Error('Expected a CF image with a recorded shell layout');
  }
  const resident = readArtifact('shell.bin');
  const installedBytes = shell.readUInt16LE(16);
  const overlayLocations = shellLayoutOffset + shellLayoutMagic.length;
  // The compiler overlay starts immediately after the reserved resident area.
  const compilerLba = shell.readUInt16LE(overlayLocations);
  const shellCount = compilerLba - (shellLba + 1);
  if (shellCount <= 0 || compilerLba > shellEnd || !installedBytes || installedBytes > shellCount * sectorBytes ||
      resident.length !== built.shellBytes || (!server && installedBytes !== resident.length)) {
    throw new Error('Rebuilt resident shell size differs from the CF layout');
  }
  const shellData = paddedPayload(resident, shellCount, built.shellChecksum, 'shell.bin');
  shell.writeUInt16LE(built.shellBytes, 16);
  shell.writeUInt16LE(built.shellChecksum, 18);

  writes.push(
    { name: 'Shell header', start: shellLba * sectorBytes, bytes: shell },
    { name: 'Resident shell', start: (shellLba + 1) * sectorBytes, bytes: shellData },
  );
  let lowLimit = bootLimit;
  if (built.vt) {
    lowLimit = vtSwapLba + (terminalCount - 1) * diskSwap.readUInt16LE(vtSwapGeometryOffset + 4);
  }
  for (const [index, overlay] of built.overlays.entries()) {
    const { file, lba, count, checksum } = overlay;
    const low = lba >= lowLimit && lba + count <= shellEnd;
    const high = lba >= pipelineLba && lba + count <= sourceLba;
    const editor = !server && file === 'editor.ovl' && lba === atEditorLba && lba + count <= pipelineLba;
    const make = file === 'make.ovl' && (lba === shellBuildLba || lba === legacyShellBuildLba) &&
      lba + count <= shellBuildEnd;
    const files = file === 'files.ovl' && lba === filesOverlayLba && lba + count <= shellBuildLba;
    if (!(low || high || editor || make || files) || shell.readUInt16LE(20 + 2 * index) !== count ||
        shell.readUInt16LE(overlayLocations + 2 * index) !== lba) {
      throw new Error(`${file} does not match the recorded CF layout`);
    }
    const bytes = paddedPayload(readArtifact(file), count, checksum, file);
    writes.push({ name: file, start: lba * sectorBytes, bytes });
  }
  if (built.runtime) {
    const { lba, length, checksum } = built.runtime;
    const count = Math.ceil(length / sectorBytes);
    if (!length || lba !== netRuntimeLba || lba < lowLimit || lba + count > shellExtraLba) {
      throw new Error('Invalid linked server runtime extent');
    }
    const file = '286net.rt';
    const runtime = readArtifact(file);
    if (runtime.length !== length) throw new Error(`${file} does not match the linked kernel size`);
    const bytes = paddedPayload(runtime, count, checksum, file);
    writes.push({ name: file, start: lba * sectorBytes, bytes });
  }
  writes.sort((a, b) => a.start - b.start);
  let end = 0;
  for (const change of writes) {
    if (change.start < end) throw new Error(`Overlapping CF extent: ${change.name}`);
    end = change.start + change.bytes.length;
  }
  if (end > volumeBytes) throw new Error('CF layout extends past the volume');
  checkSourceRanges(read, volumeBytes, writes);

  const dest = openSync(output, 'wx');
  try {
    for (let at = 0; at < size; at += 1024 * 1024) {
      const length = Math.min(1024 * 1024, size - at);
      writeBytes(dest, readBytes(fd, at, length), at);
    }
    for (const { start, bytes } of writes) writeBytes(dest, bytes, volumeAt + start);
    fsyncSync(dest);
  } catch (error) {
    unlinkSync(output);
    throw error;
  } finally {
    closeSync(dest);
  }
}
