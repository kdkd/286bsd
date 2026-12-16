import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, bundle] = process.argv.slice(2);
const disk = join(scratch, 'subc.img');
const headers = readdirSync(join(bundle, 'include'), { recursive: true }).filter(name => name.endsWith('.h'));
const include = '/usr/local/share/subc/include';
const headerAlias = name => 'subc-' + name.replaceAll('/', '-');
const compilerSources = readdirSync(join(bundle, 'src'));

function put(name, source) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
}

for (const file of ['subc', 'subc-286.inc', 'subc-split.inc', 'link-subc.s', 'SubCmakefile']) {
  put(file, join(bundle, file));
}
for (const file of compilerSources) put(file, join(bundle, 'src', file));
for (const header of headers) put(headerAlias(header), join(bundle, 'include', header));
put('sample.c', 'ports/subc/example.c');

const optionSources = {
  'options/main.c': [
    '#include "local.h"',
    '#include <settings.h>',
    '#',
    '#  if defined EMPTY && !UNSET && ENABLED',
    '#if BASE > 39',
    '#error a previous command-line definition survived',
    '#elif BASE * 2 == 78 && (1 || (1 / 0))',
    '#\tdefine SELECTED BASE',
    '#elif 1 / 0',
    '#error a later branch was evaluated',
    '#else',
    '#error the matching branch was skipped',
    '#endif',
    '#else',
    '#if 1 / 0',
    '#error a nested inactive branch was evaluated',
    '#else',
    '#error an inactive nested else branch ran',
    '#endif',
    '#error the outer condition failed',
    '#endif',
    '#if 0 && (1 / 0)',
    '#error short circuit failed',
    '#endif',
    '#if ((BASE + 3) << 1) != 84 || (~0 & 15) != 15 || 43 % 41 != 2',
    '#error conditional arithmetic failed',
    '#endif',
    'int main(void) { return SELECTED + LOCAL + SETTING + ENABLED; }',
  ],
  'options/local.h': ['#include "./value.h"'],
  'options/value.h': ['#define LOCAL 1'],
  'options/first/settings.h': ['#define SETTING 1'],
  'options/second/settings.h': ['#define SETTING 9'],
  'options/invalid.c': ['#if 1 && (1 / 0)', '#endif'],
  'options/afterelse.c': ['#if 1', '#else', '#elif 1', '#endif'],
  'options/names.c': [
    '#define CONFIGURED_WORKER_RESOURCE_DESCRIPTOR_0A 40',
    '#define CONFIGURED_WORKER_RESOURCE_DESCRIPTOR_0B 2',
    'static int configured_worker_resource_descriptor_0a(void) {',
    '    return CONFIGURED_WORKER_RESOURCE_DESCRIPTOR_0A;',
    '}',
    'static int configured_worker_resource_descriptor_0b(void) {',
    '    return CONFIGURED_WORKER_RESOURCE_DESCRIPTOR_0B;',
    '}',
    'int main(void) {',
    '    return configured_worker_resource_descriptor_0a() +',
    '           configured_worker_resource_descriptor_0b();',
    '}',
  ],
  'options/names-link.s': [
    '%include "subc-286.inc"', '%include "names.s"', 'subc_program_end:',
  ],
  'options/name-too-long.c': ['int configured_worker_resource_descriptor_0ab;'],
  'options/initializers.c': [
    '#include <stdio.h>',
    'static int step(void) { static int value = 12; return ++value; }',
    'int main(void) {',
    '    FILE *stream = fopen("options/initial-byte", "r");',
    '    int first = step(), second = first + step();',
    '    char *message = "Open";',
    '    int *nothing = 1 - 1;',
    '    char marker = fgetc(stream);',
    '    if (fclose(stream) || marker != \'X\' || *message != \'O\' || nothing) return 1;',
    '    return first + second + 2;',
    '}',
  ],
  'options/initial-byte': ['X'],
  'options/location.c': [
    '#include <stdio.h>',
    '#include <string.h>',
    '#if !defined(__LINE__) || !defined(__FILE__) || __LINE__ != 3',
    '#error incorrect source location',
    '#endif',
    '#define EMPTY',
    '#define CALL_LINE __LINE__',
    '#if CALL_LINE != 8',
    '#error incorrect macro invocation line',
    '#endif',
    'static char source_name[] = __FILE__;',
    '#line 200 "virtual/source.c"',
    '#include "location.h"',
    '#if __LINE__ != 201',
    '#error incorrect line after include',
    '#endif',
    'int main(void) {',
    '    if (strcmp(source_name, "options/location.c")) return 1;',
    '    if (strcmp(__FILE__, "virtual/source.c")) return 2;',
    '    if (strcmp(header_name, "virtual/header.h")) return 3;',
    '    if (strcmp(nested_name, "options/nested/location.h")) return 4;',
    '    if (header_line != 301) return 5;',
    '    puts("Source locations passed");',
    '    return 42;',
    '}',
  ],
  'options/location.h': [
    '#line 300 "virtual/header.h"',
    '#include "nested/location.h"',
    'static char header_name[] = __FILE__;',
    'static int header_line = __LINE__ - 1;',
  ],
  'options/nested/location.h': ['static char nested_name[] = __FILE__;'],
  'options/splice.c': [
    '//'.padEnd(127, ' ') + '\\',
    'This physical line is part of the comment.',
    '#include \\',
    '    "splice.h"',
    '#if VALUE != \\',
    '\\',
    '    42',
    '#error multiline conditional failed',
    '#endif',
    'static char text[] = "line\\',
    'break \\\\";',
    'int ma\\',
    'in(void) {',
    '    if (text[4] != \'b\' || text[10] != \'\\\\\') return 1;',
    '    return VALUE;',
    '}',
  ],
  'options/splice.h': [
    '#define VALUE (20 + \\\r',
    '    22)\r',
    '#if __LINE__ != 3\r',
    '#error wrong physical line after CRLF splice\r',
    '#endif\r',
  ],
  'options/casts.c': [
    'typedef char byte;',
    'typedef int word;',
    'typedef byte *bytes;',
    'static int next(int *calls) { ++*calls; return 0x12ff; }',
    'int main(void) {',
    '    byte storage[2];',
    '    int calls = 0;',
    '    storage[0] = 0x8a;',
    '    storage[1] = 0x78;',
    '    if ((word)storage[0] != 0x8a) return 1;',
    '    if ((word)(byte)0x12ff != 0xff) return 2;',
    '    if ((word)(byte)next(&calls) != 0xff || calls != 1) return 3;',
    '    if (*(bytes)(void *)storage != 0x8a) return 4;',
    '    if (sizeof((byte)storage[0]) != 1 || sizeof((bytes)storage) != 2) return 5;',
    '    return 42;',
    '}',
  ],
  'options/cast-target.c': ['int main(void) { int x; (int)x = 1; return x; }'],
  'options/sizes.c': [
    'typedef unsigned char byte;',
    'struct pair { byte first; byte second; };',
    'union payload { byte bytes[3]; int word; };',
    'struct mixed { byte prefix; struct pair pair; union payload payload; byte suffix; };',
    'static int calls;',
    'static int next(void) { ++calls; return 0; }',
    'int main(void) {',
    '    byte bytes[5];',
    '    byte *p = bytes;',
    '    struct mixed record;',
    '    byte *raw = (byte *)&record;',
    '    if (sizeof bytes != 5 || sizeof (bytes) != 5) return 1;',
    '    if (sizeof *p != 1 || sizeof p[next()] != 1 || calls) return 2;',
    '    if (sizeof "ABC" != 4 || sizeof("a" "\\n") != 3) return 3;',
    '    if (sizeof (bytes + 0) != 2 || sizeof &bytes != 2) return 4;',
    '    if (sizeof (bytes)[0] != 1 || sizeof(p[0] + 1) != 2) return 5;',
    '    if (sizeof (calls)++ != 2 || sizeof next() != 2 || calls) return 6;',
    '    if (sizeof(sizeof bytes) != 2 || sizeof +*p != 2) return 7;',
    '    if (sizeof (unsigned char) != 1 || sizeof (void *) != 2 || sizeof(byte) != 1) return 8;',
    '    record.prefix = 11;',
    '    record.pair.first = 12;',
    '    record.pair.second = 13;',
    '    record.payload.word = 0x3412;',
    '    record.suffix = 14;',
    '    if (sizeof record.pair != 2 || sizeof record.payload != 4 || sizeof record != 10) return 9;',
    '    if (raw[0] != 11 || raw[1] != 12 || raw[2] != 13 || raw[8] != 14) return 10;',
    '    if (raw[4] != 0x12 || raw[5] != 0x34) return 11;',
    '    return 42;',
    '}',
  ],
  'options/size-function.c': [
    'int f(void) { return 0; }',
    'int main(void) { return sizeof f; }',
  ],
  'options/prototype.h': [
    'typedef int vector[2];',
    'struct record { int value; };',
    'int total(unsigned char, char *, int [], vector, struct record *);',
    'int invoke(int (*)());',
    'int check(char *, ...);',
  ],
  'options/prototype.c': [
    '#include "prototype.h"',
    'int total(unsigned char byte, char *key, int list[], vector pair, struct record *entry) {',
    '    return byte + (*key == \'A\') + list[0] + pair[1] + entry->value;',
    '}',
    'int invoke(int (*callback)()) { return callback(); }',
    'int check(char *text, ...) { return *text == \'B\'; }',
    'static int ten(void) { return 10; }',
    'int main(void) {',
    '    int list[2];',
    '    vector pair;',
    '    struct record entry;',
    '    list[0] = 7;',
    '    pair[1] = 8;',
    '    entry.value = 10;',
    '    return total(5, "A", list, pair, &entry) + invoke(ten) + check("B", 9);',
    '}',
  ],
  'options/prototype-mismatch.c': [
    'int sample(char *);',
    'int sample(int *value) { return *value; }',
  ],
  'options/prototype-definition.c': ['int missing(int) { return 0; }'],
  'options/labels.c': [
    'static int identity(int value) {',
    '    goto finish;',
    '    value = 0;',
    'finish:',
    '    return value;',
    '}',
    'static int check_args(int a, int b, int c, int d, int e) {',
    '    return a == 127 && b == -128 && c == 128 && d == -129 && e == -1;',
    '}',
    'int main(void) {',
    '    int sum = 0, visits = 0;',
    '    if (!check_args(127, -128, identity(128), -129, 0xffff)) return 3;',
    '    goto start;',
    '    sum = -1;',
    'start:',
    'again: {',
    '    sum += 9;',
    '    ++visits;',
    '    if (visits < 4) goto again;',
    '}',
    '    if (sum == 36) goto from_switch;',
    '    return 1;',
    '    switch (visits) {',
    '    from_switch:',
    '    case 4: goto sum;',
    '    default: return 2;',
    '    }',
    'sum:',
    'finish:',
    '    return identity(sum + 6);',
    '}',
  ],
  'options/label-duplicate.c': ['int f(void) { retry: { retry: return 0; } }'],
  'options/label-missing.c': [
    'int other(void) { retry: return 0; }',
    'int f(void) { goto retry; }',
  ],
};
const input = join(scratch, 'options-input');
for (const [path, lines] of Object.entries(optionSources)) {
  writeFileSync(input, lines.join('\n') + '\n');
  put(path.replaceAll('/', '-'), input);
}

