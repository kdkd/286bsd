import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, bundle] = process.argv.slice(2);
const disk = join(scratch, 'subc.img');
const headers = readdirSync(join(bundle, 'include'));
const include = '/usr/local/share/subc/include';

function put(name, source) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
}

for (const file of ['subc', 'subc-286.inc', 'subc-split.inc', 'link-subc.s', 'SubCmakefile']) {
  put(file, join(bundle, file));
}
for (const file of readdirSync(join(bundle, 'src'))) put(file, join(bundle, 'src', file));
for (const header of headers) put(`subc-${header}`, join(bundle, 'include', header));
put('sample.c', 'ports/subc/example.c');

const optionSources = {
  'options/main.c': [
    '#include "local.h"',
    '#include <settings.h>',
    '#ifndef EMPTY',
    '#error EMPTY should be defined',
    '#endif',
    'int main(void) { return BASE + LOCAL + SETTING + ENABLED; }',
  ],
  'options/local.h': ['#include "./value.h"'],
  'options/value.h': ['#define LOCAL 1'],
  'options/first/settings.h': ['#define SETTING 1'],
  'options/second/settings.h': ['#define SETTING 9'],
};
const input = join(scratch, 'options-input');
for (const [path, lines] of Object.entries(optionSources)) {
  writeFileSync(input, lines.join('\n') + '\n');
  put(path.replaceAll('/', '-'), input);
}

const commands = [
  'cd /usr', `mkdir -p ${include}`,
  ...headers.map(header => `mv subc-${header} ${include}/${header}`),
  'time make -f SubCmakefile rebuild',
  'mv subc subc.seed', 'mv subc.new subc',
  'time make -f SubCmakefile rebuild', 'cmp subc subc.new',
  'file subc.new', 'size subc.new',
  './subc.new sample.c > sample.s', 'as -O -b -o sample sample.s',
  './sample; test "$?" -eq 42',
  'mkdir -p options/first options/second',
  ...Object.keys(optionSources).map(path => `mv ${path.replaceAll('/', '-')} ${path}`),
  './subc.new -D BASE=4 -DBASE=39 -DEMPTY= -DENABLED -I options/first -Ioptions/second options/main.c > options.s',
  'as -O -b -o options.bin options.s', './options.bin; test "$?" -eq 42',
  './subc.new -D 9BASE options/main.c > rejected.s; test "$?" -eq 2',
  './subc.new -I; test "$?" -eq 2',
];
const log = execFileSync(process.execPath, [
  'tools/at-probe.mjs', '--cf-image', disk, '--ram', '8M', '--command-wait', '240',
  ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(log, /subc\.new: 286BSD native i286 executable, separate instruction and data segments/);
assert.match(log, /\r\nSubC compiled this structure on 286BSD\r\n/);
const size = log.match(/\r\n(\d+) (\d+) (\d+) +subc\.new\r\n/);
assert.ok(size && Number(size[1]) > 48 * 1024 && Number(size[3]) > 16 * 1024, log);
console.log(`SubC rebuilt itself in the guest with ${size[1]} bytes of text, ${size[2]} bytes of initialized data and ${size[3]} bytes of BSS.`);
console.log('The rebuilt compiler resolved local and ordered include paths and used the command-line definitions.');
