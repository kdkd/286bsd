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
const headers = ['ctype.h', 'stdio.h', 'stdlib.h', 'string.h'];
for (const header of headers) put(`subc-${header}`, join(tools, 'include', header));
const library = join(scratch, 'subc-library.c');
writeFileSync(library, `#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int check_stack(FILE *input)
{
    char scratch[2300];
    memset(scratch, 2, sizeof(scratch));
    return scratch[2299] == 2 && !ferror(input) && !ferror(stdout);
}

int main(void)
{
    FILE *input;
    char *data, *grown, *zeroes;
    char message[20];

    data = (char *)malloc(8);
    if (!data) return 1;
    input = fopen("subc-data.txt", "r");
    if (!input) return 2;
    if (!check_stack(input)) return 18;
    if (fread(data, 1, 4, input) != 4 || feof(input) || fgetc(input) != 10) return 3;
    if (fgetc(input) != EOF || !feof(input) || ferror(input) || fclose(input)) return 3;
    data[4] = 0;
    grown = (char *)realloc(data, 64);
    zeroes = (char *)calloc(4, 2);
    if (!grown || !zeroes || zeroes[7]) return 4;
    if (snprintf(message, sizeof(message), "%s %04d", grown, 286) != 9) return 5;
    if (fprintf(stdout, "stdio: %s\\n", message) < 0) return 6;
    printf("characters: %c %c %%\\n", grown[0], grown[3]);
    if (strlen(grown) != 4 || strcmp(grown, "disk") || strcmp("A", "B") >= 0) exit(7);
    if (strchr(grown, 's') != grown+2 || strchr(grown, 'z') || strchr(grown, 0) != grown+4) exit(8);
    if (strcpy(message, grown) != message || strcat(message, " file") != message) exit(9);
    if (strcmp(message, "disk file") || memcpy(grown, message, 10) != grown) exit(10);
    if (memset(message, 'x', 20) != message || message[19] != 'x') exit(11);
    if (strncpy(message, grown, 12) != message || strcmp(message, "disk file") || message[11]) exit(12);
    if (strncmp(message, "disk files", 9) || strncmp("a", "b", 1) >= 0) exit(19);
    if (strrchr(message, 'i') != message+6 || strrchr(message, 0) != message+9) exit(20);
    if (strstr(message, "") != message || strstr(message, "file") != message+5 || strstr(message, "folders")) exit(21);
    if (strncat(message, " room", 2) != message || strcmp(message, "disk file r")) exit(22);
    if (memmove(message+1, message, 12) != message+1 || strcmp(message+1, "disk file r")) exit(23);
    if (memmove(message, message+1, 12) != message || strcmp(message, "disk file r")) exit(24);
    if (memchr(message, ' ', 4) || memchr(message, ' ', 5) != message+4) exit(25);
    if (memcmp(message, "disk something", 5) || memcmp("\\377", "\\001", 1) <= 0) exit(26);
    if (!isalnum('z') || !isalnum('0') || isalnum('@') || isalnum(EOF) || isalpha(321)) exit(13);
    if (!isdigit('9') || isdigit(':') || !isprint(' ') || isprint(127) || isprint(EOF)) exit(14);
    if (!isspace(13) || !isspace(' ') || isspace(14) || !isxdigit('F') || isxdigit('g')) exit(15);
    if (tolower('Q') != 'q' || tolower(EOF) != EOF || atoi(" -286") != -286 || abs(-286) != 286) exit(16);
    if (putchar('!') != '!' || putchar(10) != 10) exit(17);
    free(grown);
    free(zeroes);
    exit(42);
}
`);
put('subc-library.c', library);
const data = join(scratch, 'subc-data.txt');
writeFileSync(data, 'disk\n');
put('subc-data.txt', data);
for (const [name, contents] of [
  ['module-a.c', `static int local[] = { 20, 1 };
static int step(int reading) { return local[0] + local[1] + reading; }
int helper(int reading);
int main(void) { return step(10) + helper(3); }
`],
  ['module-b.c', `static int local[] = { 7, 1 };
static int step(int reading);
int helper(int reading) { return step(reading); }
static int step(int reading) { return local[0] + local[1] + reading; }
`],
  ['subc-link.s', `%include "subc-286.inc"
%include "module-a.s"
%include "module-b.s"
subc_program_end:
`],
]) {
  const path = join(scratch, name);
  writeFileSync(path, contents);
  put(name, path);
}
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
  'mkdir -p /usr/local/share/subc/include',
  ...headers.map(header => `mv subc-${header} /usr/local/share/subc/include/${header}`),
  './subc subc-library.c > subc-library.s',
  'as -O -b -o subc-library subc-library.s',
  './subc-library; test "$?" -eq 42',
  './subc -c 1 module-a.c > module-a.s',
  './subc -c 2 module-b.c > module-b.s',
  'as -O -b -o subc-linked subc-link.s',
  './subc-linked; test "$?" -eq 42',
  './subc -c 1000 module-a.c; test "$?" -eq 2',
  './subc subc-invalid.c > subc-invalid.s; test "$?" -eq 1',
  './subc absent.c; test "$?" -eq 1',
];
const result = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command-wait', '120', ...commands.flatMap(command => ['--command', command]), '--check-status',
], { encoding: 'latin1' });
assert.match(result, /\r\nSubC compiled this structure on 286BSD\r\n/);
const largeText = result.match(/\r\n(\d+) 0 0 +subc-large\r\n/);
assert.ok(largeText && Number(largeText[1]) > 3392, result);
assert.match(result, /\r\nstdio: disk 0286\r\ncharacters: d k %\r\n!\r\n/);
assert.match(result, /error: subc-invalid\.c: 1: .*undeclared_name/);
assert.match(result, /subc: cannot open absent\.c/);
console.log(`Passed: SubC built a ${largeText[1]}-byte executable, used the C library, and linked two C files with independent static symbols.`);
