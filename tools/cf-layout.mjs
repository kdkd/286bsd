import { readFileSync } from 'node:fs';

const abi = ['abi.inc', 'cf-boot-defs.inc']
  .map(name => readFileSync(new URL('../src/' + name, import.meta.url), 'utf8')).join('\n');
function define(name) {
  const value = Number(abi.match(new RegExp(`^\\s*%define ${name}\\s+(0x[0-9a-f]+|\\d+)$`, 'm'))?.[1]);
  if (!value) throw new Error(`Missing numeric CF definition ${name}`);
  return value;
}

export const sectorBytes = 512;
export const workerDescriptors = define('VFS_FDS') + 3;
export const volumeMagic = Buffer.from('286BSD-SWAP-v1\0');
export const bootMagic = Buffer.from('286BSD-BOOT-v1\0');
export const bootLba = define('CF_BOOT_LBA');
export const bootMax = define('CF_BOOT_MAX');
export const bootFlags = define('CF_BOOT_FLAGS');
export const bootDosOnly = define('CF_BOOT_DOS_ONLY');
export const dosComMax = define('CF_DOS_COM_MAX');
export const updateSlotOffset = define('CF_SLOT_OFFSET');
export const updateVolumeSectors = define('CF_SLOT_VOLUME');
export const rootLba = define('CF_ROOT_LBA');
export const rootBankSectors = define('CF_ROOT_BANK_SECTORS');
export const rootSourceLba = define('CF_ROOT_SOURCE_LBA');
export const sourceLba = define('SRCFS_LBA');
export const sourceDiskSectors = define('SRCFS_DISK_SECTORS');
export const sourceRecordLimit = define('SRCFS_MAX');
export const sourceBackedRootFiles = ['/sbin/shutdown', '/usr/include/signal.h', '/usr/share/games/banner.font',
  '/usr/share/man/man1/awk.1', '/usr/share/man/man1/cron.1', '/usr/share/man/man1/fetch.1',
  '/usr/share/man/man1/jot.1', '/usr/share/man/man1/m4.1',
  '/usr/share/man/man2/kill.2', '/usr/share/man/man2/waitpid.2', '/usr/share/man/man8/ping.8',
  '/usr/share/man/man8/shutdown.8', '/usr/share/man/whatis',
  '/usr/share/mk/bsd.lib.mk', '/usr/share/mk/libarchive.sh'];
export const shellMagic = Buffer.from('286BSD-SHELL-v1\0');
export const shellLayoutOffset = 64;
export const shellLayoutMagic = Buffer.from('286BSD-LAYOUT-v1\0');
export const shellExtraLba = define('CF_SHELL_EXTRA_LBA');
export const netCatalogLba = define('CF_NET_CATALOG_LBA');
export const netRuntimeLba = define('CF_NET_RUNTIME_LBA');

export function shellStoreLayout(image, { values, payloads }) {
  const store = payloads.find(({ label }) => label === 'store_payload');
  const catalog = values.get('VFS_ROOT_BYTES') + values.get('VFS_CATALOG_BYTES');
  const clock = values.get('root_clock_source_bytes');
  const clockAt = catalog + values.get('worker_image_bytes') + values.get('worker_extensions_bytes');
  if (store?.type !== 3 || !(catalog > 0 && clock > 0) ||
      store.end - store.value !== clockAt + clock + values.get('lib_archive_bytes')) {
    throw new Error('Invalid CF store layout');
  }
  return {
    catalog: image.subarray(store.value, store.value + catalog),
    clock: image.subarray(store.value + clockAt, store.value + clockAt + clock),
    tail: image.subarray(store.value + catalog, store.end),
  };
}

