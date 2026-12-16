import { execFileSync } from 'node:child_process';
import { openSync, closeSync, ftruncateSync, readFileSync, readdirSync, writeFileSync, writeSync } from 'node:fs';
import { basename, join } from 'node:path';
import {
  bootLba, bootMagic, bootMax, checksumOffset, checksumWords, generationOffset,
  groupCount, groupSectors, rootLba, rootSourceLba, sectorBytes, spoolDirectoryMagic, spoolLba,
  networkStore, netCatalogLba, netEditorLba, netRuntimeLba, shellBinary, shellEnd, shellLayoutMagic, shellLayoutOffset, shellLba, shellMagic,
  shellStoreLayout, sourceBackedRootFiles, sourceDiskSectors, sourceLba, sourceRecordLimit,
  spoolMagic, spoolWideMagic, volumeSectors, sourceVolumeSectors, splitVolumeSectors,
  wideGroupCount, wideVolumeSectors, maxVolumeSectors, terminalCount, volumeMagic,
  vtSwapGeometryOffset, vtSwapLba, vtSwapMagic, workerDescriptors,
} from './cf-layout.mjs';
import { shellSource } from './mkshell.mjs';
import { locateDatabase } from './locate-db.mjs';
import { makeZStory } from './z-story.mjs';

const args = process.argv.slice(2);
const bootstrapLba = 1024;
const sourceExtraLba = 1152;
const shellOverlays = [
  'make', 'assembler', 'resident', 'compiler', 'cc-library', 'files', 'editor', 'filters',
  'language', 'pager', 'pipeline', 'resident-layout',
];
const serverOverlayRelinks = ['make', 'assembler', 'as-storage', 'files', 'editor', 'filters', 'language', 'pager', 'pipeline', 'admin-net'];
const compilerRuntimeImport = /^compiler_(lib_|worker_)/;
const residentKernelRelinks = [
  'overlay_current', 'exec_path', 'exec_path_set', 'user_restart', 'fault_image', 'executable_ready', 'cwd_path',
  'shell_var_segment',
];
const companion = args[0] === '--companion';
const cfDirectories = args[0] === '--cf-dirs';
const cfWide = args[0] === '--cf-wide';
const cfPartition = args[0] === '--cf' || cfDirectories || cfWide;
const compactTree = args[0] === '--tree-compact';
const treeOnly = compactTree || args[0] === '--tree';
if (companion || cfPartition || treeOnly) args.shift();
const [output, binaryPath = 'build/286BSD.COM', listingPath = 'build/kernel.lst', shellPath, serverShellPath] = args;
if (!output || args.length > 5 || (shellPath && !cfPartition)) {
  throw new Error('Usage: node tools/mkbuilddisk.mjs [--cf | --cf-dirs | --cf-wide | --companion | --tree | --tree-compact] NEW-IMAGE [COM LISTING [CF-SHELL [CF-SERVER-SHELL]]]');
}
if (treeOnly) {
  const fd = openSync(output, 'wx');
  try {
    writeSourceTree(fd, { forDos: true, compact: compactTree });
  } finally {
    closeSync(fd);
  }
  process.exit(0);
}

const image = readFileSync(binaryPath);
const clockInstruction = image.indexOf(Buffer.from([0xb8, 0x9c, 0x2e, 0xe6, 0x40]));
if (clockInstruction < 3 || clockInstruction >= 99) throw new Error('Default PIC/PIT module is missing');
const listing = readFileSync(listingPath, 'utf8');
const instructions = new Map();
const targetOffsets = new Set();

for (const line of listing.split('\n')) {
  const at = line.match(/^\s*\d+\s+([0-9a-f]{8})\s+/i);
  if (!at) continue;
  const offset = Number.parseInt(at[1], 16);
  if (offset >= image.length || instructions.has(offset)) continue;
  const op = image[offset];
  const source = line.slice(40).split(';', 1)[0].trim();
  // Short branches can keep their assembled offsets. Near branches
  // carry symbols so the native bootstrap resolves shared entry points.
  if (!((op === 0xe8 && /^call\s+/.test(source)) || (op === 0xe9 && /^jmp\s+/.test(source)))) continue;
  const size = 3;
  const target = (offset + size + image.readInt16LE(offset + 1)) & 0xffff;
  if (target >= image.length) continue;
  targetOffsets.add(target);
  instructions.set(offset, { size, op, target });
}
// The native assembler patches this immediate when selecting a clock module.
instructions.set(clockInstruction, { size: 3 });

const sorted = [...targetOffsets].sort((a, b) => a - b);
const symbols = new Map(sorted.map((offset, id) => [offset, id]));
for (const [offset, { size }] of instructions) {
  const internalLabel = Array.from({ length: size - 1 }, (_, i) => symbols.has(offset + i + 1)).some(Boolean);
  if (internalLabel) {
    if (offset === clockInstruction) throw new Error('Unexpected label inside the PIT instruction');
    instructions.delete(offset);
  }
}
const baseHeaderBytes = 32;
const callTableEntries = 68;
const headerBytes = baseHeaderBytes + 2 * callTableEntries;
const callCounts = new Map();
for (const { op, target } of instructions.values()) {
  if (op === 0xe8) callCounts.set(target, (callCounts.get(target) ?? 0) + 1);
}
const commonCalls = [...callCounts].sort(([a, aCount], [b, bCount]) => bCount - aCount || a - b)
  .slice(0, callTableEntries).map(([offset]) => symbols.get(offset));
