import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { decodeUu } from './uu.mjs';

const [, , logPath, binaryPath] = process.argv;
const transcript = readFileSync(logPath, 'latin1');
const report = transcript.split('begin 644 NATIVE.COM')[0];
assert.ok(report.includes('bytes of 80286 code') && report.includes('Native 286 C program ran'), report);
assert.ok(report.includes('Mounted read-only /usr/src overlay'), 'The test did not mount the DOS-staged source tree');
assert.ok(report.includes('ram-home       /home'), 'A native 286 binary did not read /etc/fstab');
assert.ok(report.includes('\r\n286BSD/i286 (at286)\r\n'), 'A native 286 binary did not create and read a RAM file');
assert.ok(transcript.endsWith('at286% '), 'The test kernel did not return to its console shell');
const rebuilt = decodeUu(transcript, 'NATIVE.COM');
assert.ok(rebuilt.equals(readFileSync(binaryPath)), 'The rebuilt AT image differs from the stock image');
console.log('Passed: FreeDOS on the emulated 286 compiled and ran C, then rebuilt the stock AT COM (' + rebuilt.length + ' bytes).');