export function networkStore(image, info) {
  const { catalog, tail } = shellStoreLayout(image, info);
  if (info.values.get('shell_editor_extra_lba') !== netEditorLba) throw new Error('Expected the server shell');
  function diskExtent(bytes, first, limit) {
    const sectors = Math.ceil(bytes.length / sectorBytes);
    const end = first + sectors;
    if (!sectors || first < bootLba + 1 + bootMax || end > limit ||
        info.overlays.some(({ lba, count }) => lba < end && lba + count > first)) {
      throw new Error('Invalid server store extent at LBA ' + first);
    }
    const padded = Buffer.alloc(sectors * sectorBytes);
    bytes.copy(padded);
    return padded;
  }
  return {
    catalogBytes: catalog.length,
    catalogPadded: diskExtent(catalog, netCatalogLba, netRuntimeLba),
    length: tail.length,
    padded: diskExtent(tail, netRuntimeLba, shellExtraLba),
  };
}
const languageLba = define('CF_SHELL_LANGUAGE_LBA');
const assemblerLba = define('CF_SHELL_AS_LBA');
const oldAssemblerLba = 1508;
const oldSourceLba = 1536;
const separateLanguageLimits = new Map([[1488, 1510], [1484, 1508], [1483, 1508], [1482, 1508],
  [languageLba, assemblerLba]]);
const preKernelAtLanguageLbas = [113, 114];
const languageWithFixedLibrary = [...separateLanguageLimits.keys(), ...preKernelAtLanguageLbas];
const relocatedLanguageLbas = [...languageWithFixedLibrary, 626, 627];
const oldShellAtExtraLba = 625;
const legacyAtAssemblerLba = 883;
const libraryLba = define('CF_SHELL_CC_LIBRARY_LBA');
export const shellBuildLba = define('CF_SHELL_BUILD_LBA');
export const shellBuildEnd = define('CF_SHELL_BUILD_END');
export const legacyShellBuildLba = 3824;
const oldFixedLibraryLba = 638;
const buildLimits = new Map([[632, oldFixedLibraryLba], [1472, 1484], [1473, languageLba],
  [legacyShellBuildLba, shellBuildEnd], [3823, shellBuildEnd], [shellBuildLba, shellBuildEnd]]);
export const netEditorLba = define('CF_SHELL_NET_EDIT_LBA');
export const atEditorLba = define('CF_SHELL_AT_EDIT_LBA');
const legacyNetAssemblerLba = 592;
const assemblerLimit = sourceLba;
export const storageLba = define('CF_AS_STORAGE_LBA');
export const pipelineLba = define('CF_SHELL_PIPELINE_LBA');
const storageOverlaySectors = Math.ceil(define('CF_AS_STORAGE_BYTES') / sectorBytes);
export const shellLba = define('CF_SHELL_LBA');
export const shellEnd = define('CF_SHELL_END');
const preBootAtLibraryLba = 126;
const libraryLimits = new Map([
  [oldFixedLibraryLba, shellLba],
  [libraryLba, shellEnd],
  [preBootAtLibraryLba, bootLba],
  [892, rootLba],
  [894, rootLba],
]);
export const vtSwapLba = define('CF_VT_SWAP_LBA');
export const vtSwapGeometryOffset = volumeMagic.length + 4;
export const vtSwapMagic = Buffer.from('VTv1');
export const terminalCount = define('TTY_COUNT');
export const logLbaA = define('CF_LOG_LBA_A');
export const logLbaB = define('CF_LOG_LBA_B');
export const logPayloadBytes = define('LOG_COUNT') * define('LOG_RECORD_BYTES');
export const moveLba = define('CF_MOVE_LBA');
export const filterLba = define('CF_SHELL_FILTER_LBA');
const pagerLba = define('CF_SHELL_PAGER_LBA');
const pagerEnd = define('CF_SHELL_PAGER_END');
export const filesOverlayLba = define('CF_SHELL_FILES_LBA');
const pagerLimits = new Map([[883, rootLba], [1440, 1457],
  [1439, 1457], [pagerLba, pagerEnd]]);
const filterPlacements = new Map([[1408, 1440], [1407, 1439], [filterLba, pagerLba]]);
const filesLimits = new Map([[113, bootLba], [1455, languageLba], [filesOverlayLba, shellBuildLba]]);
export const moveMagic = Buffer.from('286BSD-MOVE-v1\0');
export const moveChecksumOffset = 16;

