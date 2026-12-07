import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { closeSync, copyFileSync, mkdtempSync, openSync, readSync, rmSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [, , qemu = 'qemu-system-i386', nasm = 'nasm'] = process.argv;
const scratch = mkdtempSync(join(tmpdir(), '286bsd-deep-'));
const disk = join(scratch, 'source-and-swap.img');

function run(command, args, extra = {}) {
  execFileSync(command, args, { stdio: 'inherit', ...extra });
}

function smoke(image, options, swapDisk = disk) {
  run(process.execPath, ['tools/smoke.mjs', qemu, image], {
    env: { ...process.env, BSD286_SWAP: swapDisk, ...options },
  });
}

function useLegacySnapshot(image) {
  // The 0.8 layout had six 580-byte records in the otherwise identical slot.
  const fd = openSync(image, 'r+');
  try {
    const header = Buffer.alloc(512);
    const records = Buffer.alloc(6 * 580);
    assert.equal(readSync(fd, header, 0, header.length, 784 * 512), header.length);
    assert.equal(header.readUInt16LE(20), 2);
    assert.equal(readSync(fd, records, 0, records.length, 785 * 512), records.length);
    let checksum = 0;
    for (let index = 0; index < records.length; index += 2) {
      checksum = (((checksum << 1) | (checksum >>> 15)) + records.readUInt16LE(index)) & 0xffff;
    }
    header.writeUInt16LE(records.length, 18);
    header.writeUInt16LE(checksum, 22);
    header.writeUInt16LE(checksum ^ 0xffff, 24);
    header.fill(0, 26, 32);
    assert.equal(writeSync(fd, header, 0, header.length, 784 * 512), header.length);
  } finally {
    closeSync(fd);
  }
}

try {
  run(process.execPath, ['tools/mkbuilddisk.mjs', disk]);
  smoke('build/boot-test.img', {
    BSD286_BOOTSTRAP: '1', BSD286_TEST_BUILD: '1', BSD286_RAM: '16M',
    BSD286_MEMORY: 'high', BSD286_SAVE_MODE: 'write',
  });
  run(nasm, ['-f', 'bin', '-DCOM_PAYLOAD="build/full-guest-kernel.com"',
    '-o', 'build/full-guest-kernel.img', 'src/boot-test.asm']);
  smoke('build/full-guest-kernel.img', { BSD286_MEMORY: 'high', BSD286_SAVE_MODE: 'read' });
  const legacyDisk = join(scratch, 'legacy.img');
  copyFileSync(disk, legacyDisk);
  useLegacySnapshot(legacyDisk);
  smoke('build/boot-test.img', { BSD286_MEMORY: 'high', BSD286_SAVE_MODE: 'legacy' }, legacyDisk);
  const fd = openSync(disk, 'r+');
  try {
    assert.equal(writeSync(fd, Buffer.from([0xff, 0xff]), 0, 2, 840 * 512), 2);
  } finally {
    closeSync(fd);
  }
  smoke('build/boot-test.img', { BSD286_RAM: '1M', BSD286_MEMORY: 'low' });
  smoke('build/boot-test.img', { BSD286_MEMORY: 'high', BSD286_SAVE_MODE: 'fallback' });
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
