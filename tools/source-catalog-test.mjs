import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [freedos, qemu, make] = process.argv.slice(2);
assert.ok(freedos && qemu && make, 'Pass the FreeDOS floppy, QEMU, and make');
const work = mkdtempSync(join(tmpdir(), '286bsd-source-catalog-'));

try {
  const programs = join(work, 'programs');
  mkdirSync(programs);
  for (let index = 0; index < 320; ++index) {
    const name = 'catalog-' + String(index).padStart(3, '0');
    writeFileSync(join(programs, name), '#!/bin/sh\nexit 0\n');
  }
  execFileSync(make, ['dos-cf-source-cache', 'DISK=' + join(work, '286NET.IMG')], {
    env: { ...process.env, BSD286_PORT_BIN_DIR: programs }, stdio: 'inherit',
  });
  copyFileSync('build/dos-src-cache/286NET.COM', join(work, '286NET.COM'));
  execFileSync(process.execPath, ['tools/dos-cf-test.mjs', freedos, qemu, '1', work], {
    env: { ...process.env, BSD286_TEST_SOURCE_CACHE: '1', BSD286_TEST_SOURCE_CATALOG: '1' },
    stdio: 'inherit',
  });
} finally {
  rmSync(work, { recursive: true, force: true });
}