export const spoolMagic = Buffer.from('286BSD-SPOOL-v4\0');
export const spoolDirectoryMagic = Buffer.from('286BSD-SPOOL-v5\0');
export const spoolWideMagic = Buffer.from('286BSD-SPOOL-v6\0');
export const spoolLba = define('CF_SPOOL_LBA');
export const minSpoolSectors = define('CF_SPOOL_MIN_SECTORS');
export const volumeSectors = define('CF_SPOOL_SECTORS');
export const legacySourceVolumeSectors = define('CF_SPOOL_LEGACY_SOURCE_SECTORS');
export const sourceVolumeSectors = define('CF_SPOOL_SOURCE_SECTORS');
export const splitVolumeSectors = define('CF_SPOOL_SPLIT_SECTORS');
export const wideVolumeSectors = define('CF_SPOOL_WIDE_SECTORS');
export const priorMaxVolumeSectors = define('CF_SPOOL_PRIOR_MAX_SECTORS');
export const maxVolumeSectors = define('CF_SPOOL_MAX_SECTORS');
export const groupCount = define('SPOOL_GROUPS');
export const wideGroupCount = define('SPOOL_WIDE_GROUPS');
export const groupFiles = define('SPOOL_GROUP_FILES');
export const recordBytes = define('SPOOL_RECORD');
export const extentSectors = define('SPOOL_EXTENT_SECTORS');
export const lengthOffset = define('SPOOL_LENGTH');
export const idOffset = define('SPOOL_ID');
export const maxFileBytes = define('SPOOL_MAX');
export const parentSlotOffset = define('SPOOL_PARENT_SLOT');
export const parentIdOffset = define('SPOOL_PARENT_ID');
export const directoryFlag = define('SPOOL_DIR');
export const parentSlotMask = define('SPOOL_SLOT_MASK');
export const generationOffset = 16;
export const checksumOffset = 18;
export const mtimeOffset = define('SPOOL_HEADER_MTIME');
export const groupSectors = 2 + groupFiles * extentSectors;

if ((groupFiles + 1) * recordBytes !== sectorBytes ||
    mtimeOffset + 4 * groupFiles > recordBytes ||
    moveLba < logLbaB + 1 + Math.ceil(logPayloadBytes / sectorBytes) ||
    moveLba + 3 > rootLba ||
    netEditorLba < bootLba + 1 + bootMax || netEditorLba >= shellExtraLba ||
    shellExtraLba < bootLba + 1 + bootMax || shellExtraLba >= shellLba ||
    languageLba < rootSourceLba || languageLba >= assemblerLba ||
    assemblerLba < rootSourceLba || assemblerLba >= assemblerLimit || assemblerLimit >= spoolLba ||
    libraryLba <= shellLba || libraryLba >= shellEnd ||
    atEditorLba < rootSourceLba || atEditorLba >= pipelineLba ||
    pipelineLba >= storageLba || storageLba + storageOverlaySectors > filterLba ||
    filterLba < rootSourceLba || filterLba >= pagerLba || pagerLba >= pagerEnd ||
    pagerEnd > languageLba || filesOverlayLba <= sourceLba || filesOverlayLba >= shellBuildLba || shellBuildLba >= shellBuildEnd ||
    shellBuildEnd > spoolLba - 2 * rootBankSectors ||
    maxFileBytes !== extentSectors * sectorBytes - 1 ||
    spoolLba + groupSectors > minSpoolSectors ||
    spoolLba + groupCount * groupSectors > volumeSectors ||
    legacySourceVolumeSectors <= volumeSectors || sourceVolumeSectors <= legacySourceVolumeSectors ||
    sourceVolumeSectors >= splitVolumeSectors || splitVolumeSectors >= wideVolumeSectors ||
    wideVolumeSectors >= priorMaxVolumeSectors || priorMaxVolumeSectors >= maxVolumeSectors ||
    maxVolumeSectors > 0x8000 ||
    maxVolumeSectors > updateSlotOffset || updateSlotOffset + shellBuildEnd > updateVolumeSectors ||
    updateVolumeSectors > 0x8000 ||
    spoolLba + wideGroupCount * groupSectors > wideVolumeSectors ||
    wideGroupCount * (groupFiles + 1) - 1 > parentSlotMask) {
  throw new Error('Invalid CF spool layout');
}