const commonCallIndex = new Map(commonCalls.map((id, index) => [id, index]));
const records = [];
const metrics = { instructions: 0, symbolicBranches: 0, commonCalls: 0, fillBytes: 0 };
const previous = new Int32Array(image.length).fill(-1);
const lastMatch = new Map();
for (let offset = 0; offset + 3 <= image.length; offset++) {
  const key = image.readUIntBE(offset, 3);
  previous[offset] = lastMatch.get(key) ?? -1;
  lastMatch.set(key, offset);
}

function word(value) {
  return [value & 255, value >>> 8];
}

function emit(...chunks) {
  records.push(...chunks);
}

function emitRawLiteral(span) {
  if (!span.length) return;
  const header = Buffer.from(span.length <= 64 ? [0x40 + span.length - 1] : [1, ...word(span.length)]);
  emit(header, span);
}

function outputMatches(offset, end) {
  const short = { count: 0, distance: 0 };
  const long = { count: 0, distance: 0 };
  let examined = 0;
  for (let prior = previous[offset]; prior >= 0 && examined < 64; prior = previous[prior]) {
    examined++;
    const distance = offset - prior;
    let limit = Math.min(36, end - offset);
    // A guest-selected PIT divisor must never affect a different instruction.
    if (prior < clockInstruction + 3) limit = Math.min(limit, clockInstruction + 1 - prior);
    if (limit < 3) continue;
    let count = 3;
    while (count < limit && image[prior + count] === image[offset + count]) count++;
    const shortCount = Math.min(count, 18);
    if (distance <= 256 && shortCount > short.count) {
      short.count = shortCount;
      short.distance = distance;
    }
    if (count > long.count) {
      long.count = count;
      long.distance = distance;
    }
  }
  return { short, long };
}

function emitLiteral(start, end) {
  const costs = new Int32Array(end - start + 1);
  const choices = new Array(end - start);
  let longRawEnd = end;
  // Minimize each suffix, including the headers needed around copies.
  for (let offset = end - 1; offset >= start; offset--) {
    let choice = { count: 1, distance: 0, short: false };
    let cost = 2 + costs[offset + 1 - start];
    for (let count = 2; count <= Math.min(64, end - offset); count++) {
      const candidate = count + 1 + costs[offset + count - start];
      if (candidate <= cost) {
        choice.count = count;
        cost = candidate;
      }
    }
    const firstLongEnd = offset + 65;
    if (firstLongEnd <= end) {
      // For a long literal, the cost differs by its end and the suffix after it.
      if (firstLongEnd + costs[firstLongEnd - start] < longRawEnd + costs[longRawEnd - start]) {
        longRawEnd = firstLongEnd;
      }
      const candidate = 3 + longRawEnd - offset + costs[longRawEnd - start];
      if (candidate <= cost) {
        choice.count = longRawEnd - offset;
        cost = candidate;
      }
    }
    if (offset + 3 <= end) {
      const { short, long } = outputMatches(offset, end);
      // Use the two-byte encoding whenever it covers the same length.
      for (const [match, minimum, bytes] of [[short, 3, 2], [long, Math.max(5, short.count + 1), 3]]) {
        for (let count = minimum; count <= match.count; count++) {
          const candidate = bytes + costs[offset + count - start];
          if (candidate < cost) {
            choice = { count, distance: match.distance, short: bytes === 2 };
            cost = candidate;
          }
        }
      }
    }
    costs[offset - start] = cost;
    choices[offset - start] = choice;
  }
  for (let offset = start; offset < end;) {
    const { count, distance, short } = choices[offset - start];
    if (!distance) emitRawLiteral(image.subarray(offset, offset + count));
    else emit(Buffer.from(short ? [0xf0 + count - 3, distance - 1] : [0xd0 + count - 5, ...word(distance)]));
    offset += count;
  }
}

let nextLabel = 0;
for (let at = 0; at < image.length;) {
  if (symbols.has(at)) {
    emit(Buffer.from([3]));
    nextLabel++;
  }
  const instruction = instructions.get(at);
  if (instruction) {
    const { size, op, target } = instruction;
    if (target !== undefined) {
      const branch = 0x80 + op - 0xe8;
      const label = symbols.get(target);
      const common = op === 0xe8 ? commonCallIndex.get(label) : undefined;
      const delta = label - nextLabel;
      if (common !== undefined) {
        emit(Buffer.from([common < 14 ? 0x82 + common : 0x0a + common - 14]));
        metrics.commonCalls++;
      } else if (delta >= -120 && delta < 120) {
        emit(Buffer.from([branch, 136 + delta]));
      } else {
        emit(Buffer.from([branch, label >> 8, label & 255]));
      }
      metrics.symbolicBranches++;
    } else {
      emit(Buffer.from([0xc8, image[at + 1], image[at + 2]]));
    }
    metrics.instructions++;
    at += size;
    continue;
  }
  let end = at + 1;
  while (end < image.length && !symbols.has(end) && !instructions.has(end) && image[end] === image[at]) end++;
  if (end - at >= 5) {
    emit(Buffer.from([2, ...word(end - at), image[at]]));
    metrics.fillBytes += end - at;
  } else {
    while (end < image.length && !symbols.has(end) && !instructions.has(end) &&
        !image.subarray(end, end + 5).equals(Buffer.alloc(5, image[end]))) end++;
    emitLiteral(at, end);
  }
  at = end;
}