const commands = [
  'cd /usr', `mkdir -p ${include}/sys`,
  ...headers.map(header => `mv ${headerAlias(header)} ${include}/${header}`),
  'time make -f SubCmakefile rebuild',
  'mv subc subc.seed', 'mv subc.new subc',
  'time make -f SubCmakefile rebuild', 'cmp subc subc.new',
  'file subc.new', 'size subc.new',
  ...compilerSources.filter(file => file.endsWith('.c')).map(file => {
    const module = file.slice(0, -2);
    return 'rm ' + module + '-text.s ' + module + '-data.s';
  }),
  './subc.new sample.c > sample.s', 'as -O -b -o sample sample.s',
  './sample; test "$?" -eq 42',
  'mkdir -p options/first options/second options/nested',
  ...Object.keys(optionSources).map(path => `mv ${path.replaceAll('/', '-')} ${path}`),
  './subc.new -D BASE=4 -DBASE=39 -DEMPTY= -DENABLED -I options/first -Ioptions/second options/main.c > options.s',
  'as -O -b -o options.bin options.s', './options.bin; test "$?" -eq 42',
  './subc.new -D 9BASE options/main.c > rejected.s; test "$?" -eq 2',
  './subc.new -I; test "$?" -eq 2',
  './subc.new options/invalid.c > rejected.s; test "$?" -eq 1',
  './subc.new options/afterelse.c > rejected.s; test "$?" -eq 1',
  './subc.new -c 999 options/names.c > names.s',
  'as -O -b -o names.bin options/names-link.s', './names.bin; test "$?" -eq 42',
  './subc.new options/name-too-long.c > rejected.s; test "$?" -eq 1',
  './subc.new options/initializers.c > initializers.s',
  'as -O -b -o initializers initializers.s', './initializers; test "$?" -eq 42',
  './subc.new options/location.c > location.s',
  'as -O -b -o location location.s', './location; test "$?" -eq 42',
  './subc.new -E options/location.c > location-expanded.c',
  './subc.new -M options/location.c',
  './subc.new location-expanded.c > location.s',
  'as -O -b -o location location.s', './location; test "$?" -eq 42',
  './subc.new options/splice.c > splice.s',
  'as -O -b -o splice splice.s', './splice; test "$?" -eq 42',
  './subc.new -E options/splice.c > splice-expanded.c',
  './subc.new splice-expanded.c > splice.s',
  'as -O -b -o splice splice.s', './splice; test "$?" -eq 42',
  'rm splice.s splice-expanded.c splice options/splice.c options/splice.h',
  './subc.new options/casts.c > casts.s',
  'as -O -b -o casts casts.s', './casts; test "$?" -eq 42',
  './subc.new options/cast-target.c > rejected.s; test "$?" -eq 1',
  './subc.new options/sizes.c > sizes.s',
  'as -O -b -o sizes sizes.s', './sizes; test "$?" -eq 42',
  './subc.new options/size-function.c > rejected.s; test "$?" -eq 1',
  './subc.new options/prototype.c > prototype.s',
  'as -O -b -o prototype prototype.s', './prototype; test "$?" -eq 42',
  './subc.new options/prototype-mismatch.c > rejected.s; test "$?" -eq 1',
  './subc.new options/prototype-definition.c > rejected.s; test "$?" -eq 1',
  './subc.new options/labels.c > labels.s',
  'as -O -b -o labels labels.s', './labels; test "$?" -eq 42',
  './subc.new options/label-duplicate.c > rejected.s; test "$?" -eq 1',
  './subc.new options/label-missing.c > rejected.s; test "$?" -eq 1',
];
const log = execFileSync(process.execPath, [
  'tools/at-probe.mjs', '--cf-image', disk, '--ram', '8M', '--command-wait', '240',
  ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(log, /subc\.new: 286BSD native i286 executable, separate instruction and data segments/);
assert.match(log, /\r\nSubC compiled this structure on 286BSD\r\n/);
const size = log.match(/\r\n(\d+) (\d+) (\d+) +subc\.new\r\n/);
assert.ok(size && Number(size[1]) > 48 * 1024 && Number(size[3]) > 16 * 1024, log);
assert.match(log, /invalid division in conditional/);
assert.match(log, /'#elif' after '#else'/);
assert.match(log, /identifier too long: configured_worker_resource_descriptor_0a/);
assert.equal(log.match(/\r\nSource locations passed\r\n/g)?.length, 2, log);
assert.match(log, /\r\nlocation\.o: options\/location\.c [^\r\n]* options\/location\.h options\/nested\/location\.h\r\n/);
assert.match(log, /lvalue expected in assignment/);
assert.match(log, /cannot compute sizeof object/);
assert.match(log, /declaration does not match prior prototype: sample/);
assert.match(log, /parameter name required in definition of: missing/);
assert.match(log, /duplicate label: retry/);
assert.match(log, /undefined label: retry/);
console.log(`SubC rebuilt itself in the guest with ${size[1]} bytes of text, ${size[2]} bytes of initialized data and ${size[3]} bytes of BSS.`);
console.log('The rebuilt compiler used ordered include paths, command-line definitions and conditional directives.');
console.log('The native compiler and assembler kept identifiers distinct through 40 characters.');
console.log('Automatic initializers called functions and ran in declaration order.');
console.log('Source location macros tracked include files, macro invocations and #line directives.');
console.log('Backslash continuations joined LF and CRLF source before tokenization and preprocessing.');
console.log('Casts through typedefs load values at their original widths and narrow byte results.');
console.log('sizeof handles arrays, string literals and unary operands without evaluating them.');
console.log('Prototypes accept unnamed parameters and check later function definitions.');
console.log('Goto handles forward and backward jumps, and labels are local to their function.');