export function checksumWords(bytes) {
  let sum = 0;
  for (let offset = 0; offset < bytes.length; offset += 2) {
    sum = (((sum << 1) | (sum >>> 15)) + bytes.readUInt16LE(offset)) & 0xffff;
  }
  return sum;
}
export function shellBinary(image) {
  const wide = image.subarray(-4).toString('ascii') === 'S286';
  const offsetBytes = wide ? 4 : 2;
  const footer = image.length - (wide ? 8 : 2);
  if (footer < 2) throw new Error('Incomplete shell image');
  const readOffset = offset => image.readUIntLE(offset, offsetBytes);
  const exportsStart = readOffset(footer);
  if (exportsStart <= 0 || exportsStart + 2 >= footer) throw new Error('Invalid shell exports offset');
  const bytes = image.readUInt16LE(exportsStart);
  if (!bytes || bytes > exportsStart) throw new Error('Invalid shell image boundary');

  const values = new Map();
  const imports = new Map();
  const payloads = [];
  let cursor = exportsStart + 2;
  while (cursor < footer && image[cursor] !== 0) {
    const type = image[cursor++];
    if (type < 1 || type > 4) throw new Error('Unknown shell export type');
    const nameEnd = image.indexOf(0, cursor);
    const label = image.toString('ascii', cursor, nameEnd);
    cursor = nameEnd + 1;
    const labelPattern = type === 4 ? /^[A-Za-z_][A-Za-z0-9_.-]*$/ : /^[A-Za-z_][A-Za-z0-9_]*$/;
    const word = type === 1 || type === 4;
    if (nameEnd < 0 || !labelPattern.test(label) || cursor + (word ? 2 : 2 * offsetBytes) > footer) {
      throw new Error('Invalid shell export');
    }
    if (word) {
      const table = type === 4 ? imports : values;
      table.set(label, image.readUInt16LE(cursor));
      cursor += 2;
    } else {
      const value = readOffset(cursor);
      const end = readOffset(cursor + offsetBytes);
      cursor += 2 * offsetBytes;
      if (value >= end || end > exportsStart) throw new Error('Invalid shell data range: ' + label);
      payloads.push({ type, label, value, end });
    }
  }
  if (cursor + 1 !== footer || image[cursor] !== 0) throw new Error('Invalid shell export table length');

  const overlayBase = values.get('shell_overlay_base');
  const sectors = overlayBase === undefined ? Math.ceil(bytes / sectorBytes) : overlayBase / sectorBytes;
  let end = sectors * sectorBytes;
  let diskEnd = shellLba + 1 + sectors;
  const overlays = [];
  if (overlayBase !== undefined) {
    const window = values.get('shell_overlay_end') - overlayBase;
    if (!Number.isInteger(sectors) || overlayBase < bytes || !Number.isInteger(window) || window <= 0) {
      throw new Error('Invalid shell overlay window');
    }
    const labels = ['shell_cc_overlay', 'shell_editor_overlay'];
    if (values.has('shell_filter_overlay_disk') || values.has('shell_filter_overlay_size')) {
      labels.push('shell_filter_overlay');
    }
    if (values.has('shell_admin_overlay_disk') || values.has('shell_admin_overlay_size')) {
      labels.push('shell_admin_overlay');
    }
    if (values.has('shell_assembler_overlay_disk') || values.has('shell_assembler_overlay_size')) {
      labels.push('shell_assembler_overlay');
    }
    if (values.has('shell_language_overlay_disk') || values.has('shell_language_overlay_size')) {
      labels.push('shell_language_overlay');
    }
    if (values.has('shell_cc_library_overlay_disk') || values.has('shell_cc_library_overlay_size')) {
      labels.push('shell_cc_library_overlay');
    }
    const build = values.get('shell_build_lba');
    if (build !== undefined || values.has('shell_build_overlay_disk') || values.has('shell_build_overlay_size')) {
      if (!buildLimits.has(build)) throw new Error('Invalid make overlay location');
      labels.push('shell_build_overlay');
    }
    const extra = values.get('shell_extra_lba');
    const assemblerExtra = values.get('shell_assembler_extra_lba');
    const languageLimit = extra === languageLba && assemblerExtra === oldAssemblerLba
      ? oldAssemblerLba : separateLanguageLimits.get(extra);
    const separateAssembler = languageLimit !== undefined && assemblerExtra === languageLimit;
    const pager = values.get('shell_pager_lba');
    if (pager !== undefined || values.has('shell_pager_overlay_disk') || values.has('shell_pager_overlay_size')) {
      if (!pagerLimits.has(pager) || !separateAssembler) {
        throw new Error('Invalid pager overlay location');
      }
      labels.push('shell_pager_overlay');
    }
    const filters = values.get('shell_filter_lba');
    if (filters !== undefined && (pager === undefined || filterPlacements.get(filters) !== pager ||
        !labels.includes('shell_filter_overlay'))) {
      throw new Error('Invalid filter overlay location');
    }
    const files = values.get('shell_files_lba');
    if (files !== undefined || values.has('shell_files_overlay_disk') || values.has('shell_files_overlay_size')) {
      if (!filesLimits.has(files) || pager === undefined) {
        throw new Error('Invalid file command overlay location');
      }
      labels.push('shell_files_overlay');
    }
    if (values.has('shell_as_storage_overlay_disk') || values.has('shell_as_storage_overlay_size')) {
      labels.push('shell_as_storage_overlay');
    }
    if (values.has('shell_pipeline_overlay_disk') || values.has('shell_pipeline_overlay_size')) {
      labels.push('shell_pipeline_overlay');
    }
    if (extra !== undefined && (![shellExtraLba, ...relocatedLanguageLbas, oldShellAtExtraLba].includes(extra) ||
        !labels.includes('shell_language_overlay'))) {
      throw new Error('Invalid shell language extent');
    }
    const editorExtra = values.get('shell_editor_extra_lba');
    if (editorExtra === atEditorLba && !separateAssembler) {
      throw new Error('Invalid workstation editor extent');
    }
    if (editorExtra !== undefined && editorExtra !== atEditorLba && (editorExtra !== netEditorLba ||
        (extra !== shellExtraLba && !separateAssembler))) {
      throw new Error('Invalid server editor extent');
    }
    const libraryExtra = values.get('shell_cc_library_extra_lba');
    const storageExtra = values.get('shell_as_storage_lba');
    if (storageExtra !== undefined && storageExtra !== storageLba) {
      throw new Error('Invalid assembler storage overlay location');
    }
    if (languageWithFixedLibrary.includes(extra) !==
        (libraryExtra === libraryLba || libraryExtra === oldFixedLibraryLba)) {
      throw new Error('Shell language and compiler library placements do not match');
    }
    if (libraryExtra !== undefined && (!libraryLimits.has(libraryExtra) ||
        !relocatedLanguageLbas.includes(extra) ||
        !labels.includes('shell_cc_library_overlay'))) {
      throw new Error('Invalid compiler library extent');
    }
    const legacyAssemblerStart = libraryExtra === undefined ? legacyNetAssemblerLba : legacyAtAssemblerLba;
    const currentAssembler = extra === languageLba && assemblerExtra === assemblerLba;
    const assemblerEnd = separateAssembler ? (currentAssembler ? assemblerLimit : oldSourceLba) :
      libraryExtra === undefined ? shellExtraLba : libraryExtra >= legacyAtAssemblerLba ? libraryExtra : rootLba;
    const assemblerLayout = libraryExtra === undefined ? [shellExtraLba] : relocatedLanguageLbas;
    if ((assemblerExtra !== undefined || libraryExtra !== undefined) &&
        ((!separateAssembler && (languageLimit !== undefined || assemblerExtra !== legacyAssemblerStart)) ||
          !assemblerLayout.includes(extra) || !labels.includes('shell_assembler_overlay'))) {
      throw new Error('Invalid relocated assembler extent');
    }
    let extraEnd = extra;
    for (const label of labels) {
      const offset = values.get(label + '_disk');
      const size = values.get(label + '_size');
      if (offset !== (end & 0xffff) || !size || size > window || end + size > exportsStart) {
        throw new Error('Invalid overlay data range: ' + label);
      }
      const imageSectors = Math.ceil(size / sectorBytes);
      let count = imageSectors;
      // Keep one sector for native edits in the fixed language extent.
      // The packers use the recorded count to validate and checksum it.
      if (label === 'shell_language_overlay' && extra === languageLba &&
          count < languageLimit - extra) count++;
      const padded = Buffer.alloc(count * sectorBytes);
      image.copy(padded, 0, end, end + size);
      const relocated = extraEnd !== undefined &&
        (label === 'shell_language_overlay' || label === 'shell_cc_library_overlay');
      const assembler = label === 'shell_assembler_overlay' && assemblerExtra !== undefined;
      let lba = diskEnd;
      if (label === 'shell_editor_overlay' && editorExtra !== undefined) {
        lba = editorExtra;
        const editorEnd = lba === atEditorLba ? pipelineLba :
          separateAssembler ? shellExtraLba : legacyNetAssemblerLba;
        if (lba + count > editorEnd) throw new Error('Invalid shell editor extent');
      } else if (label === 'shell_filter_overlay' && filters !== undefined) {
        lba = filters;
        if (lba + count > pager) throw new Error('Invalid filter overlay extent');
      } else if (assembler) {
        lba = assemblerExtra;
        if (lba + count > assemblerEnd) throw new Error('Invalid relocated assembler extent');
      } else if (label === 'shell_cc_library_overlay' && libraryExtra !== undefined) {
        lba = libraryExtra;
        if (lba + count > libraryLimits.get(lba) || (lba === libraryLba && lba < diskEnd)) {
          throw new Error('Invalid compiler library extent');
        }
      } else if (label === 'shell_build_overlay') {
        lba = build;
        const limit = separateAssembler && lba < sourceLba ? extra : buildLimits.get(lba);
        if ((!separateAssembler && extraEnd > lba) || lba + count > limit) {
          throw new Error('Invalid make overlay extent');
        }
      } else if (label === 'shell_pager_overlay') {
        lba = pager;
        if (lba + count > pagerLimits.get(lba)) throw new Error('Invalid pager overlay extent');
      } else if (label === 'shell_files_overlay') {
        lba = files;
        const limit = lba === 1455 ? Math.min(build, extra) : filesLimits.get(lba);
        if (lba + count > limit) throw new Error('Invalid file command overlay extent');
      } else if (label === 'shell_as_storage_overlay') {
        if (count > storageOverlaySectors) throw new Error('Invalid assembler storage overlay extent');
        if (storageExtra === undefined) diskEnd += count;
        else lba = storageExtra;
      } else if (label === 'shell_pipeline_overlay') {
        lba = pipelineLba;
        if (lba + count > storageLba) throw new Error('Invalid pipeline overlay extent');
      } else if (relocated) {
        lba = extraEnd;
        extraEnd += count;
        const limit = languageLimit ?? (preKernelAtLanguageLbas.includes(extra) ? bootLba : shellLba);
        if (extraEnd > limit) throw new Error('Invalid extra shell extent');
      } else {
        diskEnd += count;
      }
      const collision = overlays.find((overlay) => lba < overlay.lba + overlay.count && overlay.lba < lba + count);
      if (collision) throw new Error(label + ' overlaps ' + collision.label + ' on CF');
      overlays.push({ label, lba, count, padded });
      end += imageSectors * sectorBytes;
    }
  }
  if (diskEnd > shellEnd) throw new Error('Invalid CF shell template extent');
  return { bytes, sectors, values, imports, payloads, overlays };
}