emit(Buffer.from([0]));
const data = Buffer.concat(records);
const imageLimit = cfPartition ? bootMax * sectorBytes : 0xfa00;
if (symbols.size > 4096 || image.length >= imageLimit || data.length + headerBytes > 0xff00) {
  throw new Error(`Bootstrap limits exceeded (${symbols.size} labels, ${image.length} output, ${data.length} source)`);
}
if (metrics.symbolicBranches < 100 || metrics.instructions < 200) {
  throw new Error('Not enough instruction records were recovered from the NASM listing');
}
const header = Buffer.alloc(headerBytes);
Buffer.from('286BSD-NASK-v6\0').copy(header);
header.writeUInt16LE(data.length + header.length, 16);
header.writeUInt16LE(image.length, 18);
header.writeUInt16LE(symbols.size, 20);
header.writeUInt16LE(metrics.instructions, 22);
header.writeUInt16LE(metrics.symbolicBranches, 24);
header.writeUInt16LE(clockInstruction, 26);
for (const [index, id] of commonCalls.entries()) {
  header.writeUInt16LE(id, baseHeaderBytes + index * 2);
}
const packed = Buffer.concat([header, data]);
if (companion) {
  writeFileSync(output, packed, { flag: 'wx' });
} else {
  const root = cfPartition ? execFileSync(process.execPath, ['tools/rootfs.mjs', '--disk']) : null;
  const rootExtra = root && execFileSync(process.execPath, ['tools/rootfs.mjs', '--disk-extra']);
  const rootEnd = root ? rootLba + root.length / sectorBytes : rootSourceLba;
  const sourceEnd = spoolLba - (rootExtra ? rootExtra.length / sectorBytes : 0);
  if (rootEnd > bootstrapLba) {
    throw new Error('CF root data overlaps the bootstrap records');
  }
  const shell = shellPath ? readShellTemplate(shellPath) : null;
  const shellIncludes = [];
  if (shell?.atSource) shellIncludes.push(['shell-at-cf-split.inc', shell.atSource]);
  if (shell) shellIncludes.push(...shell.storeFiles, ...shell.overlayImports);
  if (serverShellPath) {
    const image = readFileSync(serverShellPath);
    const info = shellBinary(image);
    if (!shell?.atSource || info.values.get('shell_editor_extra_lba') !== netEditorLba) {
      throw new Error('Server source requires matching workstation and server shell templates');
    }
    shellIncludes.push(...serverSourceFiles(image, info));
    const store = shellStoreLayout(image, info);
    if (!store.tail.equals(shell.store.tail)) {
      throw new Error('The server and workstation use different worker runtimes');
    }
  }
  let partitionSectors = sourceDiskSectors;
  if (cfPartition) partitionSectors = shell ? splitVolumeSectors : sourceVolumeSectors;
  if (cfWide) partitionSectors = shell ? maxVolumeSectors : wideVolumeSectors;
  execFileSync(process.execPath, [new URL('mkswap.mjs', import.meta.url).pathname, output]);
  const fd = openSync(output, 'r+');
  try {
    let kernelEnd;
    if (root) {
      const sectors = Math.ceil(image.length / sectorBytes);
      if (!sectors || sectors > bootMax || bootLba + 1 + sectors > 768) {
        throw new Error('Invalid CF boot image extent');
      }
      const marker = image.indexOf(volumeMagic);
      const vtStart = marker + vtSwapGeometryOffset;
      if (marker >= 0 && image.subarray(vtStart, vtStart + vtSwapMagic.length).equals(vtSwapMagic)) {
        const countAt = vtStart + vtSwapMagic.length;
        const arenaSectors = image.readUInt16LE(countAt);
        const vtEnd = vtSwapLba + (terminalCount - 1) * arenaSectors;
        if (!arenaSectors || vtEnd > shellLba || bootLba + 1 + sectors > vtSwapLba ||
            shell?.overlays.some(({ lba, count }) => lba < vtEnd && lba + count > vtSwapLba)) {
          throw new Error('Invalid CF console swap extent');
        }
        const geometry = image.subarray(vtStart, countAt + 2);
        writeSync(fd, geometry, 0, geometry.length, vtSwapGeometryOffset);
      }
      const boot = Buffer.alloc((1 + sectors) * sectorBytes);
      bootMagic.copy(boot);
      image.copy(boot, sectorBytes);
      boot.writeUInt16LE(sectors, 16);
      boot.writeUInt16LE(checksumWords(boot.subarray(sectorBytes)), 18);
      writeSync(fd, boot, 0, boot.length, bootLba * sectorBytes);
      if (shell) {
        if (shell.sourceBootGap) kernelEnd = bootLba + 1 + sectors;
        if (shell.netStore) {
          const { catalogPadded, padded } = shell.netStore;
          writeSync(fd, catalogPadded, 0, catalogPadded.length, netCatalogLba * sectorBytes);
          writeSync(fd, padded, 0, padded.length, netRuntimeLba * sectorBytes);
        }
        writeSync(fd, shell.template, 0, shell.template.length, shellLba * sectorBytes);
        for (const { lba, padded } of shell.overlays) {
          writeSync(fd, padded, 0, padded.length, lba * sectorBytes);
        }
      }
      writeSync(fd, root, 0, root.length, rootLba * sectorBytes);
      if (rootExtra.length) writeSync(fd, rootExtra, 0, rootExtra.length, sourceEnd * sectorBytes);
    }
    const bootstrapEnd = bootstrapLba + Math.ceil(packed.length / sectorBytes);
    if (bootstrapEnd > sourceExtraLba) {
      throw new Error('Bootstrap records overlap the extended source data area');
    }
    const sourceExtraLimit = (shell?.overlays ?? []).reduce((limit, { lba }) =>
      lba >= sourceExtraLba ? Math.min(lba, limit) : limit, sourceLba);
    const sourceMainLimit = (shell?.overlays ?? []).reduce((limit, { lba }) =>
      lba >= sourceLba ? Math.min(lba, limit) : limit, sourceEnd);
    writeSync(fd, packed, 0, packed.length, bootstrapLba * sectorBytes);
    writeSourceTree(fd, {
      afterRoot: Math.max(rootSourceLba, rootEnd),
      extraStart: root ? bootstrapEnd : sourceExtraLba,
      extraLimit: sourceExtraLimit,
      embeddedShell: Boolean(root && !shell),
      kernelEnd,
      shellIncludes,
      network: Boolean(shell?.netStore),
      mainLimit: sourceMainLimit,
      tailLimit: partitionSectors,
    });
    ftruncateSync(fd, partitionSectors * sectorBytes);
    if (root) {
      const directory = Buffer.alloc(sectorBytes);
      const magic = cfWide ? spoolWideMagic : cfDirectories ? spoolDirectoryMagic : spoolMagic;
      magic.copy(directory);
      directory.writeUInt16LE(1, generationOffset);
      directory.writeUInt16LE(checksumWords(directory), checksumOffset);
      const groups = cfWide ? wideGroupCount : groupCount;
      for (let group = 0; group < groups; group++) {
        writeSync(fd, directory, 0, directory.length, (spoolLba + group * groupSectors) * sectorBytes);
      }
    }
  } finally {
    closeSync(fd);
  }
}
console.log(`Bootstrap source: ${symbols.size} labels, ${metrics.instructions} instructions, ${metrics.symbolicBranches} symbolic branches (${metrics.commonCalls} common calls), ${packed.length} bytes`);

