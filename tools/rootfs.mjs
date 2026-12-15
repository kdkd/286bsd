import { readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { createHash } from 'node:crypto';
import { checksumWords, rootBankSectors, sectorBytes, sourceBackedRootFiles } from './cf-layout.mjs';
import { writeGeneratedFile } from './generated-file.mjs';

const directories = new Set([
  '/', '/bin', '/sbin', '/usr', '/usr/bin', '/usr/sbin', '/usr/lib',
  '/usr/include', '/usr/share', '/lib', '/dev', '/etc', '/mnt', '/var', '/var/log',
  '/root', '/usr/obj', '/usr/src/sys/kern', '/usr/src/freebsd-2.2.8', '/usr/src/tools', '/home', '/home/guest', '/home/games', '/home/operator', '/tmp',
]);
const nodes = [];
const commands = [];
// Type 4 uses the command table's packed pathname flag.
const systemKinds = ['FS_KERNEL', 'FS_DIR', 'FS_DEVICE', 'FS_SYSLOG',
  'FS_COMMAND', 'FS_BOOTSTRAP', 'FS_ROOT_TEXT', 'FS_BINARY'];
const manualSuffixes = "12368";
const manualPrefix = '/usr/share/man/man0/';
const systemPrefixes = [
  ...Array.from(manualSuffixes, section => `/usr/share/man/man${section}/`),
  '/usr/share/', '/usr/src/usr.bin/', '/usr/include/sys/',
  '/bin/', '/sbin/', '/usr/bin/', '/usr/sbin/', '/usr/include/', '/usr/src/', '/usr/', '/etc/', '/home/', '/dev/'];
const pathAlphabet = 'abcdefghijklmnopqrstuvwxyz./-_';
const pathExtension = '0123456789ABCDEFLMORSU[]';
const clockSource = '/usr/src/sys/i286/clock.s';
const assets = [
  [clockSource, 'root_clock_source'],
  ['/lib/libc.a', 'lib_archive'],
  ['/lib/crt0.o', 'run_image'],
];
if (systemPrefixes.length > 31) throw new Error('System path prefix table exceeds five bits');
const rom = process.argv[3] === '--rom';
const romHeaders = new Map([
  ['/usr/include/stdio.h', 'src/stdio-rom.h'],
  ['/usr/include/stdlib.h', 'src/stdlib-rom.h'],
  ['/usr/include/unistd.h', 'src/unistd-rom.h'],
]);
const bufferedRootLimit = 2048;
const diskBankBytes = rootBankSectors * sectorBytes;
const systemPathLimit = 63;
const diskOnlyFiles = new Set(['/etc/rc.conf', '/usr/include/sys/stat.h']);
const inetDirectory = '/usr/include/netinet';
const splitOnlyDirectories = new Set(['/usr/include/arpa', '/usr/share/man/man2', '/usr/share/man/man3',
  '/usr/share/man/man6', '/usr/share/man/man8', '/usr/share/dict',
  '/usr/share/games', '/usr/share/games/fortune', '/usr/share/mk']);
const splitOnlyFiles = new Set(['/etc/rc', '/etc/rc.local', '/etc/rc.mount', '/usr/include/ctype.h', '/usr/include/dirent.h',
  '/usr/include/errno.h', '/usr/include/libgen.h', '/usr/include/limits.h', '/usr/include/stddef.h', '/usr/include/strings.h', '/usr/include/time.h', '/usr/include/sys/cdefs.h',
  '/usr/include/sys/time.h', '/usr/include/sys/wait.h', '/usr/include/sys/dirent.h', '/usr/include/sys/npx.h',
  '/usr/include/sys/select.h', '/usr/include/sys/utsname.h',
  '/root/README', '/root/hello.c',
  '/home/guest/README', '/home/guest/hello.c', '/home/guest/Makefile',
  '/home/games/README', '/home/operator/README',
  '/usr/include/sys/vga.h', '/usr/src/usr.bin/vgademo/vgademo.c',
  '/usr/include/sys/socket.h', '/usr/include/netdb.h', '/usr/include/netinet/in.h', '/usr/include/poll.h',
  '/usr/share/man/man1/awk.1', '/usr/share/man/man1/cal.1', '/usr/share/man/man1/calendar.1', '/usr/share/man/man1/cat.1', '/usr/share/man/man1/cksum.1', '/usr/share/man/man1/cmp.1', '/usr/share/man/man1/comm.1', '/usr/share/man/man1/compress.1',
  '/usr/share/man/man1/column.1',
  '/usr/share/man/man1/crontab.1', '/usr/share/man/man1/ident.1',
  '/usr/share/man/man1/cp.1', '/usr/share/man/man1/cpp.1', '/usr/share/man/man1/expand.1', '/usr/share/man/man1/expr.1',
  '/usr/share/man/man1/ar.1', '/usr/share/man/man1/cron.1', '/usr/share/man/man1/date.1', '/usr/share/man/man1/dd.1', '/usr/share/man/man1/df.1', '/usr/share/man/man1/diff.1',
  '/usr/share/man/man1/fetch.1', '/usr/share/man/man1/file.1', '/usr/share/man/man1/find.1', '/usr/share/man/man1/fmt.1', '/usr/share/man/man1/fold.1', '/usr/share/man/man1/ftp.1',
  '/usr/share/man/man1/ftpget.1', '/usr/share/man/man1/getconf.1', '/usr/share/man/man1/getent.1', '/usr/share/man/man1/getopt.1', '/usr/share/man/man1/getopts.1', '/usr/share/man/man1/grep.1', '/usr/share/man/man1/hd.1', '/usr/share/man/man1/head.1',
  '/usr/share/man/man1/id.1', '/usr/share/man/man1/join.1', '/usr/share/man/man1/jot.1', '/usr/share/man/man1/last.1', '/usr/share/man/man1/less.1', '/usr/share/man/man1/ls.1', '/usr/share/man/man1/make.1',
  '/usr/share/man/man1/man.1',
  '/usr/share/man/man1/md5.1', '/usr/share/man/man1/mktemp.1', '/usr/share/man/man1/mv.1', '/usr/share/man/man1/nc.1', '/usr/share/man/man1/npxbench.1',
  '/usr/share/man/man1/ntpdate.1',
  '/usr/share/man/man1/od.1', '/usr/share/man/man1/paste.1', '/usr/share/man/man1/printf.1', '/usr/share/man/man1/rev.1', '/usr/share/man/man1/route.1', '/usr/share/man/man1/sed.1', '/usr/share/man/man1/sh-cf.1', '/usr/share/man/man1/sha256.1', '/usr/share/man/man1/sort.1', '/usr/share/man/man1/split.1',
  '/usr/share/man/man1/stat.1', '/usr/share/man/man1/strings.1', '/usr/share/man/man1/syslogd.1', '/usr/share/man/man1/telnet.1', '/usr/share/man/man1/test.1', '/usr/share/man/man1/tr.1',
  '/usr/share/man/man1/tail.1', '/usr/share/man/man1/tar.1',
  '/usr/share/man/man1/tftpput.1', '/usr/share/man/man1/tsort.1', '/usr/share/man/man1/tty.1', '/usr/share/man/man1/unexpand.1', '/usr/share/man/man1/uudecode.1',
  '/usr/share/man/man1/uniq.1',
  '/usr/share/man/man1/uptime.1', '/usr/share/man/man1/uuencode.1',
  '/usr/share/man/man1/vi.1', '/usr/share/man/man1/w.1', '/usr/share/man/man1/wc.1', '/usr/share/man/man1/who.1', '/usr/share/man/man1/whois.1',
  '/usr/share/man/man1/vmstat.1',
  '/usr/share/man/man1/xargs.1', '/usr/share/man/man1/yes.1',
  '/usr/share/man/man1/zcat.1', '/usr/share/man/man1/zinfo.1', '/usr/share/man/man1/zrun.1']);

function readTree(diskPath, guestPath) {
  if (rom && (guestPath === '/usr/share/man/man1' || splitOnlyDirectories.has(guestPath) ||
      guestPath === inetDirectory)) return;
  directories.add(guestPath);
  const entries = readdirSync(diskPath, { withFileTypes: true });
  for (const entry of entries) {
    if (entry.name === '.DS_Store') continue;
    const diskEntry = join(diskPath, entry.name);
    const guestEntry = guestPath === '/' ? '/' + entry.name : guestPath + '/' + entry.name;
    const splitOnly = splitOnlyFiles.has(guestEntry) || splitOnlyDirectories.has(guestPath);
    const diskOnly = splitOnly || diskOnlyFiles.has(guestEntry);
    if (entry.isDirectory()) {
      readTree(diskEntry, guestEntry);
    } else if (entry.isFile() && !sourceBackedRootFiles.includes(guestEntry) && (!rom || !diskOnly)) {
      const file = (rom && romHeaders.get(guestEntry)) || diskEntry;
      const bytes = !rom ? readFileSync(file) :
        Buffer.from(readFileSync(file, 'utf8').replace(/\r?\n/g, '\r\n'), 'utf8');
      nodes.push({ name: guestEntry, kind: 'FS_TEXT', bytes, splitOnly });
    }
  }
}

readTree('rootfs', '/');
if (!rom) {
  const hash = createHash('sha256');
  function addSource(name, bytes) {
    hash.update(JSON.stringify([name, bytes.length]) + '\n');
    hash.update(bytes);
  }
  const sources = readdirSync('src', { withFileTypes: true })
    .filter(entry => entry.isFile() && entry.name !== '.DS_Store')
    .map(entry => join('src', entry.name)).sort();
  for (const name of sources) addSource(name, readFileSync(name));
  for (const { name, bytes } of nodes.slice().sort((a, b) => (a.name > b.name) - (a.name < b.name))) {
    addSource('rootfs' + name, bytes);
  }
  nodes.push({
    name: '/etc/build-id', kind: 'FS_TEXT', splitOnly: true,
    bytes: Buffer.from('286BSD base source SHA-256 ' + hash.digest('hex') + '\r\n'),
  });
  const bytes = readFileSync('build/libworker.o');
  nodes.push({ name: '/lib/libworker.o', kind: 'FS_BINARY', bytes, splitOnly: true });
}
for (const line of readFileSync('src/commands.def', 'utf8').trim().split('\n')) {
  const [directory, name, handler, feature] = line.trim().split(/\s+/);
  const builtin = directory.endsWith(':');
  const path = builtin ? '' : directory + '/' + name;
  commands.push({ name, handler, path, feature });
  if (path) {
    const splitOnly = feature === 'CF_NATIVE_SOCKETS' || feature === 'CF_COMMAND_OVERLAYS';
    nodes.push({ name: path, kind: 'FS_COMMAND', feature, splitOnly });
  }
}
commands.push({ name: './a.out', handler: 'run', path: '' });
for (const name of ['/dev/console', '/dev/null']) {
  nodes.push({ name, kind: 'FS_DEVICE' });
}
for (const name of ['/dev/tty', '/dev/zero']) {
  nodes.push({ name, kind: 'FS_DEVICE', feature: 'CF_COMMAND_OVERLAYS', splitOnly: true });
}
const networkTerminals = ['ttyp0', 'ttyp1', 'ttyp2', 'ttyv0'];
for (const [index, terminal] of networkTerminals.entries()) {
  nodes.push({ name: '/dev/' + terminal, kind: 'FS_DEVICE', atPath: '/dev/ttyv' + index });
}
for (const name of ['/dev/ttyp3', '/dev/ttyp4', '/dev/ttyp5', '/dev/ttyp6']) {
  nodes.push({ name, kind: 'FS_DEVICE', feature: 'CF_NATIVE_SOCKETS', splitOnly: true });
}
nodes.push({ name: '/var/log/messages', kind: 'FS_SYSLOG' });
nodes.push({ name: '/usr/obj/286BSD.COM', kind: 'FS_KERNEL' });
nodes.push({ name: '/usr/obj/FULL286.COM', kind: 'FS_BOOTSTRAP' });
for (const [name] of assets.slice(1)) nodes.push({ name, kind: 'FS_BINARY' });
for (const name of directories) {
  if (name === inetDirectory) nodes.push({ name, kind: 'FS_DIR', feature: 'CF_NATIVE_SOCKETS', splitOnly: true });
  else if (splitOnlyDirectories.has(name)) nodes.push({ name, kind: 'FS_DIR', feature: 'CF_COMMAND_OVERLAYS', splitOnly: true });
  else nodes.push({ name, kind: 'FS_DIR' });
}
nodes.sort((a, b) => (a.name > b.name) - (a.name < b.name));
for (const node of nodes) {
  if (Buffer.byteLength(node.name) > systemPathLimit) {
    throw new Error('Stock path exceeds 63 bytes: ' + node.name);
  }
  node.prefix = systemPrefixes.findIndex(prefix => node.name.startsWith(prefix));
}

const rootFiles = [];
let romOffset = 0;
for (const node of nodes) {
  if (!node.bytes || node.name === clockSource) continue;
  if (node.bytes.length > 32767) throw new Error('Root file exceeds 32767 bytes: ' + node.name);
  node.catalogIndex = rootFiles.length;
  node.romOffset = romOffset;
  rootFiles.push(node);
  romOffset += node.bytes.length;
  node.diskBytes = node.name === '/etc/fstab' ?
    Buffer.from(node.bytes.toString().replace('romfs     ', 'cfroot    ').replace(/^#cf /m, 'cf  ')) : node.bytes;
}

// Pack the embedded shell's files in the first bank, then place the
// largest split-shell files first to leave fewer unusable gaps.
const diskUsed = [512, 0, 0];
const embeddedFiles = rootFiles.filter(node => !node.splitOnly);
const splitFiles = rootFiles.filter(node => node.splitOnly)
  .sort((a, b) => b.diskBytes.length - a.diskBytes.length);
for (const node of [...embeddedFiles, ...splitFiles]) {
  const size = node.diskBytes.length;
  const hasRoom = used => used < diskBankBytes && used + size <= diskBankBytes;
  const bank = node.splitOnly ? diskUsed.findIndex(hasRoom) : 0;
  if (bank < 0 || !hasRoom(diskUsed[bank])) {
    throw new Error('CF root extent has no room for ' + node.name);
  }
  node.diskBank = bank;
  node.diskOffset = diskUsed[bank];
  diskUsed[bank] += size;
}
const [diskSectors, secondSectors, thirdSectors] = diskUsed.map(size => Math.ceil(size / sectorBytes));
const extraSectors = thirdSectors ? rootBankSectors + thirdSectors : secondSectors;
const diskBackends = ['VFS_DISK', 'VFS_DISK_EXTRA', 'VFS_DISK_THIRD'];
const diskHeader = Buffer.alloc(512);
const diskMagic = Buffer.from('286BSD-ROOT-v3\0');
diskMagic.copy(diskHeader);
const diskHash = createHash('sha256');
for (const { name, diskBytes, diskOffset, diskBank } of rootFiles) {
  diskHash.update(JSON.stringify([name, diskBytes.length, diskOffset, diskBank]) + '\n');
  diskHash.update(diskBytes);
}
diskHash.digest().copy(diskHeader, diskMagic.length);
const diskMode = process.argv[2];
if (diskMode === '--disk' || diskMode === '--disk-extra') {
  const extra = diskMode === '--disk-extra';
  const disk = Buffer.alloc((extra ? extraSectors : diskSectors) * sectorBytes);
  if (!extra) diskHeader.copy(disk);
  for (const node of rootFiles) {
    if (Boolean(node.diskBank) !== extra) continue;
    const offset = node.diskBank === 2 ? diskBankBytes : 0;
    node.diskBytes.copy(disk, offset + node.diskOffset);
  }
  process.stdout.write(disk);
} else if (diskMode === '--paths' || diskMode === '--paths-net') {
  const network = diskMode === '--paths-net';
  const features = residentFeatures(network);
  for (const { name, atPath, feature, kind } of nodes) {
    if (feature && !features.has(feature)) continue;
    if (kind === 'FS_KERNEL' || kind === 'FS_BOOTSTRAP') continue;
    if (/^\/(?:home|root)\//.test(name)) continue;
    process.stdout.write((network ? name : atPath ?? name) + '\n');
  }
} else if (diskMode === '--resident' || diskMode === '--resident-net') {
  process.stdout.write(assembly(diskMode));
} else {
  writeGeneratedFile(process.argv[2], assembly());
}

function residentFeatures(network) {
  return new Set(['CF_COMMAND_OVERLAYS', 'CF_EXTENDED_IO', 'CF_ROOT', 'SHELL_FULL',
    network ? 'CF_NATIVE_SOCKETS' : 'NO_NIC']);
}

function assembly(resident = false) {
  const features = residentFeatures(resident === '--resident-net');
  function variant(feature, body, otherwise = []) {
    if (!feature) return body;
    if (resident) return features.has(feature) ? body : otherwise;
    return [`%ifdef ${feature}`, ...body, ...(otherwise.length ? ['%else', ...otherwise] : []), '%endif'];
  }
  function packedName(path, prefix) {
    const name = prefix < 0 ? path : path.slice(systemPrefixes[prefix].length);
    const suffix = prefix >= 0 && prefix < manualSuffixes.length ? '.' + manualSuffixes[prefix] : '';
    if (suffix && !name.endsWith(suffix)) throw new Error('Unexpected manual suffix: ' + path);
    const tail = suffix ? name.slice(0, -suffix.length) : name;
    const raw = prefix < 0 ? [JSON.stringify(tail), 0] : [prefix, JSON.stringify(tail), 0];
    const bytes = [];
    // The first byte shares its two free bits with the encoded pathname.
    let bits = prefix < 0 ? 31 : prefix;
    let available = 5;
    let width = 7;
    function code(value) {
      bits |= value << available;
      available += 5;
      if (available >= width) {
        bytes.push(width === 7 ? 0x80 | (bits & 127) : bits & 255);
        bits >>>= width;
        available -= width;
        width = 8;
      }
    }
    for (const char of tail) {
      const short = pathAlphabet.indexOf(char);
      if (short >= 0) {
        code(short + 1);
      } else {
        const extended = pathExtension.indexOf(char);
        if (extended < 0) return { values: raw, prefixed: prefix >= 0 };
        code(31);
        code(extended);
      }
    }
    code(0);
    if (available) bytes.push(bits);
    if (bytes.length >= tail.length + 1 + Number(prefix >= 0)) {
      return { values: raw, prefixed: prefix >= 0 };
    }
    return { values: bytes, prefixed: true };
  }
  // Reuse the catalog pathname where the shell also needs a plain string.
  const homes = [
    ['root', '/root'], ['guest', '/home/guest'], ['games', '/home/games'], ['operator', '/home/operator'],
  ];
  const sharedPaths = [
    ...homes.map(([account, path]) => ['home_' + account, path]),
    ['tmp_dir', '/tmp'], ['null_path', '/dev/null'], ['syslog_path', '/var/log/messages'],
    ['kernel_output', '/usr/obj/286BSD.COM'], ['bootstrap_output', '/usr/obj/FULL286.COM'],
  ];
  const pathLabels = new Map(sharedPaths.map(([label, path]) => [path, label]));
  const accountLabels = new Map(homes.map(([account, path]) => [path, 'account_' + account]));
  const prefixLabels = new Map([['/usr/bin/', 'command_list_usrbin'], ['/dev/', 'tty_prefix']]);
  const paths = nodes.map(({ name, atPath, prefix }) => {
    const normal = pathLabels.has(name) ? { values: [JSON.stringify(name), 0], prefixed: false } :
      packedName(name, prefix);
    const at = atPath && packedName(atPath, prefix);
    if (at && at.prefixed !== normal.prefixed) throw new Error('AT pathname changes the encoding class');
    return { normal, at };
  });
  function packedPath(index, kind) {
    const code = systemKinds.indexOf(kind);
    if (code < 0) throw new Error('Unsupported system file type: ' + kind);
    const prefixFlag = paths[index].normal.prefixed ? '+SYSTEM_PATH_PREFIX' : '';
    return `(fs_path_${index}-rootfs_files)+(${code} << SYSTEM_PATH_BITS)${prefixFlag}`;
  }
  const out = [
    'commands:',
    ...commands.flatMap(({ handler, path, feature }, index) => {
      const label = path ? pathLabel(path) : `command_${index}`;
      const node = path && paths[nodes.findIndex(candidate => candidate.name === path)];
      if (node && !node.normal.prefixed) throw new Error('Unpacked command path: ' + path);
      const plain = `    dw U(${label}), U(cmd_${handler})`;
      const entry = node && node.normal.prefixed ? variant('CF_COMMAND_OVERLAYS', [
        `    dw (${label}-rootfs_files)+SYSTEM_PATH_PREFIX+COMMAND_PACKED_PATH, U(cmd_${handler})`,
      ], [plain]) : [plain];
      return variant(feature, entry);
    }),
    '    dw 0',
    ...commands.flatMap(({ name, path, feature }, index) => {
      if (path) return [];
      const label = `command_${index}: db ${JSON.stringify(name)},0`;
      if (name === './a.out') return variant('CF_COMMAND_OVERLAYS', [
        `command_${index}: db "./"`, 'binary_name db "a.out",0',
      ], [label]);
      return variant(feature, [label]);
    }),
    'system_files:',
  ];
  // The shell uses tagged ordinals for the kernel catalog's payload
  // records. The final two records are the library and startup object.
  const payloadNodes = [...rootFiles, ...assets.map(([path]) => nodes.find(node => node.name === path))];
  const payloadSet = new Set(payloadNodes);
  const commandPaths = new Set(commands.map(command => command.path));
  out.push(...variant('CF_COMMAND_OVERLAYS', [
    `system_payload_binary equ SYSTEM_FILE_TAG+${rootFiles.length + 1}`,
    `system_payload_end equ SYSTEM_FILE_TAG+${payloadNodes.length}`,
  ]));
  for (const [index, { name, kind, bytes, catalogIndex, diskBytes, feature, splitOnly }] of nodes.entries()) {
    if (diskBytes) {
      const offset = `root_meta_${catalogIndex}-root_catalog`;
      const entry = variant('CF_ROOT', [`    dw U(fs_path_${index}), FS_ROOT_TEXT, ${offset}, ${diskBytes.length}`],
        [`    dw U(fs_path_${index}), FS_ROOT_TEXT, ${offset}, ${bytes.length}`]);
      if (!splitOnly) out.push(...variant('CF_COMMAND_OVERLAYS', [], entry));
      continue;
    }
    const assetIndex = assets.findIndex(([path]) => path === name);
    if (assetIndex !== -1) {
      const [, label] = assets[assetIndex];
      const type = kind === 'FS_TEXT' ? 'FS_ROOT_TEXT' : kind;
      const offset = `root_meta_${label}-root_catalog`;
      const length = `${label}_end-${label}`;
      out.push(...variant('CF_COMMAND_OVERLAYS', [],
        [`    dw U(fs_path_${index}), ${type}, ${offset}, ${length}`]));
      continue;
    }
    const splitEntry = kind === 'FS_COMMAND' ? [] : [`    dw ${packedPath(index, kind)}`];
    out.push(...variant(feature, variant('CF_COMMAND_OVERLAYS', splitEntry,
      [`    dw U(fs_path_${index}), ${kind}, 0, 0`])));
  }
  out.push('system_files_end:');
  out.push('    dw 0', ...variant('CF_COMMAND_OVERLAYS', [
    `system_path_punctuation db "${pathAlphabet.slice(26)}"`,
    `system_path_extension db "${pathExtension}"`,
    `system_manual_suffixes db "${manualSuffixes}"`,
    'system_manual_suffixes_end:',
    'system_kinds: dw ' + systemKinds.join(', '),
    'system_prefixes:',
    ...systemPrefixes.map((prefix, index) => {
      if (index < manualSuffixes.length) return '    db 0';
      const owner = systemPrefixes.findIndex(other => other.length > prefix.length && other.endsWith(prefix));
      return owner < 0 ? `    db system_prefix_${index}-system_manual_prefix` :
        `    db system_prefix_${owner}-system_manual_prefix+${systemPrefixes[owner].length - prefix.length}`;
    }),
    `system_manual_prefix db ${JSON.stringify(manualPrefix)},0`,
    `system_manual_section equ ${manualPrefix.length - 2}`,
    ...systemPrefixes.flatMap((prefix, index) => {
      const label = prefixLabels.get(prefix);
      if (index < manualSuffixes.length || systemPrefixes.some(other => other.length > prefix.length && other.endsWith(prefix))) {
        if (label) throw new Error('Prefix alias needs a literal string: ' + prefix);
        return [];
      }
      if (prefix === '/usr/bin/') return [
        `${label}:`, `system_prefix_${index}: db "/usr"`, 'home_exec_suffix db "/bin/",0',
      ];
      return [...(label ? [`${label}:`] : []), `system_prefix_${index}: db ${JSON.stringify(prefix)},0`];
    }),
    '%if $-system_manual_prefix > 256', '    %error System path prefixes exceed one byte', '%endif',
  ]));
  function pathLabel(path) {
    return 'fs_path_' + nodes.findIndex((node) => node.name === path);
  }

  function emitBytes(bytes) {
    for (let offset = 0; offset < bytes.length; offset += 24) {
      out.push('    db ' + bytes.subarray(offset, offset + 24).join(','));
    }
  }

  function packedPaths() {
    out.push('%macro rootfs_data 0');
    for (const [index, node] of nodes.entries()) {
      if (payloadSet.has(node) && !commandPaths.has(node.name)) continue;
      const { feature, name } = node;
      const { normal, at } = paths[index];
      const shared = pathLabels.get(name);
      // make prints the linked image path as part of one string.
      if (shared === 'kernel_output') out.push('linked_msg db "Linked "');
      if (shared) out.push(`${shared}:`);
      const account = accountLabels.get(name);
      if (account) {
        const start = name.lastIndexOf('/') + 1;
        out.push(`fs_path_${index}: db ${JSON.stringify(name.slice(0, start))}`,
          `${account}: db ${JSON.stringify(name.slice(start))},0`);
        continue;
      }
      const entry = `fs_path_${index}: db ${normal.values.join(',')}`;
      const variants = at ? variant('NO_NIC', [`fs_path_${index}: db ${at.values.join(',')}`], [entry]) : [entry];
      out.push(...variant(feature === 'CF_NATIVE_SOCKETS' ? feature : null, variants));
    }
    out.push('%endmacro');
  }

  function legacyPaths() {
    const contents = [];
    const alternatives = [];
    let expandedBytes = 0;
    function fileLabel(label, bytes) {
      out.push(label + ' equ rootfs_files+' + expandedBytes);
      contents.push(bytes, Buffer.from([0]));
      expandedBytes += bytes.length + 1;
    }
    for (const [index, { name, atPath, splitOnly }] of nodes.entries()) {
      if (splitOnly) continue;
      if (atPath) {
        if (Buffer.byteLength(name) !== Buffer.byteLength(atPath)) {
          throw new Error('AT pathname changes the root table offsets: ' + name);
        }
        alternatives.push({ start: expandedBytes, end: expandedBytes + Buffer.byteLength(name) + 1, atPath });
      }
      fileLabel('fs_path_' + index, Buffer.from(name));
    }
    out.push('%define ROOTFS_BYTES ' + expandedBytes, '%macro rootfs_data 0');
    const bytes = Buffer.concat(contents);
    let offset = 0;
    for (const { start, end, atPath } of alternatives) {
      emitBytes(bytes.subarray(offset, start));
      out.push('%ifdef NO_NIC', `    db ${JSON.stringify(atPath)},0`, '%else');
      emitBytes(bytes.subarray(start, end));
      out.push('%endif');
      offset = end;
    }
    emitBytes(bytes.subarray(offset));
    out.push('%endmacro');
  }

  function rootBufferSize(files) {
    const maxLength = Math.max(...files.map(node => Math.max(node.bytes.length, node.diskBytes.length)));
    return Math.ceil((maxLength + 1) / 512) * 512;
  }
  if (resident) {
    out.push('%define ROOT_BUFFER_BYTES ' + Math.min(rootBufferSize(rootFiles), bufferedRootLimit));
    packedPaths();
    return out.join('\n') + '\n';
  }
  const clock = nodes.find(({ name }) => name === clockSource);
  out.push('%macro clock_source_data 0', 'root_clock_source:');
  emitBytes(clock.bytes);
  out.push('root_clock_source_end:', '%endmacro');
  out.push('%ifdef CF_COMMAND_OVERLAYS',
    '%define ROOT_BUFFER_BYTES ' + Math.min(rootBufferSize(rootFiles), bufferedRootLimit), '%else',
    '%define ROOT_BUFFER_BYTES ' + rootBufferSize(rootFiles.filter(node => !node.splitOnly)), '%endif',
    '%ifdef CF_ROOT',
    'vfs_root_bytes equ 0',
    '%define CF_ROOT_SECTORS ' + diskSectors, '%define CF_ROOT_EXTRA_SECTORS ' + extraSectors,
    '%macro cf_root_marker 0', 'cf_root_signature:');
  emitBytes(diskHeader.subarray(0, diskMagic.length + 32));
  out.push('cf_root_signature_end:', '%endmacro');
  if (!rom) {
    const library = rootFiles.find(node => node.name === '/lib/libworker.o');
    out.push('%ifdef CF_COMMAND_OVERLAYS',
      'cf_library_backend equ ' + diskBackends[library.diskBank],
      'cf_library_bank equ ' + library.diskBank,
      'cf_library_offset equ ' + library.diskOffset,
      'cf_library_checksum equ ' + checksumWords(library.diskBytes), '%endif');
  }
  out.push('%else', 'vfs_root_bytes equ ' + (romOffset + (romOffset % 2)),
    '%macro rom_root_data 0', 'rom_root:');
  emitBytes(Buffer.concat(rootFiles.map(node => node.bytes)));
  if (romOffset % 2) out.push('    db 0');
  out.push('rom_root_end:', '%endmacro', '%endif');
  out.push('%macro root_catalog_data 0', 'root_catalog:');
  for (const [index, node] of rootFiles.entries()) {
    if (node.splitOnly) out.push('%ifdef CF_COMMAND_OVERLAYS');
    const backend = diskBackends[node.diskBank];
    out.push(`root_meta_${index}:`, '%ifdef CF_ROOT',
      '%ifdef CF_COMMAND_OVERLAYS',
      `    dw (root_name_${index}-root_catalog)+(${node.diskBank} << ROOT_BACKEND_SHIFT), ${node.diskOffset}, ${node.diskBytes.length}`,
      '%else',
      `    dw root_name_${index}-root_catalog, ${backend}, ${node.diskOffset}, ${node.diskBytes.length}`,
      '%endif',
      '%else',
      `    dw root_name_${index}-root_catalog, VFS_ROM, VFS_ROOT_OFFSET+${node.romOffset}, ${node.bytes.length}`,
      '%endif');
    if (node.splitOnly) out.push('%endif');
  }
  out.push('root_disk_files_end:');
  for (const [index, [, label]] of assets.entries()) {
    out.push(`root_meta_${label}:`);
    out.push('%ifdef CF_COMMAND_OVERLAYS',
      `    dw (root_name_${label}-root_catalog)+(3 << ROOT_BACKEND_SHIFT), ${index * 2}, ${label}_end-${label}`,
      '%else',
      `    dw root_name_${label}-root_catalog, VFS_ASSET, ${index * 2}, ${label}_end-${label}`,
      '%endif');
  }
  out.push('root_files_end:');
  for (const [index, { name, splitOnly }] of rootFiles.entries()) {
    const label = `root_name_${index}`;
    const entry = `${label} db ${JSON.stringify(name)},0`;
    if (splitOnly) out.push('%ifdef CF_COMMAND_OVERLAYS', entry, '%endif');
    else out.push(entry);
  }
  for (const [name, label] of assets) {
    out.push(`root_name_${label} db "${name}",0`);
  }
  out.push('%ifdef CF_EXTENDED_IO', 'root_dirs:');
  for (const name of directories) {
    const entry = `    db ${JSON.stringify(name)},0`;
    if (name === inetDirectory) out.push('%ifdef CF_NATIVE_SOCKETS', entry, '%endif');
    else if (splitOnlyDirectories.has(name)) out.push('%ifdef CF_COMMAND_OVERLAYS', entry, '%endif');
    else out.push(entry);
  }
  out.push('root_dirs_end:', '%endif');
  out.push('root_catalog_end:', '%ifdef CF_COMMAND_OVERLAYS',
    '%if root_catalog_end-root_catalog > ROOT_NAME_MASK+1',
    '    %error Packed root catalog name offset is too large',
    '%endif', '%endif', '%endmacro');
  out.push('%ifdef CF_COMMAND_OVERLAYS');
  packedPaths();
  out.push('%else');
  legacyPaths();
  out.push('%endif');
  return out.join('\n') + '\n';
}
