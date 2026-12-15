import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { shellBinary } from '../../tools/cf-layout.mjs';

const [shellImage] = process.argv.slice(2);
const { values, imports } = shellBinary(readFileSync(shellImage));
const definitions = ['abi.inc', 'cc-layout.inc'].flatMap(name =>
  [...readFileSync(new URL('../../src/' + name, import.meta.url), 'ascii')
    .matchAll(/^\s*%define (\w+)\s+(0x[0-9a-f]+|\d+)\s*$/gmi)]);
const constants = new Map(definitions.map(([_, name, value]) => [name, Number(value)]));
const decimal = constants.get('CC_DECIMAL_TARGET');
const entries = [
  ['fopen', 2], ['fclose', 1], ['ferror', 1], ['fgetc', 1], ['fputc', 2],
  ['fgets', 3], ['fputs', 2], ['fread', 4], ['fwrite', 4],
  ['malloc', 1], ['calloc', 2], ['realloc', 2], ['free', 1],
  ['printf', 1, true], ['fprintf', 2, true], ['snprintf', 3, true],
];
const libraryEntries = entries.map(([name, count, variadic]) => {
  const offset = 3 * (constants.get(`CC_${name.toUpperCase()}_TARGET`) - decimal);
  assert.ok(Number.isInteger(offset) && offset > 0 && offset <= 0xffff, `Invalid library entry ${name}`);
  return [`C${name}:`, variadic ? `    mov ax, ${count}` : `    xor ax, ax\n    mov cx, ${count}`,
    `    mov dx, ${offset}`, '    jmp subc_library_call'].join('\n');
}).join('\n\n');
const argv = values.get('worker_argv');
const fields = {
  origin: values.get('native_exec_heap_origin') - 8,
  tag: values.get('native_exec_heap_tag'),
  argv,
  argc: values.get('worker_argc'),
  // Leave room for the NULL terminator and keep the stack word-aligned.
  argvBytes: (values.get('worker_args') - argv + 3) & ~1,
  puts: imports.get('compiler_lib_puts') - imports.get('compiler_worker_image'),
  librarySelector: constants.get('WORKER_LIBRARY_SELECTOR'),
};
assert.ok(fields.puts < values.get('worker_image_bytes'));

const template = readFileSync(new URL('runtime.asm', import.meta.url), 'ascii');
process.stdout.write(template.replace(/@(\w+)@/g, (_, name) => {
  if (name === 'libraryEntries') return libraryEntries;
  const value = fields[name];
  assert.ok(Number.isInteger(value) && value > 0 && value <= 0xffff, `Invalid ABI value for ${name}`);
  return value;
}));