function readShellTemplate(path) {
  const image = readFileSync(path);
  const info = shellBinary(image);
  const { bytes, sectors, overlays, values, imports } = info;
  const template = Buffer.alloc((1 + sectors) * sectorBytes);
  shellMagic.copy(template);
  template.writeUInt16LE(bytes, 16);
  image.copy(template, sectorBytes, 0, bytes);
  template.writeUInt16LE(checksumWords(template.subarray(sectorBytes)), 18);
  for (const [index, overlay] of overlays.entries()) {
    template.writeUInt16LE(overlay.count, 20 + 2 * index);
  }
  const server = values.get('shell_editor_extra_lba') === netEditorLba;
  const netStore = server ? networkStore(image, info) : null;
  const store = values.has('shell_as_storage_overlay_disk') ? shellStoreLayout(image, info) : null;
  const atSource = store && !server ? Buffer.from(shellSource(image, info)) : null;
  const storeFiles = store ? shellStoreFiles(store, info) : [];
  if (overlays.length) {
    shellLayoutMagic.copy(template, shellLayoutOffset);
    const layout = shellLayoutOffset + shellLayoutMagic.length;
    for (const [index, overlay] of overlays.entries()) {
      template.writeUInt16LE(overlay.lba, layout + 2 * index);
    }
  }
  const overlayImports = server ? serverSourceFiles(image, info) :
    shellImportFiles(imports, atSource ? [...shellOverlays, 'as-storage', 'admin'] : ['admin-net']);
  return { template, overlays, atSource, overlayImports, store, storeFiles, netStore, sourceBootGap: values.get('source_boot_gap') === 1 };
}

function serverSourceFiles(image, info) {
  const netSource = shellSource(image, info, {
    diskNetStore: true, residentRelinks: residentKernelRelinks,
  });
  const relinks = residentRelinks(info);
  const symbols = [...new Set(relinks.values())].sort();
  const records = residentKernelRelinks.map(name => `    db "kernel_${name}",0\n    dw ${name}`);
  records.push('    db "kernel_image_bytes",0', '    dw resident_image_end-$$');
  records.push(...symbols.map(name => `    db "resident_${name}",0\n    dw ${name}`), '');
  return [
    ['shell-cf-split.inc', Buffer.from(netSource)],
    ...shellImportFiles(info.imports, ['admin-net'], '', relinks),
    ...shellImportFiles(info.imports, [...shellOverlays, 'as-storage'], 'net/', relinks),
    ['net/resident-exports.inc', Buffer.from(records.join('\n'))],
    ...netAdminLayout(info),
  ];
}

function shellStoreFiles({ catalog, clock }, { values, imports }) {
  const abi = [
    ['worker_image_end-worker_image', values.get('worker_image_bytes')],
    ['worker_extensions_end-worker_extensions', values.get('worker_extensions_bytes')],
    ['lib_archive_end-lib_archive', values.get('lib_archive_bytes')],
    ['spin_image-worker_image', values.get('spin_entry')],
    ['sleep_image-worker_image', values.get('sleep_entry')],
    ['run_image-worker_image', values.get('run_entry')],
    ['worker_input-worker_image', values.get('worker_input')],
    ['worker_input_size-worker_image', values.get('worker_input_size')],
    ['worker_input_next-worker_image', values.get('worker_input_next')],
    ['worker_environment-worker_image', values.get('worker_environment')],
    ['lib_getchar_dispatch-worker_extensions', values.get('worker_getchar_dispatch_offset')],
  ];
  const worker = imports.get('compiler_worker_image');
  for (const [name, offset] of imports) {
    if (compilerRuntimeImport.test(name)) {
      abi.push([name.slice('compiler_'.length) + '-worker_image', offset - worker]);
    }
  }
  if (!Number.isInteger(worker) || abi.some(([, value]) => !Number.isInteger(value))) {
    throw new Error('Missing workstation runtime offsets');
  }
  const layout = [
    `%define STORE_CATALOG_BYTES ${catalog.length}`,
    `%define STORE_CLOCK_BYTES ${clock.length}`,
    '%macro check_runtime_abi 0',
    ...abi.map(([expression, value]) => `    check_runtime_offset ${expression}, ${value}`),
    '%endmacro', '',
  ];
  return [
    ['store-static.bin', Buffer.concat([catalog, clock])],
    ['store-layout.inc', Buffer.from(layout.join('\n'))],
  ];
}

