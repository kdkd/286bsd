import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { appendFileSync, closeSync, copyFileSync, mkdirSync, openSync, readFileSync, readdirSync, renameSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { shellBinary } from '../../tools/cf-layout.mjs';

const [shellPath, stagePath, outputPath, ...sources] = process.argv.slice(2);
assert.ok(shellPath && stagePath && outputPath && sources.length > 0, 'Pass the shell, source staging directory, build directory and C sources');
const shell = resolve(shellPath);
const { values } = shellBinary(readFileSync(shell));
const stage = resolve(stagePath);
const output = resolve(outputPath);
const runtime = fileURLToPath(new URL('runtime.mjs', import.meta.url));
const headerDir = fileURLToPath(new URL('include/', import.meta.url));
const headers = readdirSync(headerDir).filter(name => name.endsWith('.h'));
const sourceHeaders = readdirSync(stage).filter(name => name.endsWith('.h'));
const units = sources.map(source => source.slice(0, -2));
const include = suffix => units.map(unit => `%include "${unit}-${suffix}.s"`);
const assembly = units.map((unit, index) => [
  '-s', String(index + 1), sources[index], `${unit}-data.s`,
]);

mkdirSync(join(stage, 'include'));
for (const name of headers) copyFileSync(join(headerDir, name), join(stage, 'include', name));
appendFileSync(join(stage, 'sys.h'), '#define SUBC_SELF_HOST 1\n');
const host = join(stage, 'subc-host');
execFileSync(process.env.HOST_CC || 'cc', [
  '-std=gnu89', '-O2', '-Wno-deprecated-non-prototype', '-Wno-int-conversion',
  `-DSCCDIR=${JSON.stringify(stage)}`, '-o', host, ...sources,
], { cwd: stage, stdio: 'inherit' });

for (const [index, args] of assembly.entries()) {
  const textFile = openSync(join(stage, `${units[index]}-text.s`), 'wx');
  try {
    execFileSync(host, args, { cwd: stage, stdio: ['ignore', textFile, 'inherit'] });
  } finally {
    closeSync(textFile);
  }
}

for (const [name, flags] of [['subc-286.inc', []], ['subc-split.inc', ['--split']]]) {
  writeFileSync(join(stage, name), execFileSync(process.execPath, [runtime, shell, ...flags]));
}
writeFileSync(join(stage, 'link-subc.s'), [
  '%include "subc-split.inc"', ...include('text'),
  'subc_program_end:', 'subc_data_start:', ...include('data'), 'subc_initialized_end:',
  'absolute SUBC_DATA_BASE + subc_initialized_end - subc_data_start',
  '%define SUBC_ONLY_BSS 1', ...include('data'), 'subc_data_end:', '',
].join('\n'));
writeFileSync(join(stage, 'SubCmakefile'), [
  'rebuild:',
  ...assembly.map((args, index) => `\t./subc ${args.join(' ')} > ${units[index]}-text.s`),
  '\tas -O -p -b -o subc.new link-subc.s', '',
].join('\n'));

const seed = join(stage, 'subc');
execFileSync(process.env.NASM || 'nasm', ['-f', 'bin', '-o', seed, 'link-subc.s'], { cwd: stage, stdio: 'inherit' });
const image = readFileSync(seed);
const codeBytes = image.readUInt16LE(2);
const dataBytes = image.readUInt16LE(4) & 0x7fff;
const initialized = image.length - 8 - codeBytes;
assert.ok(image.readUInt16LE(0) === 0x286c && (image.readUInt16LE(4) & 0x8000) !== 0 &&
  image.length <= 65024 && codeBytes > 0 && codeBytes + values.get('native_exec_heap_origin') < 65536 &&
  initialized >= 0 && initialized <= dataBytes,
  `The SubC seed exceeds the split native executable format (${codeBytes} text bytes, ${image.length} file bytes)`);

mkdirSync(join(output, 'src'), { recursive: true });
mkdirSync(join(output, 'include'), { recursive: true });
for (const name of [...sources, ...sourceHeaders]) copyFileSync(join(stage, name), join(output, 'src', name));
for (const name of headers) copyFileSync(join(headerDir, name), join(output, 'include', name));
for (const name of ['subc-286.inc', 'subc-split.inc', 'link-subc.s', 'SubCmakefile']) {
  copyFileSync(join(stage, name), join(output, name));
}
renameSync(seed, join(output, 'subc'));
console.log(`SubC seed holds ${codeBytes} bytes of text and ${dataBytes} bytes of data and BSS.`);
