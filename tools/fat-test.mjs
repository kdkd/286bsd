import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { once } from 'node:events';
import { closeSync, ftruncateSync, mkdtempSync, openSync, readFileSync, readSync, rmSync, writeFileSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import { checkFileStatus, checkWorkingDirectory } from './native-test.mjs';
import { decodeUu } from './uu.mjs';
import { extentSectors, maxFileBytes, minSpoolSectors, recordBytes, sourceLba, spoolLba } from './cf-layout.mjs';

const [, , qemu = 'qemu-system-i386', nasm = 'nasm'] = process.argv;
const split = process.env.BSD286_CF_SPLIT === '1';
const list = split ? 'ls -1' : 'ls';
const scratch = mkdtempSync(join(tmpdir(), '286bsd-fat-'));
const dosImage = join(scratch, 'dos.img');
const disk = join(scratch, 'disk.img');
const floppy = join(scratch, 'boot.img');
const partition = join(scratch, '286.img');
const bytesPerSector = 512;
const dosStart = 0x10080;
const dosSectors = 65536;
const bsdStart = dosStart + dosSectors;
const cfImageBytes = 24 * 1024 * 1024 - 1023;
const small = 'hello from the DOS partition\r\n';
const pages = Array.from({ length: 90 }, (_, i) => 'FAT page line ' + (i + 1) + '\r\n').join('');
const crossingLine = 'x'.repeat(509) + 'NeeDle\r\n';
const editText = 'old ' + 'x'.repeat(507) + 'old old\r\nold old\r\n';
const cutText = 'x'.repeat(511) + '\r\nleft\rright\r\n\nend\r';
const terminalCutText = cutText.replace(/(?<!\r)\n/g, '\r\n');
const longName = 'Build Notes for the Workstation.txt';
const longPath = '/mnt/dos/LONG/' + longName;
const damagedName = 'Damaged Directory Name.txt';
const longDirectory = '/mnt/dos/LONG/Conference Archive';
const wideName = 'x'.repeat(44) + ' wide.txt';
const nearLimitDirectory = 'y'.repeat(30) + ' folder';
const large = Buffer.from(Array.from({ length: 70000 }, (_, i) =>
  33 + (Math.floor(i / 71) + i * 57) % 87));
const arTail = Buffer.from([0, 255, 32, 10, 13]);
const cmpPositions = [65540, 69632];
const boundary = large.subarray(0, 32767);
const edited = boundary.subarray(0, 513).toString('latin1') + '\0'.repeat(1026) + 'Z';

const mediaFiles = [
  ['IMAGE.PNG', Buffer.from('89504e470d0a1a0a0000000d49484452', 'hex'), 'PNG image data'],
  ['IMAGE.JPG', Buffer.from('ffd8ffe000104a46494600', 'hex'), 'JPEG image data'],
  ['IMAGE.GIF', 'GIF89a', 'GIF image data, version 89a'],
  ['OLD.GIF', 'GIF87a', 'GIF image data, version 87a'],
  ['INTEL.TIF', Buffer.from('49492a0008000000', 'hex'), 'TIFF image data, little-endian'],
  ['MOTOROLA.TIF', Buffer.from('4d4d002a00000008', 'hex'), 'TIFF image data, big-endian'],
  ['BOOK.PDF', '%PDF-1.7\n', 'PDF document'],
  ['TRACK.OGG', Buffer.from('4f67675300', 'hex'), 'Ogg data'],
  ['TRACK.FLC', 'fLaC\0', 'FLAC audio data'],
  ['TRACK.WAV', Buffer.from('524946462400000057415645', 'hex'), 'RIFF WAVE audio data'],
  ['MOVIE.AVI', Buffer.from('524946462400000041564920', 'hex'), 'RIFF AVI video data'],
  ['BITMAP.BMP', Buffer.from('424d3a000000000000003600000028000000010000000100000001001800' +
    '00000000040000000000000000000000000000000000000000000000', 'hex'), 'PC bitmap image data'],
  ['SHORT.PNG', Buffer.from('89504e47', 'hex'), 'binary data'],
  ['BITMAP.TXT', 'BM is an ordinary text prefix.\n', 'text'],
  ['SOUND.TXT', 'RIFF is an ordinary text prefix.\n', 'text'],
  ['SHORT.GIF', 'GIF89', 'text'],
];

function writeDos(data) {
  const fd = openSync(disk, 'r+');
  try {
    assert.equal(writeSync(fd, data, 0, data.length, dosStart * bytesPerSector), data.length);
  } finally {
    closeSync(fd);
  }
}

async function checkDirectoryEntries(command) {
  const prompt = 'at286% ';
  const source = '/spool/dir-test.c';
  const lines = [
    '#include <sys/dirent.h>',
    'int main(int argc,char **argv){int b[36]; int p[2]; int s[2]; int d,n,k,i;',
    'd=open(argv[1],0); if(d<0 || fstat(d,b) || b[0]!=(S_IFDIR|0555)) return 31;',
    'if(read(d,b,1)!=-1 || getdirentries(d,b,11,p)!=-1) return 32;',
    'if(getdirentries(d,b,12,p)!=12 || p[0]!=0 || b[3]!=256+DT_DIR) return 33;',
    's[0]=0; s[1]=0; if(lseek32(d,s,SEEK_CUR) || s[0]!=1 || s[1]) return 37;',
    'if(lseek32(d,s,SEEK_END)!=-1) return 38;',
    's[0]=0; if(lseek32(d,s,SEEK_SET) || s[0] || s[1]) return 39;',
    'if(lseek(d,0,SEEK_SET)!=0) return 34;',
    'n=getdirentries(d,b,72,p); while(n>0){ k=0; while(k<n){ i=k/2;',
    'if(b[i+2]<12 || b[i+2]%4) return 35;',
    'write(1,&b[i+4],b[i+3]>>8); putchar(32); putchar(48+(b[i+3]&255)); putchar(10);',
    'k=k+b[i+2]; } n=getdirentries(d,b,72,p); } if(n<0)return 36; return close(d); }',
  ];
  for (const [i, line] of lines.entries()) {
    await command((i ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/dir-test ' + source, 'cc: wrote /spool/dir-test');
  await command('mkdir /tmp/dir-data', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('write /tmp/dir-data/ramfile test', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  const cases = [
    ['/', 'mnt 4', 'spool 4'],
    ['/mnt', 'dos 4'],
    ['/dev', 'null 2', 'tty 2'],
    ['/spool', 'dir-test.c 8'],
    ['/tmp/dir-data', 'ramfile 8'],
    ['/usr/src/sys/kern', 'vfs-dir.inc 8'],
    ['/mnt/dos/DOCS', 'HELLO.TXT 8', 'F15.DAT 8', 'DEEP 4'],
    ['/mnt/dos/LONG', longName + ' 8', 'DAMAGE~1.TXT 8', 'Conference Archive 4'],
  ];
  for (const [directory, ...entries] of cases) {
    const output = await command('/spool/dir-test ' + directory, '\r\n. 4\r\n.. 4\r\n');
    for (const entry of entries) assert.ok(output.includes('\r\n' + entry + '\r\n'), output);
    await command('echo $?', '\r\n0\r\n');
  }
  await command('rm /tmp/dir-data/ramfile', prompt);
  await command('rmdir /tmp/dir-data', prompt);
  await command('rm /spool/dir-test', prompt);
  await command('rm ' + source, prompt);
  console.log('Passed: native directory records, short-buffer retry and rewind on root, RAM, source, CF and FAT16.');
}

async function prepareFatExecutable(dos) {
  const source = '/spool/fat-exe.c';
  const target = '/spool/fat-run';
  const program = await boot(async (command) => {
    await command('write ' + source + ' int main(int argc,char **argv){if(argc!=2 || strcmp(argv[1],"fat")) return 33;', 'at286% ');
    await command('append ' + source + ' puts("FAT replacement"); return 0', 'at286% ');
    for (let term = 0; term < 590; term += 24) {
      await command('append ' + source + ' ' + '+257'.repeat(Math.min(24, 590 - term)), 'at286% ');
    }
    await command('append ' + source + ' ;}', 'at286% ');
    await command(`cc -o ${target} ${source}`, 'cc: wrote ' + target);
    const encoded = await command('uuencode ' + target + ' FATEXEC', '\r\nend\r\n');
    await command('rm ' + source, 'at286% ');
    await command('rm ' + target, 'at286% ');
    return decodeUu(encoded, 'FATEXEC');
  });
  assert.ok(program.length > 1024);
  const local = join(scratch, 'exec.bin');
  writeFileSync(local, program);
  writeFileSync(dosImage, dos);
  execFileSync('mcopy', ['-i', dosImage, local, '::/DOCS/EXEC.BIN']);
  const updated = readFileSync(dosImage);
  assert.equal(updated.length, dos.length);
  updated.copy(dos);
  writeDos(dos);
}

async function checkFatDf(command, dos, fatStart) {
  const totalSectors = dos.readUInt16LE(19) || dos.readUInt32LE(32);
  const rootSectors = dos.readUInt16LE(17) * 32 / bytesPerSector;
  const firstDataSector = fatStart / bytesPerSector + dos[16] * dos.readUInt16LE(22) + rootSectors;
  const sectorsPerCluster = dos[13];
  const clusters = Math.floor((totalSectors - firstDataSector) / sectorsPerCluster);
  let free = 0;
  for (let index = 2; index < clusters + 2; index++) {
    if (dos.readUInt16LE(fatStart + 2 * index) === 0) free++;
  }
  const used = clusters - free;
  const capacity = Math.ceil(used * 100 / clusters);
  const sectors = await command('df /mnt/dos', '512-blocks');
  const fields = sectors.match(/\r\nmsdosfs +(\d+) +(\d+) +(\d+) +(\d+)% {2}\/mnt\/dos\r\n/);
  assert.ok(fields, sectors);
  assert.deepEqual(fields.slice(1).map(Number),
    [clusters * sectorsPerCluster, used * sectorsPerCluster, free * sectorsPerCluster, capacity]);
  const blocks = await command('df -ki /mnt/dos', '1K-blocks');
  assert.match(blocks, /iused +ifree +%iused/);
  const inodes = blocks.match(/\r\nmsdosfs +(\d+) +(\d+) +(\d+) +(\d+)% +- +- +- {2}\/mnt\/dos\r\n/);
  assert.ok(inodes, blocks);
  assert.deepEqual(inodes.slice(1).map(Number),
    [clusters, used, free].map(count => Math.floor(count * sectorsPerCluster / 2)).concat(capacity));
  const all = await command('df -ki', 'Mounted on');
  assert.equal(all.split('Mounted on').length, 2, all);
  assert.match(all, /\r\ncfroot [^\r\n]+ {2}\/\r\n/);
  assert.ok(all.includes(inodes[0]), all);
  const byFile = await command('df -ki /mnt/dos/BIG.BIN', '1K-blocks');
  assert.ok(byFile.includes(inodes[0]), byFile);
  const byType = await command('df -kit msdosfs', '1K-blocks');
  assert.ok(byType.includes(inodes[0]), byType);
  assert.doesNotMatch(byType, /\r\n(?:cfroot|ramfs|usrfs) /);
  await command('df /mnt/dos/ABSENT', 'No such file');
  await command('echo $?', '\r\n1\r\n');
  console.log('Passed: df on /mnt/dos counts actual FAT16 allocation in 512-byte and 1 KiB blocks.');
}

async function checkSpoolUsage(command, used, available) {
  if (!split) {
    await command('df', '/spool                ' + used + '           ' + available);
    return;
  }
  const result = await command('df -i /spool', 'Mounted on');
  const fields = result.match(/\r\nusrfs +(\d+) +(\d+) +(\d+) +(\d+)% +(\d+) +(\d+) +(\d+)% {2}\/usr\r\n/);
  assert.ok(fields, result);
  const capacity = Math.ceil(used * 100 / (used + available));
  assert.deepEqual(fields.slice(1).map(Number),
    [(used + available) * extentSectors, used * extentSectors, available * extentSectors,
      capacity, used, available, capacity]);
}

function fixture() {
  const fd = openSync(dosImage, 'wx');
  ftruncateSync(fd, dosSectors * bytesPerSector);
  closeSync(fd);
  execFileSync('mformat', ['-i', dosImage, '-t', '32', '-h', '64', '-n', '32',
    '-c', '2', '-H', String(dosStart), '::']);
  const text = join(scratch, 'hello.txt');
  const data = join(scratch, 'big.bin');
  const paged = join(scratch, 'pages.txt');
  const crossing = join(scratch, 'cross.txt');
  const sized = join(scratch, 'sized.bin');
  writeFileSync(text, small);
  writeFileSync(data, large);
  writeFileSync(paged, pages);
  writeFileSync(crossing, crossingLine + 'another line\r\n');
  writeFileSync(sized, boundary);
  execFileSync('mmd', ['-i', dosImage, '::/DOCS']);
  execFileSync('mcopy', ['-i', dosImage, text, '::/DOCS/HELLO.TXT']);
  execFileSync('mcopy', ['-i', dosImage, data, '::/BIG.BIN']);
  execFileSync('mcopy', ['-i', dosImage, paged, '::/DOCS/PAGES.TXT']);
  execFileSync('mcopy', ['-i', dosImage, crossing, '::/DOCS/CROSS.TXT']);
  execFileSync('mcopy', ['-i', dosImage, sized, '::/DOCS/SIZED.BIN']);
    if (split) {
      const words = join(scratch, 'look-fat.txt');
      writeFileSync(words, Array.from({ length: 4352 }, (_, index) =>
        `key${String(index).padStart(5, '0')}xxxxxxx\n`).join(''));
      execFileSync('mcopy', ['-i', dosImage, words, '::/LOOK.TXT']);
    }
  if (split) {
    const words = join(scratch, 'word.dat');
    writeFileSync(words, Buffer.from([65, 0, 1, 31, 66, 9, 67, 11, 68, 13, 10, 69, 12, 70]));
    execFileSync('mcopy', ['-i', dosImage, words, '::/DOCS/WORD.DAT']);
    const library = join(scratch, 'large.a');
    function arHeader(name, size) {
      return Buffer.from(name.padEnd(16) + ' '.repeat(32) + String(size).padEnd(10) + '`\n');
    }
    writeFileSync(library, Buffer.concat([Buffer.from('!<arch>\n'),
      arHeader('large.o/', large.length), large,
      arHeader('tail.o/', arTail.length), arTail, Buffer.from('\n')]));
    const changed = join(scratch, 'changed.bin');
    const different = Buffer.from(large);
    different[cmpPositions[0]] = 0;
    different[cmpPositions[1]] = 255;
    writeFileSync(changed, different);
    execFileSync('mcopy', ['-i', dosImage, changed, '::/DOCS/CHANGED.BIN']);
    const hex = join(scratch, 'hex.bin');
    const rows = Buffer.alloc(70000);
    rows[69632] = 165;
    writeFileSync(hex, rows);
    execFileSync('mcopy', ['-i', dosImage, hex, '::/DOCS/HEX.BIN']);
    const executable = join(scratch, 'dos.exe');
    const header = Buffer.alloc(33);
    header.write('MZ');
    header.writeUInt16LE(header.length, 2);
    header.writeUInt16LE(1, 4);
    header.writeUInt16LE(2, 8);
    header[32] = 0xc3;
    writeFileSync(executable, header);
    execFileSync('mcopy', ['-i', dosImage, executable, '::/DOCS/DOS.EXE']);
    writeFileSync(executable, header.subarray(0, 30));
    execFileSync('mcopy', ['-i', dosImage, executable, '::/DOCS/SHORT.EXE']);
    execFileSync('mmd', ['-i', dosImage, '::/TYPES']);
    for (const [name, data] of mediaFiles) {
      const sample = join(scratch, name);
      writeFileSync(sample, data);
      execFileSync('mcopy', ['-i', dosImage, sample, '::/TYPES/' + name]);
    }
    const keys = join(scratch, 'keys.bin');
    const bytes = Buffer.alloc(1536);
    bytes.set([4, 255], 511);
    writeFileSync(keys, bytes);
    execFileSync('mcopy', ['-i', dosImage, keys, '::/DOCS/KEYS.BIN']);
    const runs = join(scratch, 'runs.bin');
    const binary = Buffer.alloc(66009);
    binary.write('tiny');
    binary.write('L'.repeat(520), 510);
    binary.write('CROSSED\t64K', 65534);
    binary.write('AFTER 64K', 66000);
    writeFileSync(runs, binary);
    execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/RUNS.BIN']);
    const pipe = join(scratch, 'pipe.bin');
    const spill = Buffer.alloc(1800);
    spill.write('piped text', 1022);
    writeFileSync(pipe, spill);
    execFileSync('mcopy', ['-i', dosImage, pipe, '::/DOCS/PIPE.BIN']);
    const script = join(scratch, 'steps.sh');
    const padding = '# ' + 'x'.repeat(130) + '\r\n';
    writeFileSync(script, padding.repeat(3) + 'wc -c /mnt/dos/BIG.BIN\n' + padding.repeat(3) +
      'if test -f /mnt/dos/DOCS/HELLO.TXT\r\nthen\r\ncat /mnt/dos/DOCS/HELLO.TXT\r\nfi\r\n' +
      'for FATWORD in first second; do\r\n' + padding.repeat(5) +
      'head -n 1 /mnt/dos/DOCS/PAGES.TXT > /dev/null\r\necho "$FATWORD"\r\ndone\r\n' +
      padding.repeat(5) + 'echo fat-script-finished');
    execFileSync('mcopy', ['-i', dosImage, script, '::/DOCS/STEPS.SH']);
    writeFileSync(script, '# ' + 'x'.repeat(159) + '\necho should-not-run\n');
    execFileSync('mcopy', ['-i', dosImage, script, '::/DOCS/BAD.SH']);
    const text = join(scratch, 'filter.txt');
    writeFileSync(text, editText);
    execFileSync('mcopy', ['-i', dosImage, text, '::/DOCS/EDITS.TXT']);
    writeFileSync(text, cutText);
    execFileSync('mcopy', ['-i', dosImage, text, '::/DOCS/CUTS.TXT']);
    for (let file = 0; file < 16; file++) {
      execFileSync('mcopy', ['-i', dosImage, text, `::/DOCS/F${file}.DAT`]);
    }
    if (split) {
      const runs = join(scratch, 'runs.dat');
      writeFileSync(runs, '\n'.repeat(70000) + 'edge\nedge\nfinal');
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/RUNS.DAT']);
      writeFileSync(runs, 'x'.repeat(1537) + '\n');
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/LONG.DAT']);
      const beforeBoundary = 'a'.repeat(510) + '\n';
      const longLine = 'x'.repeat(6000) + '\n';
      writeFileSync(runs, beforeBoundary + '\r\n\n\rZ\r\n\n' + longLine + '\r');
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/CAT MIX.TXT']);
      writeFileSync(runs, '     1\t' + beforeBoundary + '\r\n     2\t\rZ\r\n\n' +
        '     3\t' + longLine + '     4\t\r');
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/CATREF.TXT']);
      writeFileSync(runs, 'one\ntwo');
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/PASTE-B.TXT']);
      const section = '\\:';
      writeFileSync(runs, [section.repeat(3), 'Header', section.repeat(2), 'Body',
        section, 'Footer', section.repeat(2), 'New body', section, 'New footer',
        section, 'Footer only', section.repeat(3), 'Next header', ''].join('\r\n'));
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/PAGE.NL']);
      // The first matching record starts at byte 65521 and crosses 64 KiB.
      writeFileSync(runs, ('000 ' + 'x'.repeat(212) + '\r\n').repeat(300) +
        '000 ' + 'x'.repeat(115) + '\r\n' +
        '111 first-crosses-64k\r\n111 last');
      execFileSync('mcopy', ['-i', dosImage, runs, '::/DOCS/JOIN.TXT']);
    }
    execFileSync('mmd', ['-i', dosImage, '::/DOCS/DEEP']);
    execFileSync('mcopy', ['-i', dosImage, text, '::/DOCS/DEEP/INDEX.TXT']);
    execFileSync('mcopy', ['-i', dosImage, library, '::/DOCS/DEEP/LIBRARY.A']);
    execFileSync('mcopy', ['-i', dosImage, text, '::/AFTER.TXT']);
    execFileSync('mmd', ['-i', dosImage, '::/LONG']);
    for (let index = 0; index < 13; index++) {
      execFileSync('mcopy', ['-i', dosImage, text, `::/LONG/FILL${index}.TXT`]);
    }
    execFileSync('mcopy', ['-i', dosImage, text, '::/LONG/' + longName]);
    execFileSync('mcopy', ['-i', dosImage, text, '::/LONG/' + damagedName]);
    execFileSync('mmd', ['-i', dosImage, longDirectory.replace('/mnt/dos', '::')]);
    execFileSync('mcopy', ['-i', dosImage, text, longDirectory.replace('/mnt/dos', '::') + '/Agenda Draft.txt']);
    execFileSync('mcopy', ['-i', dosImage, text, '::/LONG/Project A.txt']);
    execFileSync('mcopy', ['-i', dosImage, text, '::/' + wideName]);
    execFileSync('mmd', ['-i', dosImage, '::/OVERSIZE']);
    execFileSync('mcopy', ['-i', dosImage, text, '::/OVERSIZE/' + wideName]);
    execFileSync('mcopy', ['-i', dosImage, text, '::/OVERSIZE/FOUND.TXT']);
    const nearLimit = '::/OVERSIZE/' + nearLimitDirectory;
    execFileSync('mmd', ['-i', dosImage, nearLimit]);
    execFileSync('mcopy', ['-i', dosImage, text, nearLimit + '/' + wideName]);
    execFileSync('mcopy', ['-i', dosImage, text, nearLimit + '/GO.T']);
    const image = join(scratch, 'cf-image.bin');
    const note = join(scratch, 'usage.txt');
    const imageFd = openSync(image, 'wx');
    ftruncateSync(imageFd, cfImageBytes);
    closeSync(imageFd);
    writeFileSync(note, small);
    execFileSync('mmd', ['-i', dosImage, '::/MOUNT']);
    execFileSync('mcopy', ['-i', dosImage, note, '::/MOUNT/Archive notes.txt']);
    execFileSync('mmd', ['-i', dosImage, '::/USAGE']);
    execFileSync('mcopy', ['-i', dosImage, image, '::/USAGE/IMAGE.BIN']);
    execFileSync('mcopy', ['-i', dosImage, note, '::/USAGE/NOTE.TXT']);
  }

  const dos = readFileSync(dosImage);
  const clusterBytes = dos[13] * bytesPerSector;
  const fatStart = dos.readUInt16LE(14) * bytesPerSector;
  const fatBytes = dos.readUInt16LE(22) * bytesPerSector;
  const copies = dos[16];
  const directory = fatStart + copies * fatBytes;
  const dataStart = directory + dos.readUInt16LE(17) * 32;
  if (split) {
    const short = dos.indexOf('BUILDN~1TXT', dataStart);
    assert.ok(short >= dataStart && short % bytesPerSector === 64, short);
    assert.equal(dos[short - 96], 0x43);
    const damaged = dos.indexOf('DAMAGE~1TXT', dataStart);
    assert.ok(damaged >= dataStart && dos[damaged - 32 + 11] === 0x0f, damaged);
    dos[damaged - 32 + 13] ^= 1;
  }
  const entry = dos.indexOf('BIG     BIN', directory);
  assert.ok(entry >= directory && entry < dataStart);
  function setMtime(name, year, month, day, hour, minute, second) {
    const offset = dos.indexOf(name, directory);
    assert.ok(offset >= directory && offset < dataStart, name);
    dos.writeUInt16LE((hour << 11) | (minute << 5) | (second / 2), offset + 22);
    dos.writeUInt16LE(((year - 1980) << 9) | (month << 5) | day, offset + 24);
  }
  setMtime('BIG     BIN', 2025, 2, 3, 4, 5, 28);
  setMtime('DOCS       ', 2024, 1, 2, 12, 34, 46);
  if (split) setMtime('AFTER   TXT', 2025, 2, 3, 4, 5, 30);
  const first = dos.readUInt16LE(entry + 26);
  const second = dos.readUInt16LE(fatStart + 2 * first);
  const third = dos.readUInt16LE(fatStart + 2 * second);
  const relocated = 0x7000;
  assert.equal(dos.readUInt16LE(fatStart + 2 * relocated), 0);

  // Force a non-sequential chain and poison the original physical sector.
  const oldOffset = dataStart + clusterBytes * (second - 2);
  const newOffset = dataStart + clusterBytes * (relocated - 2);
  dos.copy(dos, newOffset, oldOffset, oldOffset + clusterBytes);
  dos.fill(0x5a, oldOffset, oldOffset + clusterBytes);
  for (let copy = 0; copy < copies; copy++) {
    const base = fatStart + copy * fatBytes;
    dos.writeUInt16LE(relocated, base + 2 * first);
    dos.writeUInt16LE(third, base + 2 * relocated);
    dos.writeUInt16LE(0, base + 2 * second);
  }
  return { dos, fatStart, first };
}

async function boot(check, memory = '1M') {
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', memory, '-boot', 'a', '-no-reboot',
    '-drive', 'file=' + floppy + ',if=floppy,format=raw,readonly=on',
    '-drive', 'file=' + disk + ',if=ide,index=0,format=raw',
    '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  const closed = once(guest, 'close');
  let output = '';
  guest.stdout.on('data', (bytes) => { output += bytes.toString('latin1'); });
  async function expect(fragment, prompt = true) {
    const deadline = Date.now() + 16000;
    while (guest.exitCode === null && Date.now() < deadline) {
      if (output.includes(fragment) && (!prompt || output.endsWith('at286% '))) return;
      await pause(20);
    }
    throw new Error('Waiting for ' + JSON.stringify(fragment.slice(0, 64)) +
      ' on the AT console. Received ' + JSON.stringify(output.slice(-640)));
  }
  try {
    await expect('CF snapshots mounted');
    return await check(async (line, result, prompt) => {
      output = '';
      guest.stdin.write(line + '\r');
      await expect(result, prompt);
      return output;
    }, async (key, result, prompt) => {
      output = '';
      guest.stdin.write(key);
      await expect(result, prompt);
    });
  } finally {
    guest.kill();
    await closed;
  }
}

try {
  const { dos, fatStart, first } = fixture();
  const kernel = split ? 'build/286ATCF-SPLIT.COM' : 'build/286ATCF.COM';
  const listing = split ? 'build/kernel-at-cf-split.lst' : 'build/kernel-at-cf.lst';
  const shell = split ? ['build/shell-at-cf-split.bin'] : [];
  execFileSync(process.execPath, ['tools/mkbuilddisk.mjs', '--cf', partition,
    kernel, listing, ...shell]);
  execFileSync(nasm, ['-f', 'bin', `-DCOM_PAYLOAD="${kernel}"`, '-o', floppy, 'src/boot-test.asm']);
  const bsd = readFileSync(partition);
  const mbr = Buffer.alloc(bytesPerSector);
  mbr[446] = 0x80;
  mbr[450] = 0x0e;
  mbr.writeUInt32LE(dosStart, 454);
  mbr.writeUInt32LE(dosSectors, 458);
  mbr[466] = 0xda;
  mbr.writeUInt32LE(bsdStart, 470);
  mbr.writeUInt32LE(bsd.length / bytesPerSector, 474);
  mbr.writeUInt16LE(0xaa55, 510);
  const fd = openSync(disk, 'wx+');
  try {
    ftruncateSync(fd, bsdStart * bytesPerSector + bsd.length);
    writeSync(fd, mbr, 0, mbr.length, 0);
    writeSync(fd, bsd, 0, bsd.length, bsdStart * bytesPerSector);
    writeDos(dos);
    if (split) {
      await prepareFatExecutable(dos);
      const manifest = join(scratch, 'fat.mk');
      writeFileSync(manifest, '/spool/fat-output: /mnt/dos/BIG.BIN\n\thead -c 7 $< > $@\n');
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'fat.mk', manifest]);
      await boot(async (command) => {
        const prompt = 'at286% ';
        const make = 'make -f /spool/fat.mk /spool/fat-output';
        const recipe = 'head -c 7 /mnt/dos/BIG.BIN > /spool/fat-output';
        await command('mount_msdos', 'Mounted primary FAT16 partition');
      const table = [
        'Part Boot Type Start Sectors',
        `1 * 0x0e ${dosStart} ${dosSectors}`,
        `2 - 0xda ${bsdStart} ${bsd.length / bytesPerSector}`,
        '3 - 0x00 0 0', '4 - 0x00 0 0', '',
      ].join('\r\n');
      await command('diskctl partitions', table);
      await command('diskctl partitions > /tmp/mbr-table', prompt);
      await command('cat /tmp/mbr-table', table);
      const after = Buffer.alloc(bytesPerSector);
      assert.equal(readSync(fd, after, 0, after.length, 0), after.length);
      assert.deepEqual(after, mbr);
      console.log('Passed: diskctl reports all primary MBR slots with full sector numbers and leaves the MBR intact.');
        await command('date 2502030406.00', '2025-02-03 04:06:');
        await command(make, '\r\n' + recipe + '\r\n');
        await command(make, '/spool/fat-output is up to date.');
        await command('date 2502030404.00', '2025-02-03 04:04:');
        await command('touch /spool/fat-output', prompt);
        await command('date 2502030406.00', '2025-02-03 04:06:');
        await command(make, '\r\n' + recipe + '\r\n');
        await command('wc -c /spool/fat-output', '\r\n7 /spool/fat-output\r\n');
        await command('rm /spool/fat-output', prompt);
        await command('rm /spool/fat.mk', prompt);
      });
      console.log('Passed: make compares FAT16 prerequisites with CF output timestamps and rebuilds only when needed.');
    }
    if (split) {
      await boot(async (command) => {
        await command('srcmount', 'Mounted read-only /usr/src overlay');
        await command('cc -o /spool/dd /usr/src/ports/extra/dd-cf.c', 'cc: wrote /spool/dd');
        const blockDigest = createHash('md5').update(large.subarray(65536, 69632)).digest('hex');
        await command('/spool/dd if=/mnt/dos/BIG.BIN bs=4k skip=16 count=1 status=none | md5',
          '\r\n' + blockDigest + '\r\n');
        const records = Math.floor(large.length / 16384) + '+' + Number(large.length % 16384 !== 0);
        await command('/spool/dd if=/mnt/dos/BIG.BIN of=/dev/null bs=16k',
          `\r\n${records} records in\r\n${records} records out\r\n${large.length} bytes transferred\r\n`);
        const padded = Buffer.alloc(2048);
        large.copy(padded, 0, 1024, 2300);
        const paddedDigest = createHash('md5').update(padded).digest('hex');
        await command('head -c 2300 /mnt/dos/BIG.BIN | /spool/dd bs=1k skip=1 conv=sync status=none | md5',
          '\r\n' + paddedDigest + '\r\n');
        await command('rm /spool/dd', 'at286% ');
      }, '4M');
      console.log('Passed: dd counts 16 KiB records, pads short pipe input, and seeks past 64 KiB in large blocks.');
    }

    await boot(async (command, key) => {
      if (split) {
        await command('dmesg', 'msdosfs on /mnt/dos (read-only)');
        await command('cat /mnt/dos/DOCS/HELLO.TXT', small);
      }
      await command('mount_msdos', 'Mounted primary FAT16 partition');
      if (split) {
        await checkFatDf(command, dos, fatStart);
        await command('srcmount', 'Mounted read-only /usr/src overlay');
        await command('cc -o /spool/du /usr/src/ports/extra/du.c', 'cc: wrote /spool/du');
        const sectors = Math.ceil(cfImageBytes / bytesPerSector);
        const usage = await command('/spool/du -a /mnt/dos/USAGE', '\r\n' + (sectors + 1) + '\t/mnt/dos/USAGE\r\n');
        assert.ok(usage.includes('\r\n' + sectors + '\t/mnt/dos/USAGE/IMAGE.BIN\r\n'), usage);
        assert.ok(usage.includes('\r\n1\t/mnt/dos/USAGE/NOTE.TXT\r\n'), usage);
        await command('/spool/du -k /mnt/dos/USAGE/IMAGE.BIN', '\r\n' + Math.ceil(sectors / 2) + '\t/mnt/dos/USAGE/IMAGE.BIN\r\n');
        await command('/spool/du -sk /mnt/dos/USAGE', '\r\n' + Math.ceil((sectors + 1) / 2) + '\t/mnt/dos/USAGE\r\n');
        const human = await command('/spool/du -ah /mnt/dos/USAGE', '\r\n24M\t/mnt/dos/USAGE\r\n');
        assert.ok(human.includes('\r\n24M\t/mnt/dos/USAGE/IMAGE.BIN\r\n'), human);
        assert.match(human, /\r\n512B\t\/mnt\/dos\/USAGE\//);
        await command('/spool/du -kh /mnt/dos/BIG.BIN', '\r\n69K\t/mnt/dos/BIG.BIN\r\n');
        await command('/spool/du -hk /mnt/dos/BIG.BIN', '\r\n69\t/mnt/dos/BIG.BIN\r\n');
        const total = sectors + 1 + Math.ceil(large.length / bytesPerSector);
        await command('/spool/du -ck /mnt/dos/USAGE /mnt/dos/BIG.BIN',
          '\r\n' + Math.ceil(total / 2) + '\ttotal\r\n');
        const mounts = await command('/spool/du -sx /mnt /mnt/./dos/USAGE',
          '\r\n' + (sectors + 1) + '\t/mnt/./dos/USAGE\r\n');
        assert.ok(mounts.includes('\r\n0\t/mnt\r\n'), mounts);
        await command('echo $?', '\r\n0\r\n');
        const depth = await command('/spool/du -x -d 1 -- /mnt', '\r\n0\t/mnt\r\n');
        assert.ok(!depth.includes('\t/mnt/dos'), depth);
        const partial = await command('/spool/du -a /mnt/dos/OVERSIZE', 'at286% ');
        const fixtureBlocks = Math.ceil(cutText.length / bytesPerSector);
        assert.ok(partial.includes(`\r\n${fixtureBlocks}\t/mnt/dos/OVERSIZE/FOUND.TXT\r\n`), partial);
        assert.ok(partial.includes(`\r\n${fixtureBlocks}\t/mnt/dos/OVERSIZE/${nearLimitDirectory}/GO.T\r\n`), partial);
        assert.ok(partial.includes('\r\ndu: cannot read or total /mnt/dos/OVERSIZE\r\n'), partial);
        assert.ok(partial.includes(`\r\n${2 * fixtureBlocks}\t/mnt/dos/OVERSIZE\r\n`), partial);
        await command('echo $?', '\r\n1\r\n');
        await command('rm /spool/du', 'at286% ');
        console.log('Passed: du totals large FAT16 images, honors mount boundaries, and continues past overlong paths.');
        await command('cc -o /spool/nl /usr/src/ports/extra/nl.c', 'cc: wrote /spool/nl');
        const numberPages = '/spool/nl -ha -ba -fa -w2 -nrz -v4 -i2 -s:';
        const pageFile = '/mnt/dos/DOCS/PAGE.NL';
        await command(numberPages + ' ' + pageFile,
          '\r\n04:Header\r\n06:Body\r\n08:Footer\r\n04:New body\r\n06:New footer\r\n04:Footer only\r\n04:Next header\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command(numberPages + ' -p < ' + pageFile,
          '\r\n04:Header\r\n06:Body\r\n08:Footer\r\n10:New body\r\n12:New footer\r\n14:Footer only\r\n16:Next header\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/nl', 'at286% ');
        console.log('Passed: native nl continues across sections and restarts at page boundaries unless -p is set.');
        await command('cc -o /spool/pax /usr/src/ports/extra/pax.c', 'cc: wrote /spool/pax');
        await command('cc -o /spool/tar /usr/src/ports/extra/tar.c', 'cc: wrote /spool/tar');
        await command('/spool/pax -w -X /mnt /mnt/dos/MOUNT > /spool/mount.tar', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        const archive = await command('/spool/tar -tf /spool/mount.tar',
          '\r\nmnt\r\nmnt/dos\r\nmnt/dos/MOUNT\r\nmnt/dos/MOUNT/Archive notes.txt\r\n');
        assert.doesNotMatch(archive, /mnt\/dos\/(DOCS|USAGE)/);
        await command('/spool/pax -wXf /spool/mount.tar /mnt /mnt/dos/MOUNT', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('/spool/tar -xOf /spool/mount.tar "mnt/dos/MOUNT/Archive notes.txt"', small);
        await command('echo $?', '\r\n0\r\n');
        const encodedMount = await command('uuencode /spool/mount.tar MOUNT.TAR', '\r\nend\r\n');
        const mountArchive = decodeUu(encodedMount, 'MOUNT.TAR');
        const mountPath = join(scratch, 'mount.tar');
        writeFileSync(mountPath, mountArchive);
        assert.deepEqual(mountArchive.subarray(-1024), Buffer.alloc(1024));
        assert.equal(execFileSync('tar', ['-xOf', mountPath, 'mnt/dos/MOUNT/Archive notes.txt'],
          { encoding: 'ascii' }), small);
        await command('cp /spool/mount.tar /spool/keep.tar', 'at286% ');
        await command('/spool/pax -wf /spool/mount.tar /mnt/dos/MISSING', 'pax: cannot archive /mnt/dos/MISSING');
        await command('echo $?', '\r\n1\r\n');
        await command('cmp -s /spool/mount.tar /spool/keep.tar', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        const afterPax = await command('ls -1a /spool', 'at286% ');
        assert.doesNotMatch(afterPax, /\r\n\.[tp][a-p]{4}\r\n/);
        await command('cc -o /spool/mtree /usr/src/ports/extra/mtree.c', 'cc: wrote /spool/mtree');
        await command('/spool/mtree -c -p /mnt/dos/MOUNT',
          '\r\n. type=dir\r\nArchive\\040notes.txt type=file size=' + small.length + '\r\n..\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/pax /spool/tar /spool/mount.tar /spool/keep.tar /spool/mtree', 'at286% ');
        console.log('Passed: pax stays on each operand filesystem and mtree reads complete FAT16 names.');
        await command('file -b /mnt/dos/DOCS/HELLO.TXT /mnt/dos/DOCS/EXEC.BIN',
          '\r\ntext\r\n286BSD native i286 executable\r\n');
        await command('file -b /mnt/dos/DOCS/DOS.EXE /mnt/dos/DOCS/SHORT.EXE',
          '\r\nDOS MZ executable\r\nbinary data\r\n');
        for (const [name, , description] of mediaFiles) {
          await command('file -b /mnt/dos/TYPES/' + name, '\r\n' + description + '\r\n');
        }
        console.log('Passed: file recognizes media signatures and distinguishes short headers and text prefixes.');
        await command('write /root/dos-exe.c int main(void){return execl("/mnt/dos/DOCS/EXEC.BIN","exec","fat",0);}', 'at286% ');
        await command('cc /root/dos-exe.c', 'bytes of 80286 code');
        await command('./a.out', '\r\nFAT replacement\r\n');
        await command('echo $?', '\r\n78\r\n');
        await command('rm /root/dos-exe.c', 'at286% ');
        console.log('Passed: execl loads a multi-sector FAT16 program while preserving the read-only DOS partition.');
      }
      if (split) {
        await checkDirectoryEntries(command);
        await command('cc -o /spool/join /usr/src/ports/extra/join.c', 'cc: wrote /spool/join');
        await command('write /spool/join-left 111 left-one', 'at286% ');
        await command('append /spool/join-left 111 left-two', 'at286% ');
        await command('cat /spool/join-left | /spool/join - /mnt/dos/DOCS/JOIN.TXT',
          '\r\n111 left-one first-crosses-64k\r\n111 left-one last\r\n' +
          '111 left-two first-crosses-64k\r\n111 left-two last\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/join /spool/join-left', 'at286% ');
        console.log('Passed: join replays duplicate FAT16 records across 64 KiB with CRLF and a partial last line.');
        await command('test -r /mnt/dos/BIG.BIN && test ! -w /mnt/dos/BIG.BIN && test ! -w /mnt/dos && echo read-only',
          '\r\nread-only\r\n');
        const found = await command(list + ' /mnt/dos/LONG', '\r\n' + longName + '\r\n');
        assert.ok(found.includes('\r\nDAMAGE~1.TXT\r\n') && found.includes('\r\nConference Archive\r\n'), found);
        assert.ok(!found.includes(damagedName), found);
        await command('cat ' + longPath.toLowerCase(), terminalCutText);
        await command('cat /mnt/dos/LONG/BUILDN~1.TXT', terminalCutText);
        await command('cat /mnt/dos/LONG/' + damagedName, 'No such file');
        await command('cat /mnt/dos/LONG/DAMAGE~1.TXT', terminalCutText);
        await command('cat /mnt/dos/LONG/Project A.txt', terminalCutText);
        await command('cat /mnt/dos/' + wideName, terminalCutText);
        await command('cat < "' + longDirectory + '/Agenda Draft.txt"', terminalCutText);
        await command('find /mnt/dos/LONG -name "Agenda*"', '\r\n' + longDirectory + '/Agenda Draft.txt\r\n');
        await command('find /mnt/dos/LONG -type f -name "Agenda*" -print0 > /spool/agenda-names', 'at286% ');
        const encoded = await command('uuencode /spool/agenda-names AGENDA', '\r\nend\r\n');
        assert.deepEqual(decodeUu(encoded, 'AGENDA'), Buffer.from(longDirectory + '/Agenda Draft.txt\0'));
        await command('rm /spool/agenda-names', 'at286% ');
        console.log('Passed: FAT16 long names cross sectors, keep their aliases, and fall back on a damaged checksum.');
      }
      await command('mount', 'msdosfs on /mnt/dos (read-only)');
      const rootListing = await command(list + ' /', '\r\nmnt\r\n');
      assert.doesNotMatch(rootListing, /\r\ndos\r\n/);
      await command(list + ' /mnt', '\r\ndos\r\n');
      if (split) {
        await command('date 2503010000.00', '2025-03-01 00:00:');
        await command('ls -l /mnt/dos', '70000 Feb  3 04:05 BIG.BIN');
        await command('ls -l /mnt/dos/BIG.BIN', '70000 Feb  3 04:05 /mnt/dos/BIG.BIN');
        await command('ls -lh /mnt/dos/BIG.BIN', '68K Feb  3 04:05 /mnt/dos/BIG.BIN');
        await command('ls -ld /mnt/dos/DOCS', 'Jan  2  2024 /mnt/dos/DOCS');
        const paths = ['/bin/ls', '/mnt/dos/BIG.BIN', '/mnt/dos/DOCS'];
        for (const flags of ['-ld', '-ldh', '-ldT']) {
          const listing = await command('ls ' + flags + ' ' + paths.join(' '), 'at286% ');
          const columns = paths.map(path => {
            const entry = listing.split('\r\n').find(line => /^[d-]/.test(line) && line.endsWith(' ' + path));
            assert.ok(entry, listing);
            return entry.length - path.length;
          });
          assert.equal(new Set(columns).size, 1, listing);
        }
        await command('ls -lT /mnt/dos/BIG.BIN', '70000 Feb  3 04:05:28 2025 /mnt/dos/BIG.BIN');
        await command("date -r /mnt/dos/BIG.BIN '+%F %T %s'", '\r\n2025-02-03 04:05:28 1738555528\r\n');
        await command('ls -Tld /mnt/dos/DOCS', 'Jan  2 12:34:46 2024 /mnt/dos/DOCS');
        await command('touch -r /mnt/dos/BIG.BIN /spool/dos-stamp', 'at286% ');
        await command('ls -lT /spool/dos-stamp', '0 Feb  3 04:05:28 2025 /spool/dos-stamp');
        await command('rm /spool/dos-stamp', 'at286% ');
        const odRows = Array.from({ length: 96 }, (_, row) => {
          const bytes = Array.from({ length: 16 }, (_, col) => {
            const offset = row * 16 + col;
            return offset === 511 ? '04' : offset === 512 ? 'ff' : '00';
          });
          return bytes.join(' ') + ' \r\n';
        });
        const odChecksum = createHash('md5').update(odRows.join('')).digest('hex');
        await command('od -v -An -tx1 "/mnt/dos/DOCS/KEYS.BIN" | md5', '\r\n' + odChecksum + '\r\n');
        await command('echo -n AZ | od -A n -t u1 -', '\r\n65 90 \r\n');
        await command('echo -n ABCDEFGHIJKLMNOPQ | od -Ax -tx1',
          '\r\n0000000  41 42 43 44 45 46 47 48 49 4a 4b 4c 4d 4e 4f 50 \r\n0000010  51 \r\n0000011\r\n');
        await command('echo -n ABCDEFGHIJKLMNOPQ | od -Ao -t u1', '\r\n0000020  81 \r\n0000021\r\n');
        await command('echo -n AZ | od -Ad -t u1 -', '\r\n0000000  65 90 \r\n0000002\r\n');
        await command('head -c 514 /mnt/dos/DOCS/KEYS.BIN | tail -c 4 | od -tu1', '\r\n0 4 255 0 \r\n');
        await command('od -t x2 /mnt/dos/BIG.BIN', 'usage: od');
        await command('echo $?', '\r\n2\r\n');
        console.log('Passed: od reads exact FAT16 bytes across sectors and prints unsigned bytes from a pipe.');
        await command('cc -o /spool/dd /usr/src/ports/extra/dd-cf.c', 'cc: wrote /spool/dd');
        const from = 129 * 512;
        const digest = createHash('md5').update(large.subarray(from, from + 1024)).digest('hex');
        await command('/spool/dd if=/mnt/dos/BIG.BIN bs=512 skip=129 count=2 | md5', '\r\n' + digest + '\r\n');
        const records = Math.floor(large.length / 512) + '+' + Number(large.length % 512 !== 0);
        await command('/spool/dd if=/mnt/dos/BIG.BIN of=/dev/null bs=512',
          `\r\n${records} records in\r\n${records} records out\r\n${large.length} bytes transferred\r\n`);
        await command('/spool/dd if=/mnt/dos/BIG.BIN of=/dev/null bs=16k', 'dd: insufficient memory');
        await command('echo $?', '\r\n1\r\n');
        await command('echo -n abcdefgh | /spool/dd bs=3 skip=1 count=1 status=none', '\r\ndefat286% ');
        await command('rm /spool/dd', 'at286% ');
        console.log('Passed: dd skips pipe input, seeks past 64 KiB on FAT16, and reports low memory for large blocks.');
        await command('test /mnt/dos/AFTER.TXT -nt /mnt/dos/BIG.BIN && echo newer-seconds', '\r\nnewer-seconds\r\n');
        await command('[ /mnt/dos/DOCS -ot /mnt/dos/BIG.BIN ] && echo older-date', '\r\nolder-date\r\n');
        await command('test ! /mnt/dos/DOCS -nt /mnt/dos/DOCS && echo equal-date', '\r\nequal-date\r\n');
        await command('test ! /mnt/dos/BIG.BIN -nt /mnt/dos/absent && echo missing-date', '\r\nmissing-date\r\n');
        await command('test ! /mnt/dos/BIG.BIN -nt /etc/passwd && echo no-stock-date', '\r\nno-stock-date\r\n');
        await command('ls -1fS /mnt/dos', '\r\n.\r\n..\r\nDOCS\r\nBIG.BIN\r\n');
        assert.match(await command('ls -1fA /mnt/dos', '\r\nDOCS\r\nBIG.BIN\r\n'),
          /^ls -1fA \/mnt\/dos\r\nDOCS\r\nBIG\.BIN\r\n/);
        assert.match(await command('ls -1S /mnt/dos', '\r\nBIG.BIN\r\n'), /^ls -1S \/mnt\/dos\r\nBIG\.BIN\r\n/);
        const sortedNames = output => output.split('\r\n').filter(name => ['BIG.BIN', 'DOCS'].includes(name));
        assert.deepEqual(sortedNames(await command('ls -1t /mnt/dos', 'BIG.BIN')), ['BIG.BIN', 'DOCS']);
        assert.deepEqual(sortedNames(await command('ls -1tr /mnt/dos', 'BIG.BIN')), ['DOCS', 'BIG.BIN']);
        console.log('Passed: FAT16 listings show complete timestamps, sort by 32-bit size or time, and preserve storage order with -f.');
      } else {
        await command('ls -l /mnt/dos', '70000 BIG.BIN');
      }
      await command('cd /mnt/dos/docs', 'at286% ');
      await command('pwd', '\r\n/mnt/dos/docs\r\n');
      await command(list, '\r\nHELLO.TXT\r\n');
      const files = await command('browse', 'Enter Open', false);
      assert.ok(files.includes('> HELLO.TXT') && files.includes('  PAGES.TXT'));
      await key('q', 'at286% ');
      await command('cat hello.txt', small);
      await command('cp hello.txt /tmp/intro', 'at286% ');
      await command('cat /tmp/intro', small);
      await command('mkdir /root/copydir', 'at286% ');
      await command('cp hello.txt /root/copydir/', 'at286% ');
      await command('cat /root/copydir/hello.txt', small);
      await command('mv /root/copydir/hello.txt /root', 'at286% ');
      await command('cat /root/hello.txt', small);
      await command('rm /root/hello.txt', 'at286% ');
      await command('rmdir /root/copydir', 'at286% ');
      await command('cat ../big.bin', large.toString('latin1'));
      const checksum = execFileSync('cksum', [join(scratch, 'big.bin')], { encoding: 'utf8' })
        .trim().split(/\s+/, 2).join(' ');
      await command('cksum /mnt/dos/BIG.BIN', checksum + ' /mnt/dos/BIG.BIN');
      if (split) {
        await command('ar t deep/library.a', '\r\nlarge.o\r\ntail.o\r\n');
        const arDigest = createHash('md5').update(arTail).digest('hex');
        await command('ar p deep/library.a tail.o | md5', '\r\n' + arDigest + '\r\n');
        console.log('Passed: ar reads a FAT16 archive member beyond a single preceding 70000-byte member.');
        const runs = '/mnt/dos/DOCS/RUNS.BIN';
        const output = await command(`strings -afo -n 5 ${runs} "/mnt/dos/DOCS/HELLO.TXT"`, '66000 AFTER 64K');
        assert.ok(output.includes('\r\n' + runs + ': 510 ' + 'L'.repeat(520) + '\r\n'), output);
        assert.ok(output.includes('\r\n' + runs + ': 65534 CROSSED\t64K\r\n'), output);
        assert.ok(output.includes('\r\n' + runs + ': 66000 AFTER 64K\r\n'), output);
        assert.ok(output.includes('\r\n/mnt/dos/DOCS/HELLO.TXT: 0 '), output);
        assert.ok(!output.includes('tiny'), output);
        const limited = await command('strings -n256 ' + runs, '\r\n' + 'L'.repeat(520) + '\r\n');
        assert.ok(!limited.includes('CROSSED'), limited);
        await command('strings -n 257 ' + runs, 'usage: strings');
        await command('echo $?', '\r\n2\r\n');
        await command('strings -o < /mnt/dos/DOCS/PIPE.BIN', '\r\n1022 piped text\r\n');
        await command('cat /mnt/dos/DOCS/PIPE.BIN | strings -o -', '\r\n1022 piped text\r\n');
        await command('echo short buffer | strings -f', '\r\nstdin: short buffer\r\n');
        console.log('Passed: strings reads files and pipes across blocks and reports decimal offsets beyond 64 KiB.');
        await command('srcmount', 'Mounted read-only /usr/src overlay');
        await command('cc -o /spool/hd /usr/src/ports/extra/hd.c', 'cc: wrote /spool/hd');
        const hex = await command('/spool/hd hex.bin', '\r\n00011170\r\n');
        assert.match(hex, /\r\n\*\r\n00011000  a5 /);
        await command('/spool/hd -s 69632 -n 1 hex.bin', '|.|\r\n00011001\r\n');
        await command('od -An -tx1 -j69632 -N2 hex.bin', '\r\na5 00 \r\n');
        await command('echo -n abc | od -An -tx1 -j1 -N1', '\r\n62 \r\n');
        await command('od -j70001 hex.bin', '\r\nod: skip past end of input\r\n');
        await command('echo $?', '\r\n1\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/hd', 'at286% ');
        console.log('Passed: native hd reads FAT16 binary bytes and carries its hexadecimal offset past 64 KiB.');
        await command('cc -o /spool/split /usr/src/ports/extra/split.c', 'cc: wrote /spool/split');
        await command('/spool/split -b31k ../big.bin "/spool/part "', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        for (const [part, name] of ['aa', 'ab', 'ac'].entries()) {
          const piece = `/spool/part ${name}`;
          const digest = createHash('md5').update(large.subarray(part * 31744, (part + 1) * 31744)).digest('hex');
          await command(`md5 -q "${piece}"`, digest);
          await command(`rm "${piece}"`, 'at286% ');
        }
        await command('/spool/split -l1 ../big.bin /spool/oversize-', 'split: input or output error');
        await command('test -f /spool/oversize-aa', 'at286% ');
        await command('echo $?', '\r\n1\r\n');
        await command('rm /spool/split', 'at286% ');
        console.log('Passed: native split copies FAT16 data past 64 KiB and cleans up an oversized output piece.');
      }
      const reads = async () => {
        const output = await command('diskctl io', 'I/O errors');
        return Number(output.match(/wdc0: (\d+) sectors read/)[1]);
      };
      if (split) {
        const before = await reads();
        await command('wc -c ../big.bin', '\r\n70000 ../big.bin\r\n');
        const afterBytes = await reads();
        const byteReads = afterBytes - before;
        await command('wc -lc ../big.bin', '\r\n0 70000 ../big.bin\r\n');
        const scanReads = await reads() - afterBytes;
        assert.ok(scanReads - byteReads >= 100,
          'wc -c used ' + byteReads + ' ATA reads; scanning used ' + scanReads);
        assert.ok(scanReads - byteReads <= Math.ceil(large.length / bytesPerSector) + 20,
          'FAT cluster links forced extra ATA reads during the sequential scan: ' + scanReads);
        await command('wc -l pages.txt', '\r\n90 pages.txt\r\n');
        await command('wc word.dat', '\r\n1 5 14 word.dat\r\n');
        await command('exec 3<../big.bin', 'at286% ');
        await command('head -c 1 <&3 | od -t x1', '\r\n21 \r\n');
        await command('wc -c <&3', '\r\n69999\r\n');
        await command('wc -c <&3', '\r\n0\r\n');
        await command('exec 3<&-', 'at286% ');
        console.log('Passed: wc used ' + byteReads + ' ATA reads for the size and ' + scanReads +
          ' for the line scan of a 70,000-byte FAT file, and consumed inherited input.');
      }
      await command('wc ../big.bin', '\r\n0 1 70000 ../big.bin\r\n');
      if (split) {
        const [first, second] = cmpPositions;
        const before = await reads();
        await command('cmp ../big.bin changed.bin', '\r\n../big.bin changed.bin differ: byte 65541, line 1\r\n');
        await command('echo $?', '\r\n1\r\n');
        const scanned = await reads();
        await command('cmp ../big.bin changed.bin 65536 0x10000', '\r\n../big.bin changed.bin differ: byte 5, line 1\r\n');
        await command('echo $?', '\r\n1\r\n');
        const sought = await reads();
        assert.ok((scanned - before) - (sought - scanned) >= 200, 'cmp read the skipped FAT prefix');
        await command(`cmp -s ../big.bin changed.bin ${second + 1} ${second + 1}`, 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cmp ../big.bin changed.bin 70000 70001', '\r\ncmp: EOF on changed.bin\r\n');
        await command('echo $?', '\r\n1\r\n');
        const octal = (index) => large[index].toString(8).padStart(3, '0');
        await command('cmp -l ../big.bin changed.bin',
          '\r\n' + (first + 1) + ' ' + octal(first) + ' 000\r\n' +
          (second + 1) + ' ' + octal(second) + ' 377\r\n');
        await command('echo $?', '\r\n1\r\n');
        await command('cmp -s - ../big.bin < ../big.bin', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cat sized.bin | cmp -s sized.bin -', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        console.log('Passed: cmp used ' + (sought - scanned) + ' ATA reads when seeking past 64 KiB, down from ' +
          (scanned - before) + ' when scanning the prefixes, and reads redirected and spilled standard input.');
        const script = await command('sh steps.sh', '\r\nfat-script-finished\r\n');
        assert.ok(script.includes('70000 /mnt/dos/BIG.BIN\r\n' + small), script.slice(-500));
        assert.match(script, /\r\nfirst\r\nsecond\r\nfat-script-finished\r\n/);
        const bad = await command('sh bad.sh', 'sh: bad script line or disk read');
        assert.ok(!bad.includes('should-not-run'), bad);
        await command('echo $?', '\r\n1\r\n');
        console.log('Passed: shell scripts stream and rewind on FAT16 while running other disk commands.');
        await command('wc -c < ../big.bin', '\r\n70000\r\n');
        await command('cksum < ../big.bin', '\r\n' + checksum + '\r\n');
        const digest = createHash('md5').update(large).digest('hex');
        await command('md5 -q < ../big.bin', '\r\n' + digest + '\r\n');
        await command('head -n 2 < pages.txt', '\r\nFAT page line 1\r\nFAT page line 2\r\n');
        await command('grep -n 90 < pages.txt | grep 90', '\r\n90:FAT page line 90\r\n');
        await command('cat < sized.bin > /spool/from-input', 'at286% ');
        await command('cmp -s sized.bin /spool/from-input', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/from-input', 'at286% ');
        const upper = join(scratch, 'upper.bin');
        writeFileSync(upper, Buffer.from(boundary.toString('latin1').toUpperCase(), 'latin1'));
        const upperSum = execFileSync('cksum', [upper], { encoding: 'utf8' }).trim().split(/\s+/, 2).join(' ');
        await command('tr a-z A-Z < sized.bin | tee "/spool/upper file" | cksum', '\r\n' + upperSum + '\r\n');
        await command('cksum /spool/upper file', upperSum + ' /spool/upper file');
        await command('tee "/spool/upper file" < "/spool/upper file"', 'tee: input and output are the same file');
        await command('tee -a "/spool/upper file" < ../big.bin', 'tee: output exceeds the 65535-byte spool limit');
        await command('cksum /spool/upper file', upperSum + ' /spool/upper file');
        await command('rm /spool/upper file', 'at286% ');
        await command('tee /spool/tee-pages < pages.txt > /dev/null', 'at286% ');
        await command('tee -a /spool/tee-pages < pages.txt > /dev/null', 'at286% ');
        await command('cat /spool/tee-pages', pages + pages);
        await command('rm /spool/tee-pages', 'at286% ');
        await command('tee /spool/tee-root < /etc/services > /dev/null', 'at286% ');
        await command('cmp -s /etc/services /spool/tee-root', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/tee-root', 'at286% ');
        console.log('Passed: tr and tee stream exact output through multiple CF pipe stages.');
        await command('sed s/old/new/g < edits.txt', '\r\n' + editText.replaceAll('old', 'new'));
        await command("sed 's|old|<&>|g' < edits.txt", '\r\n' + editText.replaceAll('old', '<old>'));
        await command("sed -n '70001,70003p' runs.dat", '\r\nedge\r\nedge\r\nfinalat286% ');
        await command("sed '1,70001d' runs.dat", '\r\nedge\r\nfinalat286% ');
        await command("sed -n '4294967295p' runs.dat", 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command("sed -n '4294967296p' runs.dat", 'usage: sed');
        await command("sed -n '70002,70001p' runs.dat", '\r\nedge\r\nat286% ');
        await command('sed s/old/new/ < edits.txt', '\r\nnew ' + 'x'.repeat(507) + 'old old\r\nnew old\r\n');
        await command('cut -c 1-7 < cuts.txt', '\r\nxxxxxxx\r\nleft\rri\r\n\r\nend\r\n');
        await command('cut -d r -s -f 2 < cuts.txt', '\r\night\r\n');
        await command('cut -f1 ../big.bin', 'cut: field input line exceeds 6384 bytes');
        const cutCommand = 'cut -c 65534-65535 < ../big.bin';
        const columns = large.subarray(65533, 65535).toString('latin1');
        assert.equal(await command(cutCommand, '\r\n' + columns + '\r\n'), cutCommand + '\r\n' + columns + '\r\nat286% ');
        await command('cat pages.txt | sed s/line/row/g | cut -c 5-9 | grep -c page', '\r\n90\r\n');
        console.log('Passed: sed matches across FAT16 sectors and cut streams long lines and CRLF input.');
        await command('sort -ru < pages.txt | head -n 2', '\r\nFAT page line 90\r\nFAT page line 9\r\n');
        await command('sort < ../big.bin', 'sort: cannot read input or input exceeds 6384 bytes');
        await command('echo $?', '\r\n1\r\n');
        await command('uniq -c < runs.dat', '\r\n70000 \r\n   2 edge\r\n   1 final\r\n');
        await command('uniq -u runs.dat', '\r\nfinal\r\nat286% ');
        await command('head -n 2000 runs.dat | uniq -c', '\r\n2000 \r\n');
        await command('uniq -c "' + longPath + '"', '\r\n   1 ' + 'x'.repeat(511) + '\r\n');
        await command('uniq long.dat', 'uniq: line exceeds 1536 bytes');
        await command('echo $?', '\r\n2\r\n');
        console.log('Passed: uniq counts groups over 65535 lines, reads spilled pipes, and rejects overlong lines.');
        await command('rev "' + longPath + '" | head -n 1', '\r\n' + 'x'.repeat(511) + '\r\n');
        await command('rev < cross.txt | head -n 1', '\r\nelDeeN' + 'x'.repeat(509) + '\r\n');
        await command('cat pages.txt | rev | grep -c enil', '\r\n90\r\n');
        await command('rev < ../big.bin', 'rev: input line too long');
        await command('echo $?', '\r\n2\r\n');
        console.log('Passed: rev handles quoted FAT paths, reverses lines across CF sectors, and reads spilled pipelines.');
        await command('tail -n 3 < runs.dat', '\r\nedge\r\nedge\r\nfinalat286% ');
        await command('tail -n 2 "cat mix.txt" | wc -c', '\r\n6002\r\n');
        await command('head -n 1 "cat mix.txt" | wc -c', '\r\n511\r\n');
        await command('cat pages.txt | tail -n 2', '\r\nFAT page line 89\r\nFAT page line 90\r\n');
        await command('tail -n 0 runs.dat | wc -c', '\r\n0\r\n');
        await command('tail -n +70002 < runs.dat', '\r\nedge\r\nfinalat286% ');
        await command('cat pages.txt | tail -n +89', '\r\nFAT page line 89\r\nFAT page line 90\r\n');
        await command('tail -n +4294967295 pages.txt | wc -l', '\r\n0\r\n');
        console.log('Passed: tail reads FAT files over 65,535 lines, preserves a final partial line, and reads spilled pipelines.');
        const hash = bytes => createHash('md5').update(bytes).digest('hex');
        await command('tail -c 1296 < ../big.bin | md5', '\r\n' + hash(large.subarray(-1296)) + '\r\n');
        await command('cat sized.bin | tail -c 37 | md5', '\r\n' + hash(boundary.subarray(-37)) + '\r\n');
        const wideTail = 'tail -c 65536 ../big.bin';
        const wideOutput = await command(wideTail, 'at286% ');
        const wideBytes = Buffer.from(wideOutput.slice(wideTail.length + 2, -'at286% '.length), 'latin1');
        assert.equal(wideBytes.length, 65536);
        assert.equal(hash(wideBytes), hash(large.subarray(-65536)));
        await command('tail -c 0 ../big.bin | wc -c', '\r\n0\r\n');
        await command('tail -c +65537 ../big.bin | md5', '\r\n' + hash(large.subarray(65536)) + '\r\n');
        await command('echo abc | tail -c +2', '\r\nbc\r\n');
        await command('echo abc | tail -c 4294967295', '\r\nabc\r\n');
        await command('tail -c 4294967296 ../big.bin', 'usage: head');
        await command('echo $?', '\r\n1\r\n');
        console.log('Passed: tail -c seeks past 64 KiB, returns a 65,536-byte suffix exactly, and rejects count overflow.');
        await command('head -c 1296 < ../big.bin | md5', '\r\n' + hash(large.subarray(0, 1296)) + '\r\n');
        await command('cat sized.bin | head -c 513 | md5', '\r\n' + hash(boundary.subarray(0, 513)) + '\r\n');
        const wideHead = 'head -c 65536 ../big.bin';
        const prefixOutput = await command(wideHead, 'at286% ');
        const prefixBytes = Buffer.from(prefixOutput.slice(wideHead.length + 2, -'at286% '.length), 'latin1');
        assert.equal(prefixBytes.length, 65536);
        assert.deepEqual(prefixBytes, large.subarray(0, 65536));
        await command('head -c 0 ../big.bin | wc -c', '\r\n0\r\n');
        await command('echo abc | head -c 4294967295', '\r\nabc\r\n');
        await command('head -c 4294967296 ../big.bin', 'usage: head');
        await command('echo $?', '\r\n1\r\n');
        console.log('Passed: head -c streams exact binary prefixes from FAT16, spill files, and buffered stdin.');
        await command('exec 3< ../big.bin', 'at286% ');
        await command('head -c 65537 <&3 > /dev/null', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cat <&3 | md5', '\r\n' + hash(large.subarray(65537)) + '\r\n');
        await command('exec 3< ../big.bin', 'at286% ');
        await command('tail -c 128 <&3 | md5', '\r\n' + hash(large.subarray(-128)) + '\r\n');
        await command('exec 3<&-', 'at286% ');
        console.log('Passed: redirected FAT16 descriptors preserve shared offsets beyond 64 KiB.');
        for (const count of [0, 3, 1024, 1025, 3000]) {
          const expected = hash(large.subarray(0, count));
          await command(`cat ../big.bin | /usr/bin/head -c ${count} - | md5`, `\r\n${expected}\r\n`);
        }
        console.log('Passed: head -c limits pipeline capture to the requested prefix before and after spilling.');
        await command('echo line | cat -n -', '\r\n     1\tline\r\n');
        await command('head -n 2 runs.dat | cat -ns', '\r\n     1\t\r\nat286% ');
        await command('cat -- sized.bin | cmp -s sized.bin -', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cat -nsb "cat mix.txt" > /spool/cat-result', 'at286% ');
        await command('cmp -s catref.txt /spool/cat-result', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cat < "cat mix.txt" | cat -bs | cmp -s catref.txt -', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/cat-result', 'at286% ');
        console.log('Passed: cat numbers and squeezes spilled input, preserves mixed newlines, and handles a 6000-byte line.');
        await command('cc -o /spool/paste-test /usr/src/ports/extra/paste.c', 'cc: wrote /spool/paste-test');
        const pasted = ['a'.repeat(510) + 'one', 'two', '', '\rZ', '', 'x'.repeat(6000), '\r']
          .map(line => ':' + line + '\r\n').join('');
        await command('/spool/paste-test -d \':\\0\' /dev/null "cat mix.txt" paste-b.txt | md5',
          '\r\n' + hash(pasted) + '\r\n');
        await command('head -n 4 pages.txt | /spool/paste-test -d , - -',
          '\r\nFAT page line 1,FAT page line 2\r\nFAT page line 3,FAT page line 4\r\n');
        await command("head -n 4 pages.txt | /spool/paste-test -s -d ':\\n'",
          '\r\nFAT page line 1:FAT page line 2\r\nFAT page line 3:FAT page line 4\r\n');
        await command('/spool/paste-test -d', 'usage: paste');
        await command('echo $?', '\r\n2\r\n');
        await command('/spool/paste-test absent.txt', 'paste: input or output error');
        await command('echo $?', '\r\n1\r\n');
        await command('rm /spool/paste-test', 'at286% ');
        console.log('Passed: native paste handles unequal FAT inputs, long lines, repeated stdin, and serial or parallel delimiters.');
        console.log('Passed: redirected FAT16 input over 64 KiB streams through shell file commands.');
      }
      await command('cmp ../big.bin ../big.bin', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      await command('grep -in needle cross.txt', '\r\n1:' + crossingLine);
      await command('grep -vn NeeDle cross.txt', '\r\n2:another line\r\n');
      await command('grep needle ../big.bin', `grep: line exceeds ${split ? 6384 : 3072} bytes`);
      await command('echo $?', '\r\n2\r\n');
      if (split) {
        const found = await command("find /mnt/dos -name '*.TXT'", '\r\n/mnt/dos/AFTER.TXT\r\n');
        assert.ok(found.includes('\r\n/mnt/dos/DOCS/DEEP/INDEX.TXT\r\n'), found);
        assert.ok(found.includes('\r\n/mnt/dos/DOCS/HELLO.TXT\r\n'), found);
        assert.ok(!found.includes('/mnt/dos/BIG.BIN'), found);
        const directory = await command('find . -name INDEX.TXT', '\r\n/mnt/dos/docs/DEEP/INDEX.TXT\r\n');
        assert.ok(!directory.includes('/mnt/dos/AFTER.TXT'), directory);
        await command('find /mnt/dos/big.bin', '\r\n/mnt/dos/big.bin\r\n');
        await command('find /mnt/dos/big.bin -size 70000c', '\r\n/mnt/dos/big.bin\r\n');
        await command('find /mnt/dos -name BIG.BIN -type f -size 137', '\r\n/mnt/dos/BIG.BIN\r\n');
        await command('find /mnt/dos -name BIG.BIN -size +65535c', '\r\n/mnt/dos/BIG.BIN\r\n');
        const noMatch = 'find /mnt/dos/big.bin -size -70000c';
        assert.equal(await command(noMatch, 'at286% '), noMatch + '\r\nat286% ');
        const directories = await command('find /mnt/dos -type d -name "DE*"', '\r\n/mnt/dos/DOCS/DEEP\r\n');
        assert.doesNotMatch(directories, /\.TXT\r\n/);
        const files = await command('find "/mnt/dos/docs" -name "*.TXT" -type f -print', '\r\n/mnt/dos/docs/DEEP/INDEX.TXT\r\n');
        const top = await command('find /mnt/dos/docs -maxdepth 0', '\r\n/mnt/dos/docs\r\n');
        assert.equal(top, 'find /mnt/dos/docs -maxdepth 0\r\n/mnt/dos/docs\r\nat286% ');
        const direct = await command('find /mnt/dos/docs -mindepth 1 -maxdepth 1 -name "*.TXT"', '\r\n/mnt/dos/docs/PAGES.TXT\r\n');
        assert.ok(!direct.includes('/mnt/dos/docs/DEEP/INDEX.TXT'), direct);
        await command('find /mnt/dos/docs -mindepth 2 -maxdepth 2 -name INDEX.TXT', '\r\n/mnt/dos/docs/DEEP/INDEX.TXT\r\n');
        assert.ok(files.includes('\r\n/mnt/dos/docs/HELLO.TXT\r\n'), files);
        assert.ok(!files.includes('\r\n/mnt/dos/docs/DEEP\r\n'), files);
        const range = await command('find /mnt/dos/docs -type f -name "F1[3-5].DAT"', '\r\n/mnt/dos/docs/F15.DAT\r\n');
        assert.match(range, /\r\n\/mnt\/dos\/docs\/F13\.DAT\r\n/);
        assert.match(range, /\r\n\/mnt\/dos\/docs\/F14\.DAT\r\n/);
        assert.doesNotMatch(range, /\r\n\/mnt\/dos\/docs\/F12\.DAT\r\n/);
        const negated = await command('find /mnt/dos/docs -name "[!H]*.TXT"', '\r\n/mnt/dos/docs/PAGES.TXT\r\n');
        assert.doesNotMatch(negated, /\r\n\/mnt\/dos\/docs\/HELLO\.TXT\r\n/);
        await command('find /mnt/dos/OVERSIZE -maxdepth 1 -name XXXXXX~1.TXT',
          '\r\n/mnt/dos/OVERSIZE/XXXXXX~1.TXT\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command('find /mnt/dos/OVERSIZE -name GO.T',
          '\r\n/mnt/dos/OVERSIZE/YYYYYY~1/GO.T\r\n');
        await command('echo $?', '\r\n0\r\n');
        await command('cmp -s /mnt/dos/OVERSIZE/XXXXXX~1.TXT /mnt/dos/OVERSIZE/YYYYYY~1/GO.T', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        const nearLimit = '/mnt/dos/OVERSIZE/' + nearLimitDirectory;
        const overflow = await command('find "' + nearLimit + '" -name GO.T', 'at286% ');
        assert.ok(overflow.includes('\r\n' + nearLimit + '/GO.T\r\n'), overflow);
        assert.match(overflow, /find: skipped FAT paths longer than 63 bytes/);
        await command('echo $?', '\r\n1\r\n');
        await command('find /mnt/dos -type zz', 'usage: find');
        await command('echo $?', '\r\n1\r\n');
        console.log('Passed: find walks nested FAT16 directories, resumes the parent, and filters names with bracket patterns.');
      }
      const head = await command('head -n 2 pages.txt', 'FAT page line 1\r\nFAT page line 2\r\n');
      assert.ok(!head.includes('FAT page line 3'));
      await command('more pages.txt', 'FAT page line 23\r\n', false);
      await key('q', 'at286% ');
      if (split) {
        await command('less runs.dat', '\n:', false);
        await key('G', 'final\x1b[7m(END)', false);
        await key('q', 'at286% ');
        console.log('Passed: less finds a last page after 70000 FAT16 lines and displays the final partial line.');
      }
      await command('cc -o /tmp/fdcat /usr/src/usr.bin/fdcat/fdcat.c', 'cc: wrote /tmp/fdcat');
      await command('/tmp/fdcat ../big.bin', large.toString('latin1'));
      if (split) {
        await command('/tmp/fdcat < ../big.bin', large.toString('latin1'));
        await command('echo $?', '\r\n0\r\n');
        await command('cat sized.bin | wc -c', '\r\n32767\r\n');
        const largestPrefix = createHash('md5').update(large.subarray(0, maxFileBytes)).digest('hex');
        await command('cat ../big.bin | head -c ' + maxFileBytes + ' | md5', '\r\n' + largestPrefix + '\r\n');
        await command('cat sized.bin | /tmp/fdcat | cat > /spool/native-pipe', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cmp -s sized.bin /spool/native-pipe', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/native-pipe', 'at286% ');
        await command('write /root/seekcf.c int main(void){int f,p[2]; char bytes[2];', 'at286% ');
        await command('append /root/seekcf.c f=open("/spool/high-offset",O_CREAT|O_RDWR); p[0]=-2; p[1]=0;', 'at286% ');
        await command('append /root/seekcf.c if(f<0 || lseek32(f,p,SEEK_SET) || write(f,"Z",1)!=1) return 1;', 'at286% ');
        await command('append /root/seekcf.c if(lseek(f,0,SEEK_CUR)!=-1 || write(f,"!",1)!=-1 || read(f,bytes,1)!=0) return 2;', 'at286% ');
        await command('append /root/seekcf.c p[0]=-2; p[1]=-1; if(lseek32(f,p,SEEK_END) || read(f,bytes,2)!=2) return 3;', 'at286% ');
        await command('append /root/seekcf.c if(bytes[0] || bytes[1]!=90) return 4; return close(f); }', 'at286% ');
        await command('cc /root/seekcf.c', 'bytes of 80286 code');
        await command('./a.out', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        const largeListing = await command('ls -l /spool', 'at286% ');
        assert.match(largeListing, new RegExp(' ' + maxFileBytes + '(?: [^\\r\\n]+)? high-offset\\r\\n'));
        await command('rm /spool/high-offset', 'at286% ');
        await command('rm /root/seekcf.c', 'at286% ');
        await command('cat pages.txt | head -n 70 | wc -l', '\r\n70\r\n');
        await command('cat ../big.bin | wc -c', 'sh: pipe or output file full');
        await command('echo $?', '\r\n1\r\n');
        await command('cat sized.bin | wc -c', '\r\n32767\r\n');
        await checkSpoolUsage(command, 0, 56);
        await command('write /root/pipe.c int main(void){int s[3]; char b[1];', 'at286% ');
        await command('append /root/pipe.c if(fstat(0,s) || s[0]!=4096 || lseek(0,0,0)!=-1) return 1;', 'at286% ');
        await command('append /root/pipe.c if(read(0,b,1)!=1 || close(0) || read(0,b,1)!=-1) return 2; return 0;}', 'at286% ');
        await command('cc /root/pipe.c', 'bytes of 80286 code');
        await command('cat sized.bin | ./a.out', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /root/pipe.c', 'at286% ');
        console.log('Passed: pipelines spill to CF, preserve exact native binary data, and recover after overflow.');
        await command('/tmp/fdcat < sized.bin > /spool/native-input', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cmp -s sized.bin /spool/native-input', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/native-input', 'at286% ');
        await command('write /root/stdin.c int main(void){int s[3]; char b[1];', 'at286% ');
        await command('append /root/stdin.c if(isatty(0) || fstat(0,s) || s[1]!=1536 || s[2]) return 1;', 'at286% ');
        await command('append /root/stdin.c if(lseek(0,511,0)!=511 || getchar()!=4 || getchar()!=255) return 2;', 'at286% ');
        await command('append /root/stdin.c if(lseek(0,0,2)!=1536 || getchar()!=-1) return 3;', 'at286% ');
        await command('append /root/stdin.c if(close(0) || read(0,b,1)!=-1 || !fstat(0,s)) return 4; return 0;}', 'at286% ');
        await command('cc /root/stdin.c', 'bytes of 80286 code');
        await command('./a.out < keys.bin', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /root/stdin.c', 'at286% ');
        await command('cp keys.bin /spool/pinned-input', 'at286% ');
        await command('write /root/stdin.c int main(void){sleep(4); if(lseek(0,511,0)!=511) return 1;', 'at286% ');
        await command('append /root/stdin.c if(getchar()!=4 || getchar()!=255) return 2; return 42;}', 'at286% ');
        await command('cc /root/stdin.c', 'bytes of 80286 code');
        await command('./a.out & < /spool/pinned-input', 'started PID 5');
        await command('rm /spool/pinned-input', 'at286% ');
        await command('cp sized.bin /spool/pinned-input', 'at286% ');
        await command('wait 5', 'at286% ');
        await command('echo $?', '\r\n42\r\n');
        await command('rm /spool/pinned-input', 'at286% ');
        await command('rm /root/stdin.c', 'at286% ');
        console.log('Passed: native programs stream redirected FAT16 input, seek, and read binary bytes across sectors.');
        console.log('Passed: a sleeping native worker keeps its CF input after unlink and replacement.');
      }
      await command('write /mnt/dos/BIG.BIN broken', 'Read-only');
      await command('echo $?', '\r\n1\r\n');

      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('head -n 1 /usr/src/sys/kern/swap.inc', '; Swap packs changed sectors');
      await command('/tmp/fdcat /usr/src/sys/kern/swap.inc', 'swap_verify_disk:');
      await command('cc /usr/src/freebsd-2.2.8/usr.bin/true/true.c', 'bytes of 80286 code');
      await command('./a.out', 'at286% ');
      await command('echo $?', '\r\n0\r\n');

      await command('mount', split ? 'usrfs on /usr' : 'spoolfs on /spool');
      await command(list + ' /', '\r\nspool\r\n');
      await checkSpoolUsage(command, 0, 56);
      await checkWorkingDirectory(command, '/mnt/dos/DOCS HELLO.TXT');
      await checkFileStatus(command, '/mnt/dos/BIG.BIN');
      if (split) {
        await command('cc -o /spool/look /usr/src/ports/extra/look.c', 'cc: wrote /spool/look');
        await command('/spool/look key04096 /mnt/dos/LOOK.TXT', '\r\nkey04096xxxxxxx\r\n');
        await command('/spool/look key04351 /mnt/dos/LOOK.TXT', '\r\nkey04351xxxxxxx\r\n');
        await command('rm /spool/look', 'at286% ');
        console.log('Passed: native look finds FAT16 words at and beyond the 64 KiB boundary.');
        await command('cc -o /spool/stat /usr/src/ports/extra/stat.c', 'cc: wrote /spool/stat');
        await command('/spool/stat -f %z /mnt/dos/BIG.BIN /mnt/dos/DOCS', '\r\n70000\r\n0\r\n');
        await command('/spool/stat /mnt/dos/BIG.BIN', '/mnt/dos/BIG.BIN: regular file, 70000 bytes');
        await command('/spool/stat /mnt/dos/DOCS', '/mnt/dos/DOCS: directory, 0 bytes');
        await command("/spool/stat -f '%N %z %HT%T %%' /mnt/dos/BIG.BIN /mnt/dos/DOCS",
          '\r\n/mnt/dos/BIG.BIN 70000 Regular File* %\r\n/mnt/dos/DOCS 0 Directory/ %\r\n');
        await command("/spool/stat -nf '%n%N%t%z' /mnt/dos/BIG.BIN", '\r\n/mnt/dos/BIG.BIN\t70000at286% ');
        await command('/spool/stat -f %z /mnt/dos/MISSING /mnt/dos/BIG.BIN', '\r\nstat: cannot read /mnt/dos/MISSING\r\n70000\r\n');
        await command('echo $?', '\r\n1\r\n');
        const quiet = await command('/spool/stat -q -f %z /mnt/dos/MISSING /mnt/dos/BIG.BIN', '\r\n70000\r\n');
        assert.doesNotMatch(quiet, /cannot read/);
        await command('echo $?', '\r\n1\r\n');
        await command("/spool/stat -f '%HT%' /mnt/dos/BIG.BIN", '\r\nstat: invalid format\r\n');
        await command('echo $?', '\r\n2\r\n');
        await command('rm /spool/stat', 'at286% ');
        console.log('Passed: native stat prints the full FAT16 size and continues after a missing pathname.');
      }
      await command('cp /mnt/dos/docs/pages.txt /spool/', 'at286% ');
      await command('mv /spool/pages.txt /spool', 'at286% ');
      await command('cat /spool/pages.txt', pages);
      await command('rm /spool/pages.txt', 'at286% ');
      await command('cat sized.bin > /spool/output', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      await command('/tmp/fdcat /spool/output', boundary.toString('latin1'));
      await command('cmp sized.bin /spool/output', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      const silent = await command('cmp -s ../big.bin /spool/output', 'at286% ');
      assert.ok(!silent.includes('files differ'));
      await command('echo $?', '\r\n1\r\n');
      await command('cmp -s /mnt/dos/missing /spool/output', 'at286% ');
      await command('echo $?', '\r\n2\r\n');
      await command('cat ../big.bin > /spool/output', 'Read-only');
      await command('echo $?', '\r\n1\r\n');
      await command('/tmp/fdcat /spool/output', boundary.toString('latin1'));
      await command('rm /spool/output', 'at286% ');
      await command('fault > /spool/fault-output', 'kernel: user task faulted, restarting shell');
      await command('rm /spool/fault-output', 'at286% ');
      await checkSpoolUsage(command, 0, 56);
      await command('cd /mnt/dos/docs', 'at286% ');
      await command('cp sized.bin    /spool/shellcopy', 'at286% ');
      assert.match(await command('ls -l /spool', 'at286% '),
        / 32767(?: [A-Z][a-z]{2} [ \d]\d \d{2}:\d{2})? +shellcopy\r\n/);
      await command('cp /spool/shellcopy /spool/shellcopy', 'at286% ');
      await command('cp ../big.bin /spool/shellcopy', 'cp: spool limit 65535');
      if (split) {
        await command('cc -o /spool/inst-test /usr/src/ports/extra/install.c', 'cc: wrote /spool/inst-test');
        await command('/spool/inst-test -c ../big.bin /spool/shellcopy', 'install: cannot install /spool/shellcopy');
        await command('echo $?', '\r\n1\r\n');
        await command('cmp -s sized.bin /spool/shellcopy', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('rm /spool/inst-test', 'at286% ');
      }
      await command('mv /spool/shellcopy /spool/renamed', 'at286% ');
      await command('mv /spool/renamed /spool/renamed', 'at286% ');
      await command('cat /spool/shellcopy', 'No such file');
      await command('/tmp/fdcat /spool/renamed', boundary.toString('latin1'));
      await command('rm /spool/renamed', 'at286% ');
      await command('cc -o /tmp/fdcp /usr/src/usr.bin/fdcp/fdcp.c', 'cc: wrote /tmp/fdcp');
      await command('/tmp/fdcp pages.txt /spool/pages', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      const spoolHead = await command('head -n 2 /spool/pages', 'FAT page line 1\r\nFAT page line 2\r\n');
      assert.ok(!spoolHead.includes('FAT page line 3'));
      const spoolTail = await command('tail -n 2 /spool/pages', 'FAT page line 89\r\nFAT page line 90\r\n');
      assert.ok(!spoolTail.includes('FAT page line 88'));
      await command('more /spool/pages', 'FAT page line 23\r\n', false);
      await key('q', 'at286% ');
      const pagesChecksum = execFileSync('cksum', [join(scratch, 'pages.txt')], { encoding: 'utf8' })
        .trim().split(/\s+/, 2).join(' ');
      await command('cksum /spool/pages', pagesChecksum + ' /spool/pages');
      await command('wc /spool/pages', '\r\n90 360 ' + pages.length + ' /spool/pages\r\n');
      await command('wc -w /spool/pages', '\r\n360 /spool/pages\r\n');
      await command('grep -n 90 /spool/pages', '\r\n90:FAT page line 90\r\n');
      await command('/tmp/fdcp sized.bin /spool/bound', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      assert.match(await command('ls -l /spool', 'at286% '),
        / 32767(?: [A-Z][a-z]{2} [ \d]\d \d{2}:\d{2})? +bound\r\n/);
      await command('cd /spool', 'at286% ');
      await command('pwd', '\r\n/spool\r\n');
      await command('/tmp/fdcat bound', boundary.toString('latin1'));
      await command('tail -n 1 bound', boundary.toString('latin1'));
      await command('write /root/resize.c int main(void){char b[512]; int f=open("/spool/bound",O_RDWR);', 'at286% ');
      await command("append /root/resize.c b[511]='A'; if(b[511]!='A') return 5;", 'at286% ');
      await command('append /root/resize.c if(f<0 || lseek(f,-1,SEEK_END)!=32766 || read(f,b,1)!=1) return 1;', 'at286% ');
      await command('append /root/resize.c if(ftruncate(f,-1)!=-1 || lseek(f,0,SEEK_END)!=32767) return 6;', 'at286% ');
      await command('append /root/resize.c if(ftruncate(f,513) || lseek(f,0,SEEK_CUR)!=32767) return 2;', 'at286% ');
      await command('append /root/resize.c if(ftruncate(f,1025) || lseek(f,1539,SEEK_SET)!=1539) return 3;', 'at286% ');
      await command('append /root/resize.c if(write(f,"Z",1)!=1 || lseek(f,0,SEEK_END)!=1540) return 4; return 0; }', 'at286% ');
      await command('cc /root/resize.c', 'bytes of 80286 code');
      await command('./a.out', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      await command('cat bound', edited);

      await command('/tmp/fdcp /mnt/dos/DOCS/PAGES.TXT /spool/holding', 'at286% ');
      await command('write /root/hold.c int main(void){char b[1]; int f=open("/spool/holding",O_RDWR);', 'at286% ');
      await command('append /root/hold.c if(f<0) return 1; sleep(3);', 'at286% ');
      await command("append /root/hold.c if(read(f,b,1)!=1 || b[0]!='F') return 2;", 'at286% ');
      await command('append /root/hold.c if(ftruncate(f,1) || write(f,"!",1)!=1) return 3; return 42; }', 'at286% ');
      await command('cc /root/hold.c', 'bytes of 80286 code');
      await command('./a.out &', 'started PID 5');
      await command('jobs', 'S    ./a.out');
      await command('/tmp/fdcp /mnt/dos/DOCS/HELLO.TXT /spool/replacement', 'at286% ');
      await command('mv replacement holding', 'at286% ');
      await command('cat replacement', 'No such file');
      await command('fg 5', 'at286% ');
      await command('echo $?', '\r\n42\r\n');
      await command('cat holding', small);
      await command('rm holding', 'at286% ');

      await command('write /root/answer.c int main(void){return 46;}', 'at286% ');
      await command('cc -o /tmp/answer /root/answer.c', 'cc: wrote /tmp/answer');
      await command('/tmp/fdcp /tmp/answer /spool/answer', 'at286% ');
      await command('size /spool/answer', 'text data');
      await command('/spool/answer', 'at286% ');
      await command('echo $?', '\r\n46\r\n');

      await command('write /root/nap.c int main(void){sleep(4); return 37;}', 'at286% ');
      await command('cc -o /tmp/disktext /root/nap.c', 'cc: wrote /tmp/disktext');
      await command('/tmp/fdcp /tmp/disktext /spool/disktext', 'at286% ');
      await command('write /root/guard.c int main(void){if(open("/spool/disktext",O_WRONLY)<0) return 1; return 0;}', 'at286% ');
      await command('cc -o /tmp/guard /root/guard.c', 'cc: wrote /tmp/guard');
      async function sectorsOut() {
        const status = await command('swapctl', 'sectors written ');
        return Number(status.match(/sectors written (\d+)/)[1]);
      }
      const baseline = await sectorsOut();
      const workerName = name => split ? name : 'exec';
      await command('/tmp/disktext &', 'started PID 5');
      await command('jobs', 'S    ' + workerName('disktext'));
      await command('swapctl out 5', 'sectors written ');
      const plain = await sectorsOut();
      await command('fg 5', 'at286% ');
      await command('echo $?', '\r\n37\r\n');

      await command('/spool/disktext &', 'started PID 5');
      await command('jobs', 'S    ' + workerName('disktext'));
      await command('swapctl out 5', 'sectors written ');
      assert.equal(await sectorsOut() - plain, plain - baseline - 1);
      await command('/tmp/guard', 'at286% ');
      await command('echo $?', '\r\n1\r\n');
      await command('rm /spool/disktext', 'at286% ');
      await command('/tmp/fdcp /mnt/dos/DOCS/HELLO.TXT /spool/disktext', 'at286% ');
      await command('fg 5', 'at286% ');
      await command('echo $?', '\r\n37\r\n');
      await command('cat /spool/disktext', small);
      await command('rm /spool/disktext', 'at286% ');

      await command('write /spool/long.c int main(void){sleep(4); return 0', 'at286% ');
      for (let term = 0; term < 600; term += 24) {
        await command('append /spool/long.c ' + '+257'.repeat(Math.min(24, 600 - term)), 'at286% ');
      }
      await command('append /spool/long.c ; }', 'at286% ');
      await command('cc -o /spool/longtext /spool/long.c', 'cc: wrote /spool/longtext');
      await command('rm /spool/long.c', 'at286% ');
      const longImage = await command('size /spool/longtext', 'text data');
      const textSize = longImage.match(/\r\n(\d+) 0 0 +\/spool\/longtext/);
      assert.ok(textSize && Number(textSize[1]) > 1536, longImage);
      await command('write /root/nap.c int main(void){int f=open("/spool/longtext",O_RDONLY);', 'at286% ');
      await command('append /root/nap.c if(f<0) return 1; sleep(9); return 0;}', 'at286% ');
      await command('cc -o /tmp/keeper /root/nap.c', 'cc: wrote /tmp/keeper');
      await command('/tmp/keeper &', 'started PID 5');
      await command('jobs', 'S    ' + workerName('keeper'));
      const longBaseline = await sectorsOut();
      await command('/spool/longtext &', 'started PID 9');
      await command('jobs', '9 ttyv0 S    ' + workerName('longtext'));
      await command('swapctl out 9', 'sectors written ');
      const longPlain = await sectorsOut();
      await command('fg 9', 'at286% ');
      await command('echo $?', '\r\n88\r\n');
      await command('kill 5', 'at286% ');
      await command('wait 5', 'at286% ');
      await command('/spool/longtext &', 'started PID 5');
      await command('jobs', 'S    ' + workerName('longtext'));
      await command('swapctl out 5', 'sectors written ');
      const pinnedSectors = longPlain - longBaseline - 4;
      assert.equal(await sectorsOut() - longPlain, pinnedSectors);
      await command('stop 5', 'at286% ');
      const banks = Buffer.alloc(2 * bytesPerSector);
      const group = bsdStart + spoolLba;
      assert.equal(readSync(fd, banks, 0, banks.length, group * bytesPerSector), banks.length);
      const entry = banks.indexOf('longtext\0');
      assert.ok(entry >= recordBytes && (entry % recordBytes) === 0);
      const slot = (entry % bytesPerSector) / recordBytes - 1;
      // This byte is in the fourth disk sector and the third discarded
      // worker code sector. The reload checksum must cover it too.
      const offset = (group + 2 + slot * extentSectors + 3) * bytesPerSector;
      const original = Buffer.alloc(1);
      assert.equal(readSync(fd, original, 0, 1, offset), 1);
      const damaged = Buffer.from([original[0] ^ 1]);
      assert.equal(writeSync(fd, damaged, 0, 1, offset), 1);
      try {
        await command('bg 5', 'no such job');
      } finally {
        assert.equal(writeSync(fd, original, 0, 1, offset), 1);
      }
      await command('fg 5', 'at286% ');
      await command('echo $?', '\r\n88\r\n');
      const sharedBaseline = await sectorsOut();
      await command('/spool/longtext &', 'started PID 5');
      await command('/spool/longtext &', 'started PID 9');
      await command('jobs', '9 ttyv0 S    ' + workerName('longtext'));
      await command('swapctl out 5', 'sectors written ');
      await command('swapctl out 9', 'sectors written ');
      assert.equal(await sectorsOut() - sharedBaseline, 2 * pinnedSectors);
      await command('fg 5', 'at286% ');
      await command('echo $?', '\r\n88\r\n');
      await command('fg 9', 'at286% ');
      await command('echo $?', '\r\n88\r\n');
      await command('rm /spool/longtext', 'at286% ');

      for (let entry = 0; entry < 53; entry++) {
        const input = entry === 52 ? 'PAGES.TXT' : 'HELLO.TXT';
        await command('/tmp/fdcp /mnt/dos/DOCS/' + input + ' /spool/file' + entry, 'at286% ');
        await command('echo $?', '\r\n0\r\n');
      }
      await command('/tmp/fdcp /mnt/dos/DOCS/HELLO.TXT /spool/overflow', 'at286% ');
      await command('echo $?', '\r\n1\r\n');
      await checkSpoolUsage(command, 56, 0);
      if (split) {
        await command('cat /spool/pages | wc -c', 'sh: pipe or output file full');
        await command('echo small | wc -c', '\r\n6\r\n');
        await command('rm /spool/file51', 'at286% ');
        await command('cat /spool/pages | wc -c', '\r\n' + pages.length + '\r\n');
        await command('cat /spool/pages | wc -c', '\r\n' + pages.length + '\r\n');
        await command('cp /mnt/dos/DOCS/HELLO.TXT /spool/file51', 'at286% ');
        await checkSpoolUsage(command, 56, 0);
        console.log('Passed: each disk-backed pipe releases its slot for later use.');
      }
      if (split) {
        await command('mv /spool/file0 /spool/file52', 'at286% ');
        await command('echo $?', '\r\n0\r\n');
        await command('cat /spool/file0', 'No such file');
        await command('cat /spool/file52', small);
        await checkSpoolUsage(command, 55, 1);
      } else {
        await command('mv /spool/file0 /spool/file52', 'Read-only');
        await command('cat /spool/file0', small);
        await command('cat /spool/file52', pages);
      }
    });
    const after = Buffer.alloc(dos.length);
    assert.equal(readSync(fd, after, 0, after.length, dosStart * bytesPerSector), after.length);
    assert.deepEqual(after, dos);
    console.log('Passed: read-only FAT16 on the AT CF build with 1 MiB, including a fragmented 70000-byte file.');
    console.log('Passed: source mount, native source reads, and an original FreeBSD C build with 1 MiB.');
    console.log('Passed: CF executables reloaded clean code after unlink and pathname reuse, and rejected damaged code.');

    await boot(async (command) => {
      await command('cat /spool/bound', edited);
      await command('cat /spool/pages', pages);
      await command('/spool/answer', 'at286% ');
      await command('echo $?', '\r\n46\r\n');
      await command(list + ' /spool', '\r\nfile52\r\n');
      await command('cat /spool/file0', split ? 'No such file' : small);
      await command('cat /spool/file52', split ? small : pages);
      await command('rm /spool/pages', 'at286% ');
      await command('cat /spool/pages', 'No such file');
    });
    const banks = Buffer.alloc(1024);
    const bankOffset = (bsdStart + spoolLba) * bytesPerSector;
    assert.equal(readSync(fd, banks, 0, banks.length, bankOffset), banks.length);
    const latest = banks.readUInt16LE(16) > banks.readUInt16LE(528) ? 0 : 512;
    banks[latest + 18] ^= 0x80;
    assert.equal(writeSync(fd, banks, 0, banks.length, bankOffset), banks.length);
    await boot(async (command) => {
      await command('cat /spool/bound', edited);
      await command('cat /spool/pages', pages);
      await command('cat /spool/file52', split ? small : pages);
    });
    console.log('Passed: 56 CF files, seek, truncate, unlink, reboot and directory recovery.');

    const invalid = Buffer.from(dos);
    invalid.writeUInt16LE(0, 19);
    invalid.writeUInt32LE(dosSectors + 1, 32);
    writeDos(invalid);
    await boot(async (command) => {
      await command('mount_msdos', 'mount_msdos: requires');
      if (split) {
        await command('df /mnt/dos', 'df: /mnt/dos is not mounted');
        await command('echo $?', '\r\n1\r\n');
      }
    });

    const cycle = Buffer.from(dos);
    cycle.writeUInt16LE(first, fatStart + 2 * first);
    writeDos(cycle);
    await boot(async (command) => {
      await command('mount_msdos', 'Mounted primary FAT16 partition');
      await command('cat /mnt/dos/BIG.BIN', 'No such file');
    });
    console.log('Passed: FAT16 rejects a volume past the partition boundary and detects a cyclic cluster chain.');

    mbr.writeUInt32LE(minSpoolSectors, 474);
    assert.equal(writeSync(fd, mbr, 0, mbr.length, 0), mbr.length);
    ftruncateSync(fd, (bsdStart + minSpoolSectors) * bytesPerSector);
    const sourceHeader = Buffer.alloc(bytesPerSector);
    const sourceOffset = (bsdStart + sourceLba) * bytesPerSector;
    const sourceTree = join(scratch, 'source-tree.nsk');
    execFileSync(process.execPath, ['tools/mkbuilddisk.mjs', '--tree', sourceTree]);
    const sourceBytes = readFileSync(sourceTree);
    assert.equal(sourceBytes[14], 0x32, 'Expected a packed version 2 source tree');
    sourceBytes.copy(sourceHeader, 0, 0, bytesPerSector);
    sourceHeader[26] = 0;
    assert.equal(writeSync(fd, sourceBytes, 0, sourceBytes.length, sourceOffset), sourceBytes.length);
    assert.equal(writeSync(fd, sourceHeader, 0, sourceHeader.length, sourceOffset), sourceHeader.length);
    const index = Buffer.alloc(sourceHeader.readUInt16LE(20) * 64);
    const indexOffset = sourceOffset + bytesPerSector;
    assert.equal(readSync(fd, index, 0, index.length, indexOffset), index.length);
    const unsorted = Buffer.concat(Array.from({ length: index.length / 64 }, (_, record) =>
      index.subarray(index.length - (record + 1) * 64, index.length - record * 64)));
    assert.equal(writeSync(fd, unsorted, 0, unsorted.length, indexOffset), unsorted.length);
    await boot(async (command) => {
      await command('cat /spool/bound', edited);
      await command('/spool/answer', 'at286% ');
      await command('echo $?', '\r\n46\r\n');
      const firstGroupName = split ? 'file52' : 'file0';
      await command('cat /spool/file51', 'No such file');
      await command('cat /spool/' + firstGroupName, small);
      await command('rm /spool/' + firstGroupName, 'at286% ');
      await command('echo $?', '\r\n0\r\n');
      await command('cat /spool/' + firstGroupName, 'No such file');
      if (split) {
        await command('srcmount', 'srcmount: no usable DOS source or marked disk');
        await command('echo $?', '\r\n1\r\n');
      }
    });
    if (split) {
      const catalog = sourceBytes.subarray(0, bytesPerSector + index.length);
      assert.equal(writeSync(fd, catalog, 0, catalog.length, sourceOffset), catalog.length);
    }
    await boot(async (command) => {
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('cc /usr/src/freebsd-2.2.8/usr.bin/true/true.c', 'bytes of 80286 code');
      await command('./a.out', 'at286% ');
      await command('echo $?', '\r\n0\r\n');
    });
    console.log('Passed: the minimum CF partition supports its first spool group and the expected packed source index.');
  } finally {
    closeSync(fd);
  }
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
