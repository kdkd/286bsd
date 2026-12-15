import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';

const [disk, program] = process.argv.slice(2);
execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'regex-check', program]);
const serial = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command', '/usr/regex-check', '--check-status',
], { encoding: 'latin1' });
assert.match(serial, /\r\nBSD regex passed\r\n/);
console.log('Passed: BSD regex captures, backreferences, long patterns, binary input, and error bounds.');
