import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { shellBinary } from '../../tools/cf-layout.mjs';

const [shellImage, mode, ...extra] = process.argv.slice(2);
assert.ok(shellImage && (!mode || mode === '--split') && extra.length === 0,
  'Usage: node ports/subc/runtime.mjs SHELL.BIN [--split]');
const { values, imports } = shellBinary(readFileSync(shellImage));
const definitions = ['abi.inc', 'cc-layout.inc'].flatMap(name =>
  [...readFileSync(new URL('../../src/' + name, import.meta.url), 'ascii')
    .matchAll(/^\s*%define (\w+)\s+(0x[0-9a-f]+|\d+)\s*$/gmi)]);
const constants = new Map(definitions.reverse().map(([_, name, value]) => [name, Number(value)]));
const decimal = constants.get('CC_DECIMAL_TARGET');
const prefix = mode === '--split' ? 'C_' : 'C';
// Keep the installed runtime complete. The compiler links only the entries it uses.
const unusedByCompiler = new Set([
  'feof', 'fgets', 'calloc', 'realloc',
  'strstr', 'strcat', 'strncat', 'memmove', 'memchr', 'memcmp',
]);
function runtimeEntry(name, body) {
  return unusedByCompiler.has(name)
    ? '%ifndef SUBC_COMPILER_RUNTIME\n' + body + '\n%endif'
    : body;
}
const entries = [
  ['fopen', 2], ['fclose', 1], ['feof', 1], ['ferror', 1], ['fgetc', 1], ['fputc', 2],
  ['fgets', 3], ['fputs', 2], ['fread', 4], ['fwrite', 4],
  ['malloc', 1], ['calloc', 2], ['realloc', 2], ['free', 1],
  ['printf', 1, true], ['fprintf', 2, true], ['snprintf', 3, true],
];
const libraryEntries = entries.map(([name, count, variadic]) => {
  const offset = 3 * (constants.get(`CC_${name.toUpperCase()}_TARGET`) - decimal);
  assert.ok(Number.isInteger(offset) && offset > 0 && offset <= 0xffff, `Invalid library entry ${name}`);
  return runtimeEntry(name, [`${prefix}${name}:`, variadic ? `    mov ax, ${count}` : `    xor ax, ax\n    mov cx, ${count}`,
    `    mov dx, ${offset}`, '    jmp subc_library_call'].join('\n'));
}).join('\n\n');
const memorySource = readFileSync(new URL('../../src/worker-memory.inc', import.meta.url), 'ascii');
const memoryEntries = [
  ['strchr', 'si', 'dx'], ['strrchr', 'si', 'dx'], ['strstr', 'bx', 'dx'],
  ['strcpy', 'di', 'si'], ['strcat', 'di', 'si'], ['strncpy', 'di', 'si', 'cx'],
  ['strncat', 'di', 'si', 'bx'], ['memcpy', 'di', 'si', 'cx'], ['memmove', 'di', 'si', 'cx'],
  ['memset', 'di', 'ax', 'cx'], ['memchr', 'di', 'ax', 'cx'], ['memcmp', 'si', 'di', 'cx'],
].map(([name, ...registers]) => {
  const body = memorySource.match(new RegExp(`^%macro worker_${name} 0\n([\\s\\S]*?)^%endmacro`, 'm'));
  assert.ok(body, `Missing worker routine ${name}`);
  const args = registers.map((register, i) => `    mov ${register}, [bp+${4 + 2 * i}]\n`).join('');
  return runtimeEntry(name, `${prefix}${name}:\n    call subc_memory_setup\n${args}` +
    body[1].replaceAll('%%', `subc_${name}_`) + '    jmp subc_memory_return');
}).join('\n\n');
function workerRoutine(name) {
  const address = imports.get(`compiler_lib_${name}`);
  const offset = address - imports.get('compiler_worker_image');
  if (offset >= 0 && offset < values.get('worker_image_bytes')) return offset;
  const extended = address - imports.get('compiler_worker_extensions');
  assert.ok(extended >= 0 && extended < values.get('worker_extensions_bytes'), `Invalid worker routine ${name}`);
  return constants.get('WORKER_EXT') + extended;
}
const descriptorEntries = [
  ['open', 2], ['read', 3], ['write', 3], ['lseek', 3], ['getcwd', 2],
  ['stat', 2], ['fstat', 2], ['kill', 2],
  ['chdir', 1], ['unlink', 1], ['close', 0], ['isatty', 0],
].map(([name, stackWords]) => {
  // The worker helpers take Pascal-order stack arguments or one word in AX.
  const args = stackWords ? Array.from({ length: stackWords }, (_, word) =>
    `    push word [bp+${4 + 2 * word}]`) : ['    mov ax, [bp+4]'];
  return [`${prefix}${name}:`, '    push bp', '    mov bp, sp', '    push bx', ...args,
    `    call ${workerRoutine(name)}`, '    pop bx', '    pop bp', '    ret'].join('\n');
}).join('\n\n');
const argv = values.get('worker_argv');
const origin = values.get('native_exec_heap_origin');
const tag = values.get('native_exec_heap_tag');
const splitFlag = constants.get('SPLIT_EXEC_DATA_FLAG');
const header = mode === '--split'
  ? `%define SUBC_DATA_BASE ${origin}\ndw 0x286c, subc_program_end - subc_entry, ${splitFlag} | (subc_data_end - SUBC_DATA_BASE), ${tag}`
  : `dw 0x286c, subc_program_end - subc_entry, 0, ${tag}`;
const fields = {
  origin: origin - 8,
  argv,
  argc: values.get('worker_argc'),
  // Leave room for the NULL terminator and keep the stack word-aligned.
  argvBytes: (values.get('worker_args') - argv + 3) & ~1,
  ...Object.fromEntries(['puts', 'strlen', 'strcmp', 'strncmp', 'atoi'].map(name => [name, workerRoutine(name)])),
  syscall: constants.get('SYSCALL'),
  exit: constants.get('SYS_EXIT'),
  getdirentries: constants.get('SYS_GETDIRENTRIES'),
  dirfsid: constants.get('SYS_DIRFSID'),
  seek32: constants.get('SYS_LSEEK32'),
  fork: constants.get('SYS_FORK'),
  waitpid: constants.get('SYS_WAITPID'),
  librarySelector: constants.get('WORKER_LIBRARY_SELECTOR'),
};

const template = readFileSync(new URL('runtime.asm', import.meta.url), 'ascii');
process.stdout.write(template.replace(/@(\w+)@/g, (_, name) => {
  if (name === 'prefix') return prefix;
  if (name === 'header') return header;
  if (name === 'libraryEntries') return libraryEntries;
  if (name === 'memoryEntries') return memoryEntries;
  if (name === 'descriptorEntries') return descriptorEntries;
  const value = fields[name];
  assert.ok(Number.isInteger(value) && value > 0 && value <= 0xffff, `Invalid ABI value for ${name}`);
  return value;
}));