function netAdminLayout({ overlays, values, imports }) {
  const base = values.get('shell_overlay_base');
  const overlay = overlays.find(({ label }) => label === 'shell_admin_overlay');
  const entries = [...imports].filter(([name]) => name.startsWith('admin-entry_'));
  if (!Number.isInteger(base) || !overlay || !entries.length) {
    throw new Error('Missing server administration overlay layout');
  }
  const limit = base + overlay.count * sectorBytes;
  const lines = entries.map(([name, address]) => {
    if (address < base || address >= limit) throw new Error('Invalid server administration entry: ' + name);
    return `${name.slice('admin-entry_'.length)} equ ${(address << 16) >> 16}\n`;
  });
  return [
    ['admin-net-entries.inc', Buffer.from(lines.join(''))],
    ['admin-net-sector.inc', Buffer.from(`%define NET_ADMIN_BYTES ${overlay.count * sectorBytes}\n`)],
  ];
}

function residentRelinks(info) {
  const relinks = new Map();
  for (const [label, value] of info.imports) {
    // The editor's comparison buffer size is a constant, even when its
    // numeric value falls within the resident image's address range.
    if (label === 'editor_root_buffer_bytes') continue;
    const split = label.indexOf('_');
    const group = label.slice(0, split);
    const name = label.slice(split + 1);
    const compilerName = 'compiler_' + name;
    // Runtime addresses can wrap into the resident range in the word exports.
    if (compilerRuntimeImport.test(compilerName) && info.imports.get(compilerName) === value) continue;
    // Constants, workspaces and fixed overlay entry points use their installed addresses.
    if (value < info.bytes && serverOverlayRelinks.includes(group) && /^[a-z_]/.test(name)) {
      relinks.set(label, name);
    }
  }
  return relinks;
}

function shellImportFiles(imports, overlays, directory = '', relinks = new Map()) {
  const overlayImports = [];
  for (const overlay of overlays) {
    const prefix = overlay + '_';
    const lines = [];
    const fixed = [];
    const relocated = [];
    for (const [label, value] of imports) {
      const seed = overlay === 'resident' && label.startsWith('resident-layout_');
      if (!seed && !label.startsWith(prefix)) continue;
      const name = label.slice(seed ? 'resident-layout_'.length : prefix.length);
      // Keep constant operands eligible for short encodings in as -O.
      if (relinks.has(label)) {
        fixed.push(`${name} equ ${value}\n`);
        relocated.push(`${name} equ resident_${name}\n`);
      } else {
        lines.push(/^[A-Z_0-9]+$/.test(name) ? `%define ${name} ${value}\n` : `${name} equ ${value}\n`);
      }
    }
    if (relocated.length) lines.push('%ifdef RELOCATE_RESIDENT\n', ...relocated, '%else\n', ...fixed, '%endif\n');
    if (!lines.length) continue;
    overlayImports.push([`${directory}shell-${overlay}-imports.inc`, Buffer.from(lines.join(''))]);
    if (overlay === 'resident') {
      const rootSource = execFileSync(process.execPath, ['tools/rootfs.mjs', directory ? '--resident-net' : '--resident']);
      overlayImports.push([`${directory}rootfs-resident.inc`, rootSource]);
    }
  }
  return overlayImports;
}

