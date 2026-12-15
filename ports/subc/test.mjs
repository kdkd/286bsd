import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [scratch, tools] = process.argv.slice(2);
const disk = join(scratch, 'subc.img');

function put(name, source) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
}

put('subc', join(tools, 'subc'));
put('subc-286.inc', join(tools, 'subc-286.inc'));
put('subc-example.c', 'ports/subc/example.c');
const larger = Array.from({length: 36}, (_, i) => `
static int station${i}(int reading)
{
    int offset = ${i};
    reading += offset;
    reading += 7;
    reading -= 5;
    reading += 4;
    reading -= 3;
    reading += 2;
    reading -= 1;
    return reading;
}
`).join('') + '\nint main(void) { return station35(20); }\n';
assert.ok(Buffer.byteLength(larger) > 6383);
const large = join(scratch, 'subc-large.c');
writeFileSync(large, larger);
put('subc-large.c', large);
const invalid = join(scratch, 'subc-invalid.c');
writeFileSync(invalid, 'int main(void) { return undeclared_name; }\n');
put('subc-invalid.c', invalid);

const commands = [
  'cd /usr',
  './subc subc-example.c > subc-example.s',
  'as -O -b -o subc-example subc-example.s',
  './subc-example; test "$?" -eq 42',
  './subc subc-large.c > subc-large.s',
  'as -O -b -o subc-large subc-large.s',
  'size subc-large',
  './subc-large; test "$?" -eq 59',
  './subc subc-invalid.c > subc-invalid.s; test "$?" -eq 1',
];
const result = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command-wait', '120', ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(result, /\r\nSubC compiled this structure on 286BSD\r\n/);
const largeText = result.match(/\r\n(\d+) 0 0 +subc-large\r\n/);
assert.ok(largeText && Number(largeText[1]) > 3392, result);
assert.match(result, /error: subc-invalid\.c: 1: .*undeclared_name/);
console.log(`Passed: SubC and the native assembler built a structure example and ${largeText[1]} bytes of code from a larger C file.`);
