import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const [archive, output] = process.argv.slice(2);
assert.ok(archive && output, 'Usage: node ports/lua10/prepare.mjs ARCHIVE OUTPUT');
const bytes = readFileSync(archive);
const sha256 = 'd8ee432490a4679a4edb0abbef2d3b7b0f1fc29a39398988c4bb5eeb8d2180a6';
assert.equal(createHash('sha256').update(bytes).digest('hex'), sha256, 'Unexpected Lua 1.0 archive checksum');

const destination = resolve(output);
mkdirSync(dirname(destination), { recursive: true });
const stage = mkdtempSync(join(dirname(destination), 'lua-source.'));
try {
  execFileSync('tar', ['-xzf', '-'], { cwd: stage, input: bytes });
  const source = join(stage, 'lua-1.0');
  copyFileSync(join(source, 'fixed', 'lex_yy.c'), join(source, 'lex_yy.c'));
  const patch = fileURLToPath(new URL('286bsd.patch', import.meta.url));
  execFileSync('patch', ['-s', '-l', '-p1', '-i', patch], { cwd: source, stdio: 'inherit' });
  mkdirSync(destination, { recursive: true });
  for (const name of ['README', 'hash.c', 'hash.h', 'inout.c', 'inout.h', 'lex_yy.c',
    'lua.h', 'opcode.c', 'opcode.h', 'table.c', 'table.h', 'y_tab.c', 'y_tab.h']) {
    copyFileSync(join(source, name), join(destination, name));
  }
} finally {
  rmSync(stage, { recursive: true, force: true });
}