function writeSourceTree(fd, {
  forDos = false, compact = false, afterRoot = rootSourceLba, extraStart = sourceExtraLba,
  extraLimit = sourceLba, embeddedShell = false, kernelEnd, shellIncludes = [],
  mainLimit = spoolLba, tailLimit = volumeSectors, network = false,
} = {}) {
  const records = [];
  const man = '/usr/share/man/man1';
  const portBin = process.env.BSD286_PORT_BIN_DIR;
  const execShell = process.env.BSD286_EXEC_SHELL;
  const subcDir = process.env.BSD286_SUBC_DIR;
  function file(local, guest) {
    const bytes = readFileSync(local);
    const preserveBytes = guest.startsWith('/usr/src/sys/kern/') || guest.startsWith('/usr/src/examples/') ||
      guest.startsWith('/usr/src/ports/subc/') ||
      (guest.startsWith('/usr/src/') && guest.endsWith('.md')) ||
      (guest.startsWith('/usr/src/ports/') && /(?:\.c|\/Makefile(?:\.cf)?)$/.test(guest));
    const content = preserveBytes ? bytes :
      Buffer.from(bytes.toString('utf8').replace(/\r?\n/g, '\r\n'));
    records.push({ path: guest, kind: 10, content });
  }
  function tree(local, guest, includes = () => true) {
    records.push({ path: guest, kind: 1 });
    for (const entry of readdirSync(local, { withFileTypes: true })) {
      const localPath = join(local, entry.name);
      const guestPath = guest + '/' + entry.name;
      if (!includes(guestPath)) continue;
      if (entry.isDirectory()) tree(localPath, guestPath, includes);
      else if (entry.isFile() && !entry.name.startsWith('.')) file(localPath, guestPath);
    }
  }

  const cfPorts = new Set(['/usr/src/ports/dhrystone', '/usr/src/ports/extra', '/usr/src/ports/games',
    '/usr/src/ports/mininasm', '/usr/src/ports/cal.c',
    '/usr/src/ports/jot.c',
    '/usr/src/ports/hello.s', '/usr/src/ports/bootdemo.s', '/usr/src/ports/pmboot.s', '/usr/src/ports/pmcheck.s',
    '/usr/src/ports/pmdos.s', '/usr/src/ports/cfinstall.s',
    '/usr/src/ports/spoolget.s', '/usr/src/ports/spool-pack.inc', '/usr/src/ports/286BOOT.BAT',
    '/usr/src/ports/spool-update.inc', '/usr/src/ports/crontab.sh', '/usr/src/ports/egrep.sh', '/usr/src/ports/fgrep.sh',
    '/usr/src/ports/locate.updatedb.sh', '/usr/src/ports/mkdep.sh', '/usr/src/ports/pico.sh',
    '/usr/src/ports/rgrep.sh', '/usr/src/ports/shar.sh',
    '/usr/src/ports/Makefile.cf', '/usr/src/ports/install-cf.sh',
    '/usr/src/ports/install-server.sh', '/usr/src/ports/install-workstation.sh']);
  const hostPorts = new Set(['/usr/src/ports/ash', '/usr/src/ports/bc', '/usr/src/ports/cat', '/usr/src/ports/comm',
    '/usr/src/ports/dc', '/usr/src/ports/ee', '/usr/src/ports/env', '/usr/src/ports/fscommands', '/usr/src/ports/grep', '/usr/src/ports/gunzip', '/usr/src/ports/head',
    '/usr/src/ports/indent',
    '/usr/src/ports/logger', '/usr/src/ports/ls', '/usr/src/ports/lua10', '/usr/src/ports/m4', '/usr/src/ports/pathchk', '/usr/src/ports/pathname',
    '/usr/src/ports/pr', '/usr/src/ports/regex', '/usr/src/ports/sed', '/usr/src/ports/sort', '/usr/src/ports/subc',
    '/usr/src/ports/uname', '/usr/src/ports/uniq', '/usr/src/ports/units', '/usr/src/ports/wc',
    '/usr/src/ports/wump', '/usr/src/ports/yacc',
    '/usr/src/ports/ia16-number.patch']);
  if (embeddedShell && !cfWide) {
    hostPorts.add('/usr/src/ports/games/zrun-ia16.c');
    hostPorts.add('/usr/src/ports/extra/gzip.c');
    hostPorts.add('/usr/src/ports/extra/gunzip.c');
    hostPorts.add('/usr/src/ports/extra/httpd.c');
    hostPorts.add('/usr/src/ports/extra/httpfiles.c');
    hostPorts.add('/usr/src/ports/extra/inflate.inc');
    hostPorts.add('/usr/src/ports/extra/life.c');
    hostPorts.add('/usr/src/ports/extra/unzip.c');
  }
  tree('ports', '/usr/src/ports', (path) => !hostPorts.has(path) && (!forDos || !cfPorts.has(path)));
  if (forDos) {
    const vendor = '/usr/src/freebsd-2.2.8';
    records.push({ path: vendor, kind: 1 }, { path: vendor + '/usr.bin', kind: 1 });
    for (const name of ['true', 'false', 'yes']) {
      tree('vendor/freebsd-2.2.8/usr.bin/' + name, vendor + '/usr.bin/' + name);
    }
    const file2c = '/usr.bin/file2c';
    records.push({ path: vendor + file2c, kind: 1 });
    file('vendor/freebsd-2.2.8' + file2c + '/file2c.c', vendor + file2c + '/file2c.c');
    if (compact) {
      records.push({ path: man, kind: 1 });
      for (const name of ['echo', 'ed', 'ls', 'uniq', 'yes']) file('manuals/' + name + '.1', man + '/' + name + '.1');
    } else {
      const diskOnlyManuals = new Set([man + '/cf', man + '/printf.1', man + '/wall.1']);
      tree('manuals', man, (path) => !diskOnlyManuals.has(path));
      records.push({ path: vendor + '/bin', kind: 1 });
      for (const name of ['cat', 'echo', 'sync']) {
        tree('vendor/freebsd-2.2.8/bin/' + name, vendor + '/bin/' + name);
      }
      for (const name of ['colrm', 'expand', 'fold']) {
        const directory = '/usr.bin/' + name;
        records.push({ path: vendor + directory, kind: 1 });
        file('vendor/freebsd-2.2.8' + directory + '/' + name + '.c', vendor + directory + '/' + name + '.c');
      }
    }
  } else {
    file('README.md', '/usr/src/README.md');
    const archiveDocs = new Set(['at-demo.md', 'at-native-rebuild.md', 'backlog.md',
      'ia16.md', 'ibm-at-transcript.txt', 'verification.md']);
    tree('docs', '/usr/src/docs', path => {
      if (!cfWide) return path === '/usr/src/docs/command-tour.md' ||
        path === '/usr/src/docs/boot-reference.md';
      // Keep native build instructions on the image and host notes in the source archive.
      return !portBin || !archiveDocs.has(basename(path));
    });
    tree('src', '/usr/src/sys/kern', path => path !== '/usr/src/sys/kern/BSDmakefile.server');
    if (shellIncludes.length && !embeddedShell) {
      // Native cc reads numeric macros before the program's declarations.
      const errno = readFileSync('rootfs/usr/include/errno.h', 'ascii');
      const unistd = readFileSync('rootfs/usr/include/unistd.h', 'ascii');
      const defines = (errno + '\n' + unistd).match(/^#define (?:ECHILD|EAGAIN|EINVAL|EMFILE|EIO|STDIN_FILENO|STDOUT_FILENO) \d+$/gm);
      if (defines?.length !== 7) throw new Error('Missing native process constants');
      const source = readFileSync('tools/ia16-process.c', 'ascii');
      const content = Buffer.from(`#define NATIVE_FD_COUNT ${workerDescriptors}\n${defines.join('\n')}\n${source}`);
      records.push({ path: '/usr/src/lib', kind: 1 }, { path: '/usr/src/lib/libc', kind: 1 },
        { path: '/usr/src/lib/libc/process.c', kind: 10, content });
    }
    if (shellIncludes.length) tree('examples', '/usr/src/examples');
    if (shellIncludes.some(([name]) => name.startsWith('net/'))) {
      records.push({ path: '/usr/src/sys/kern/net', kind: 1 });
      file('src/BSDmakefile.server', '/usr/src/BSDmakefile');
    }
    for (const [name, content] of shellIncludes) {
      records.push({
        path: '/usr/src/sys/kern/' + name, kind: 10, content,
      });
    }
    if (cfWide) {
      // The release archive carries the host Node.js tools.
      tree('tools', '/usr/src/tools', (path) => !path.endsWith('.mjs'));
    }
    tree('manuals', man, path => path !== man + '/cf' && !sourceBackedRootFiles.includes(path));
    if (cfPartition) {
      for (const entry of readdirSync('manuals/cf', { withFileTypes: true })) {
        const section = entry.name.match(/\.([1-9])$/)?.[1];
        if (entry.isFile() && section) {
          file('manuals/cf/' + entry.name, '/usr/share/man/man' + section + '/' + entry.name);
        }
      }
    }
    for (const path of sourceBackedRootFiles) {
      records.push({ path, kind: 10, content: readFileSync('rootfs' + path) });
    }
    const hostSources = new Set(['/usr/src/freebsd-2.2.8/games/wump', '/usr/src/freebsd-2.2.8/gnu',
      '/usr/src/freebsd-2.2.8/lib/libc/regex',
      '/usr/src/freebsd-2.2.8/usr.bin/comm',
      '/usr/src/freebsd-2.2.8/usr.bin/ee',
      '/usr/src/freebsd-2.2.8/usr.bin/env', '/usr/src/freebsd-2.2.8/usr.bin/indent',
      '/usr/src/freebsd-2.2.8/usr.bin/locate', '/usr/src/freebsd-2.2.8/usr.bin/logger', '/usr/src/freebsd-2.2.8/usr.bin/pr',
      '/usr/src/freebsd-2.2.8/usr.bin/m4', '/usr/src/freebsd-2.2.8/usr.bin/sed', '/usr/src/freebsd-2.2.8/usr.bin/shar',
      '/usr/src/freebsd-2.2.8/usr.bin/units', '/usr/src/freebsd-2.2.8/usr.bin/yacc']);
    if (!cfWide) {
      hostSources.add('/usr/src/freebsd-2.2.8/usr.bin/head');
      hostSources.add('/usr/src/freebsd-2.2.8/usr.bin/wc');
    }
    tree('vendor/freebsd-2.2.8', '/usr/src/freebsd-2.2.8', (path) => !hostSources.has(path));
  }
  if (cfPartition && !forDos && execShell) {
    if (embeddedShell) throw new Error('An executable shell requires a split CF image');
    const content = readFileSync(execShell);
    if (content.length < 8 || content.readUInt16LE(0) !== 0x286c) {
      throw new Error('Invalid 286BSD shell executable: ' + execShell);
    }
    records.push({ path: '/bin/sh', kind: 7, content });
    file('ports/ash/ash.1', man + '/ash.1');
  }
  if (subcDir) {
    if (!cfWide || !network || forDos) throw new Error('SubC needs a wide CF server image');
    const source = '/usr/src/ports/subc';
    tree(join(subcDir, 'src'), source);
    for (const name of ['SubCmakefile', 'link-subc.s', 'subc-286.inc', 'subc-split.inc']) {
      file(join(subcDir, name), source + '/' + name);
    }
    file('ports/subc/example.c', source + '/sample.c');
    file('ports/subc/getopt.c', source + '/getopt.c');
    file('vendor/subc-20220127/CC0', source + '/CC0');
    tree(join(subcDir, 'include'), source + '/include');
    records.push({ path: '/usr/bin/subc', kind: 7, content: readFileSync(join(subcDir, 'subc')) });
    records.push({ path: '/usr/bin/subcc', kind: 7, content: readFileSync('ports/subc/subcc.sh') });
    file('ports/subc/subcc.1', man + '/subcc.1');
  }
  if (cfPartition && !forDos && (portBin || subcDir)) records.push({ path: '/usr/bin', kind: 1 });
  if (cfPartition && !forDos && portBin) {
    records.push({ path: '/usr/share/games/midnight.z3', kind: 10, content: makeZStory() });
    for (const entry of readdirSync(portBin, { withFileTypes: true })) {
      if (!entry.isFile() || !/^[A-Za-z0-9][\w.+-]*$/.test(entry.name)) {
        throw new Error('Invalid packaged program: ' + entry.name);
      }
      const content = readFileSync(join(portBin, entry.name));
      const native = content.length >= 8 && content.readUInt16LE(0) === 0x286c;
      const shell = /^#![ \t]*\/bin\/sh[ \t]*\r?\n/.test(content.toString('latin1', 0, 64));
      if (!native && !shell) {
        throw new Error('Invalid 286BSD executable: ' + entry.name);
      }
      records.push({ path: '/usr/bin/' + entry.name, kind: 7, content });
      if (subcDir && native && entry.name === 'cc') {
        records.push({ path: '/lib/cpp', kind: 7, content });
      }
    }
    if (records.some(entry => entry.path === '/usr/bin/ee')) {
      file('ports/ee/ee.1', man + '/ee.1');
    }
    if (records.some(entry => entry.path === '/usr/bin/locate')) {
      const paths = execFileSync(process.execPath, ['tools/rootfs.mjs', network ? '--paths-net' : '--paths'],
        { encoding: 'utf8' }).trimEnd().split('\n');
      const path = '/var/db/locate.database';
      records.push({ path: '/var/db', kind: 1 });
      const content = locateDatabase([...paths, ...records.map(entry => entry.path), path]);
      records.push({ path, kind: 10, content });
    }
  }
  records.sort((a, b) => Buffer.compare(Buffer.from(a.path), Buffer.from(b.path)));
  const sectorBase = forDos ? sourceLba : 0;
  const sectorLimit = forDos ? sourceLba + (compact ? 127 : 254) : mainLimit;
  const recordSize = 64;
  const recordLimit = forDos ? 256 : sourceRecordLimit;
  if (records.length > recordLimit) {
    throw new Error(`Source volume needs ${records.length} records and can hold ${recordLimit}`);
  }
  const table = Buffer.alloc(Math.ceil(records.length * recordSize / 512) * 512);
  const header = Buffer.alloc(512);
  Buffer.from('286BSD-SRCFS-v2\0').copy(header);
  header.writeUInt16LE(records.length, 20);
  const first = sourceLba + 1 + table.length / sectorBytes;
  const regions = [{ next: first * sectorBytes, limit: sectorLimit * sectorBytes, flag: 0 }];
  if (!forDos) {
    const tail = spoolLba + (cfWide ? wideGroupCount : groupCount) * groupSectors;
    regions.push(
      { next: extraStart * sectorBytes, limit: extraLimit * sectorBytes, flag: 2 },
      { next: tail * sectorBytes, limit: tailLimit * sectorBytes, flag: 4 },
    );
    if (cfPartition) regions.push({ next: afterRoot * sectorBytes, limit: bootstrapLba * sectorBytes, flag: 16 });
    if (embeddedShell) regions.push({ next: shellLba * sectorBytes, limit: shellEnd * sectorBytes, flag: 32 });
    if (kernelEnd !== undefined) {
      regions.push({ next: kernelEnd * sectorBytes, limit: (bootLba + 1 + bootMax) * sectorBytes, flag: 64 });
    }
  }
  header.writeUInt16LE(first, 22);
  header[26] = 1; // The index is sorted by pathname bytes.

  const files = records.filter(entry => entry.content?.length);
  // The index order is independent of placement. Put large files first
  // so smaller ones can fill the remaining space at each extent's end.
  files.sort((a, b) => b.content.length - a.content.length);

  for (const [index, entry] of records.entries()) {
    const offset = index * recordSize;
    const name = Buffer.from(entry.path);
    if (name.length > 58) throw new Error('Source pathname exceeds the disk format: ' + entry.path);
    table[offset] = entry.kind;
    name.copy(table, offset + 1);
    entry.recordOffset = offset;
    entry.nameBytes = name.length;
  }

  for (const entry of files) {
    const offset = entry.recordOffset;
    const size = entry.content.length;
    if (size > 65535) {
      throw new Error(`Source file ${entry.path} is ${size} bytes and exceeds the 65535-byte record limit`);
    }
    let start;
    let free = 0;
    let largest = 0;
    for (const region of regions) {
      // A 58-byte pathname needs the last name byte for its terminator.
      const candidate = entry.nameBytes < 58 ? region.next :
        Math.ceil(region.next / sectorBytes) * sectorBytes;
      const available = region.limit - candidate;
      if (size > available) {
        free += Math.max(0, available);
        largest = Math.max(largest, available);
        continue;
      }
      start = candidate;
      region.next = start + size;
      header[26] |= region.flag;
      break;
    }
    if (start === undefined) {
      throw new Error(`Source volume has no space for ${entry.path} (${size} bytes, ${free} free, ${largest} contiguous)`);
    }
    const position = start % sectorBytes;
    const sector = Math.floor(start / sectorBytes);
    table[offset + 59] = position & 255;
    table.writeUInt16LE(size, offset + 60);
    table.writeUInt16LE(sector | ((position & 256) << 7), offset + 62);
    writeSync(fd, entry.content, 0, size, start - sectorBase * sectorBytes);
  }
  const end = Math.ceil(regions[0].next / sectorBytes);
  if (forDos) header.writeUInt16LE(end - sectorBase, 24);
  writeSync(fd, header, 0, header.length, (sourceLba - sectorBase) * 512);
  writeSync(fd, table, 0, table.length, (sourceLba + 1 - sectorBase) * 512);
  if (forDos) ftruncateSync(fd, (end - sectorBase) * sectorBytes);
  console.log('Source volume: ' + records.length + ' records at LBA ' + sourceLba);
}
