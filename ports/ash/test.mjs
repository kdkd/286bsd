import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';

const [scratch, program, model] = process.argv.slice(2);
const split = model === '--split';
const disk = join(scratch, 'disk.img');

function put(name, path) {
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
}

put('ash', program);
const variableStress = split
  ? Array.from({ length: 480 }, (_, index) =>
    `HEAP_TEST_${index}=abcdefghijklmnopqrstuvwxyz`).join('\n') +
    '\necho "stress=$HEAP_TEST_0/$HEAP_TEST_479"\n'
  : Array.from({ length: 320 }, (_, index) =>
    `demo${index}=a_value_of_twenty_chars`).join('\n') + '\n';
const dosHeader = '#!/bin/sh\r\n';
// Put the following CR in the last byte of the 512-byte input buffer.
const dosScript = dosHeader + '#' + 'x'.repeat(510 - dosHeader.length) + '\r\n' +
  "if true\r\nthen\r\n    echo DOS script passed\r\n    echo 'literal\rCR'\r\nfi\r\n";
const largeCase = 'case target in\n' + Array.from({ length: 104 }, (_, index) =>
  `item${index}) exit 7 ;;\n`).join('') + 'target) echo large case passed ;;\nesac\n';
const block = Array.from({ length: 192 }, (_, i) =>
  'abcdefghijklmnopqrstuvwxyz0123456789'[(i * 17 + (i * i >> 7)) % 36]).join('');
for (const [name, content] of [
  ['ash-heap.sh', variableStress],
  ['ash-dos.sh', dosScript],
  ['ash-case.sh', largeCase],
  ['ash-packed.sh', [
    "base='" + 'abcdefgh'.repeat(96) + "'",
    'large="$base"',
    'test "${large:+set}" = set && test "${large:-empty}" = "$base" || exit 71',
    "set | grep -x 'large=.*' | wc -c",
    "use_local() { local large='inner'; test \"$large\" = inner; }",
    'use_local && test "$large" = "$base" || exit 72',
    '(test "$large" = "$base") || exit 73',
    'export large',
    'test "$large" = "$base" || exit 74',
    'unset large base',
    "words='" + 'abcdefg '.repeat(64) + "'",
    'set -- $words',
    'test "$#" = 64 && test "$1" = abcdefg || exit 75',
    'unset words',
    ...(split ? [
      `seed='${block.repeat(4)}'`,
      'missing=',
      'false',
      'joined="prefix $seed\\$literal${missing} $seed suffix"',
      'test "$?" = 0 || exit 77',
      String.raw`test "$joined" = "prefix $seed\$literal $seed suffix" || exit 78`,
      `reference='${block.repeat(4)}'`,
      'unset seed',
      'shadow_joined() { local joined=inner; test "$joined" = inner; }',
      'shadow_joined || exit 79',
      'rejoined="$joined"',
      'unset joined',
      'export rejoined',
      String.raw`test "$rejoined" = "prefix $reference\$literal $reference suffix" || exit 80`,
      'unset rejoined missing reference',
      "chunk='" + 'abcdefgh'.repeat(64) + "'",
      ...Array.from({ length: 28 }, (_, i) => `packed_${i}="$chunk$chunk$chunk$chunk"`),
      'test "$packed_0" = "$packed_27" || exit 76',
    ] : []),
    'echo packed storage passed',
    '',
  ].join('\n')],
  ['ash-assignment.sh', [
    "seed='" + 'abcdefgh'.repeat(split ? 190 : 24) + "'",
    'hold="$seed$seed"',
    'test "$hold" = "$seed$seed" || exit 67',
    'other="$hold$seed"',
    'hold="$seed"',
    'test "$other" = "$seed$seed$seed" && test "$hold" = "$seed" || exit 68',
    'readonly hold',
    '(hold="$other") 2>/dev/null && exit 69',
    'test "$hold" = "$seed" || exit 70',
    'unset other seed',
    'echo long assignment passed',
    '',
  ].join('\n')],
  ['ash-printf.sh', [
    'command -v printf | grep -x printf || exit 54',
    "text='" + 'abc'.repeat(split ? 341 : 120) + "'",
    'result=$(printf "%b" "$text")',
    'test "$result" = "$text" || exit 55',
    'unset result',
    'result=$(printf "%s" "$text")',
    'test "$result" = "$text" || exit 56',
    'unset result text',
    'result=$(printf "[%8.4b]" abcdef)',
    'test "$result" = "[    abcd]" || exit 57',
    "result=$(printf '%b ignored' 'abc\\cdef')",
    'test "$result" = abc || exit 58',
    'printf "%d" bad >/dev/null 2>&1',
    'test "$?" = 1 || exit 59',
    'result=$(printf "%d" 33)',
    'test "$?" = 0 && test "$result" = 33 || exit 60',
    'echo builtin printf passed',
    '',
  ].join('\n')],
  ['ash-trap-error.sh', [
    'trap \'echo "trap observed $?"\' 0',
    'echo cannot-run >&99',
    'echo survived fatal redirection',
    '',
  ].join('\n')],
  ['ash-kill.sh', [
    'test "$(kill -l)" = "INT KILL TERM STOP CONT" || exit 1',
    'test "$(kill -l 143)" = TERM || exit 2',
    '(read unused; test "$?" -eq 1) &',
    'wait "$!" || exit 11',
    '/tmp/waiter &',
    'pid=$!',
    'kill -0 "$pid" || exit 3',
    'if kill -s 65551 "$pid" 2>/dev/null; then exit 4; fi',
    'kill -STOP %1 || exit 5',
    'kill -s SIGCONT %1 || exit 6',
    'kill -- 0 "$pid" 2>/dev/null',
    'test "$?" -eq 1 || exit 7',
    'wait "$pid"',
    'test "$?" -eq 143 || exit 8',
    '/tmp/waiter | /tmp/waiter &',
    'pid=$!',
    'kill -KILL %1 || exit 9',
    'wait "$pid"',
    'test "$?" -eq 137 || exit 10',
    'echo Ash child signals passed',
    '',
  ].join('\n')],
  ['ash-files.sh', [
    'mkdir -p /usr/ash-files/a/b || exit 41',
    'mkdir -p /usr/ash-files/a/b || exit 42',
    'echo data > /usr/ash-files/a/.hidden || exit 43',
    'echo first > /usr/ash-files/first',
    'echo second > /usr/ash-files/second',
    'mv /usr/ash-files/first /usr/ash-files/second /usr/ash-files/a || exit 61',
    'test "$(cat /usr/ash-files/a/first)" = first || exit 62',
    'mv -f /usr/ash-files/a/second /usr/ash-files/a/first || exit 63',
    'test "$(cat /usr/ash-files/a/first)" = second || exit 64',
    'chmod +x /usr/ash-files/a/first && test -x /usr/ash-files/a/first || exit 65',
    'chmod -x /usr/ash-files/a/first && test ! -x /usr/ash-files/a/first || exit 66',
    'rmdir /usr/ash-files/a/b || exit 44',
    'if rmdir /usr/ash-files/a; then exit 45; fi',
    'if rm /usr/ash-files/a; then exit 46; fi',
    'cd /usr/ash-files || exit 47',
    'echo option > ./-flag',
    'rm -- -flag || exit 48',
    'if rm -rf .; then exit 49; fi',
    'test -f a/.hidden || exit 50',
    'rm -rf a missing || exit 51',
    'test ! -e a && test ! -e ./-flag || exit 52',
    'cd /usr && rmdir ash-files || exit 53',
    'echo standalone file commands passed',
    '',
  ].join('\n')],
  ['ash-ls.sh', [
    'cd /usr || exit 34',
    'set -- $(ls -di .)',
    'number=$1',
    'test -n "$number" && test "$2" = . || exit 35',
    'set -- $(ls -di /usr/.)',
    'test "$number" -eq "$1" && test "$2" = /usr/. || exit 36',
    'ls -dp /usr/bin',
    'ls -i /usr | grep "^ *[0-9][0-9]* ash-ls.sh$" || exit 37',
    'ls -Aa /usr | grep -Ex "[.][.]?" || exit 39',
    'if ls -aA /usr | grep -Ex "[.][.]?"; then exit 40; fi',
    'if ls /no-such-ls-entry; then exit 38; fi',
    'echo standalone ls passed',
    '',
  ].join('\n')],
  ['ash-fd.sh', [
    'exec 5>/usr/ash-fd-out',
    'send() { echo "$1" >&"$target"; }',
    'target=5; send redirected',
    'target=01; send unchanged-stdout',
    'target=-; send discarded',
    'exec 5>&-',
    'exec 5</usr/ash-fd-out',
    'target=5; read value <&"$target"',
    'test "$value" = redirected || exit 31',
    'exec 5<&-',
    'target=10',
    '(echo invalid-target >&"$target") && exit 32',
    'target=9',
    '(echo closed-target >&"$target") && exit 33',
    'echo descriptor operands passed',
    '',
  ].join('\n')],
  ['ash-lines.sh', [
    'echo "first=$LINENO"',
    'previous=$LINENO',
    'echo "second=$previous/$LINENO/${LINENO:+set}"',
    'report() {',
    '    echo "function=$LINENO"',
    '}',
    'report',
    'echo "nested=$(echo "$LINENO")/$LINENO"',
    'case "$LINENO" in 9) echo case-line ;; esac',
    '',
  ].join('\n')],
  ['ash-sort.txt', '20\n3\n10\n3\n'],
  ['ash-test.sh', `for item in first second; do
    echo "loop $item"
done
command -v echo || exit 25
command -v uname >/usr/ash-path || exit 26
read value </usr/ash-path
test "$value" = /usr/bin/uname || exit 27
if command -v no-such-ash-command; then exit 28; fi
echo command lookup passed
echo 286 | (read value; echo "pipe $value")
case "$(echo case-data)" in
    case-data) echo command substitution passed ;;
    *) exit 21 ;;
esac
export PROOF=child-environment
/usr/ash-child one
result=$?
echo "native exit $result"
test "$result" = 42 || exit 22
echo plain >/usr/ash-output
read value </usr/ash-output
test "$value" = plain || exit 23
read value <<EOF
here document
EOF
test "$value" = 'here document' || exit 24
cd /usr && pwd
trap 'echo exit trap' 0
`],
  ['ash-child.c', `#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int check_pair(void)
{
    int status;
    pid_t first, second;

    first = fork();
    if (first < 0) return 3;
    if (!first) {
        execl("/bin/sh", "sh", "-c", "echo first shell; exit 41", 0);
        return 127;
    }
    second = fork();
    if (second < 0) return 4;
    if (!second) {
        execl("/bin/sh", "sh", "-c", "echo second shell; exit 42", 0);
        return 127;
    }
    if (waitpid(first, &status, 0) != first || status != (41 << 8)) return 5;
    if (waitpid(second, &status, 0) != second || status != (42 << 8)) return 6;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    if (!strcmp(argv[1], "direct")) {
        execl("/bin/sh", "sh", "-c", "echo executable shell", 0);
        return 2;
    }
    if (!strcmp(argv[1], "pair")) return check_pair();
    puts(argv[1]);
    puts(getenv("PROOF"));
    return 42;
}
`],
  ['ash-api.c', `int main(void)
{
    char line[32];
    FILE *child;

    if (system(NULL) != 1 || system("exit 37") != (37 << 8)) return 1;
    child = popen("echo native pipe; exit 42", "r");
    if (!child || !fgets(line, sizeof(line), child)) return 2;
    if (strcmp(line, "native pipe\\n") || pclose(child) != (42 << 8)) return 3;
    puts("native process library passed");
    return 0;
}
`],
]) {
  const path = join(scratch, name);
  writeFileSync(path, content);
  put(name, path);
}

const output = execFileSync(process.execPath, ['tools/at-probe.mjs', '--cf-image', disk, '--ram', '4M',
  '--command', 'cc -o /usr/ash-child /usr/ash-child.c',
  '--command', '/usr/ash-child direct',
  '--command', '/usr/ash-child pair',
  '--command', 'srcmount',
  '--command', 'cat /usr/src/lib/libc/process.c /usr/ash-api.c > /usr/ash-api-build.c',
  '--command', 'cc -o /usr/ash-api /usr/ash-api-build.c',
  '--command', '/usr/ash-api',
  '--command', 'ash -c "echo native Almquist shell"',
  '--command', "ash -c 'command -v sleep && sleep .02 && echo standalone sleep passed'",
  '--command', "/usr/ash -c 'sleep 32768'; test \"$?\" -eq 1",
  '--command', "/usr/ash -c 'sleep 301 & p=$!; sleep .02; kill -TERM \"$p\"; wait \"$p\"; test \"$?\" -eq 143'",
  '--command', 'ash -c "man -w ash"',
  '--command', 'mkdir -p /usr/man/man1',
  '--command', 'write /usr/man/man1/ash-site.1 Local Ash manual',
  '--command', 'ash -c "man -w ash-site"',
  '--command', 'ash -c "man ash-site"',
  '--command', "/usr/ash -c 'case ash in *[!a-z]*) exit 1;; esac; case ash- in *[!a-z]*) echo bracket-match;; *) exit 2;; esac'",
  '--command', "/usr/ash -c 'test -w = -w && [ -w != -r ] && echo option-shaped strings'",
  '--command', "/usr/ash -c 'test -e /bin/sh && [ -e /usr ] && test ! -e /no-such-ash-file && echo existence tests'",
  '--command', "/usr/ash -c 'test -x / && [ -x /usr ] && echo searchable directories'",
  '--command', "/usr/ash -c 'test \"(\" && [ \"(\" ] && test ! \"\" && echo single-operand tests'",
  '--command', '/usr/ash -c "uname -a"',
  '--command', "/usr/ash -c 'env -i PATH=/usr/bin uname -s'",
  '--command', "/usr/ash -c 'echo unit286 | sed \"s/[0-9][0-9]*/[&]/\"'",
  '--command', "/usr/ash -c 'echo grep286 | grep -Ex \"grep[0-9]+\"'",
  '--command', "/usr/ash -c 'echo one two three | wc -w'",
  '--command', "/usr/ash -c 'echo head-line | head -n 1'",
  '--command', "/usr/ash -c 'cat /usr/ash-sort.txt | sort -n | uniq -c'",
  '--command', "/usr/ash -c 'basename \"/usr/site files/demo.c/\" .c; dirname \"/usr/site files/demo.c/\"'",
  '--command', '/usr/ash /usr/ash-test.sh',
  '--command', '/usr/ash /usr/ash-packed.sh',
  '--command', '/usr/ash /usr/ash-assignment.sh',
  '--command', '/usr/ash /usr/ash-printf.sh',
  '--command', '/usr/ash /usr/ash-trap-error.sh; test "$?" -eq 2',
  '--command', '/usr/ash /usr/ash-files.sh',
  '--command', '/usr/ash /usr/ash-ls.sh',
  '--command', '/usr/ash /usr/ash-fd.sh',
  '--command', '/usr/ash /usr/ash-lines.sh',
  '--command', '/usr/ash /usr/ash-case.sh',
  '--command', "/usr/ash -c 'cat /usr/ash-case.sh | head -n 1'",
  '--command', "/usr/ash -c 'cat /usr/ash-output | grep -x plain | wc -l'",
  '--command', '/usr/ash -c "cat /usr/ash-output"',
  '--command', '/usr/ash -c ". /usr/ash-dos.sh; echo restored input"',
  '--command', split ? '/usr/ash /usr/ash-heap.sh' : '/usr/ash /usr/ash-heap.sh; test "$?" -eq 2',
  '--check-status',
], { encoding: 'latin1' });
assert.match(output, /\r\nnative Almquist shell\r\n/);
assert.match(output, /\r\n\/usr\/bin\/sleep\r\nstandalone sleep passed\r\n/);
assert.match(output, /\r\n\/usr\/share\/man\/man1\/ash[.]1\r\n/);
assert.match(output, /\r\n\/usr\/man\/man1\/ash-site[.]1\r\n/);
assert.match(output, /\r\nLocal Ash manual\r\n/);
assert.match(output, /\r\nbracket-match\r\n/);
assert.match(output, /\r\noption-shaped strings\r\n/);
assert.match(output, /\r\nexistence tests\r\n/);
assert.match(output, /\r\nsearchable directories\r\n/);
assert.match(output, /\r\nsingle-operand tests\r\n/);
assert.match(output, /\r\nexecutable shell\r\n/);
assert.match(output, /\r\nfirst shell\r\n/);
assert.match(output, /\r\nsecond shell\r\n/);
assert.match(output, /\r\nnative process library passed\r\n/);
assert.match(output, /\r\n286BSD at286 ([0-9.]+) 286BSD \1 #0: AT GENERIC i286\r\n/);
assert.match(output, /\r\n286BSD\r\n/);
assert.match(output, /\r\nunit\[286\]\r\n/);
assert.match(output, /\r\ngrep286\r\n/);
assert.match(output, /\r\n +3\r\n/);
assert.match(output, /\r\nhead-line\r\n/);
assert.match(output, /\r\n +2 3\r\n +1 10\r\n +1 20\r\n/);
assert.match(output, /\r\ndemo\r\n\/usr\/site files\r\n/);
assert.match(output, /\r\nlarge case passed\r\n/);
assert.match(output, /\r\n\/usr\/bin\/\r\n/);
assert.match(output, /\r\nstandalone ls passed\r\n/);
assert.match(output, /\r\nstandalone file commands passed\r\n/);
assert.match(output, /\r\nbuiltin printf passed\r\n/);
assert.match(output, /\r\nlong assignment passed\r\n/);
assert.match(output, /\r\n\s*775\r\npacked storage passed\r\n/);
assert.match(output, /\r\ntrap observed 2\r\n/);
assert.doesNotMatch(output, /\r\nsurvived fatal redirection\r\n/);
assert.match(output, /\r\nunchanged-stdout\r\n/);
assert.match(output, /\r\ndescriptor operands passed\r\n/);
assert.doesNotMatch(output, /\r\n(?:discarded|invalid-target|closed-target)\r\n/);
assert.match(output, /\r\nfirst=1\r\nsecond=2\/3\/set\r\nfunction=5\r\nnested=8\/8\r\ncase-line\r\n/);
assert.match(output, /\r\ncase target in\r\n/);
assert.doesNotMatch(output, /\r\n(?:cat: stdout|Broken pipe)/);
assert.match(output, /wc -l'\r\n +1\r\n/);
assert.match(output, /\r\nloop first\r\nloop second\r\necho\r\ncommand lookup passed\r\npipe 286\r\ncommand substitution passed\r\n/);
assert.match(output, /\r\none\r\nchild-environment\r\nnative exit 42\r\n/);
assert.match(output, /\r\n\/usr\r\nexit trap\r\n/);
assert.match(output, /\r\nplain\r\n/);
assert.match(output, /\r\nDOS script passed\r\nliteral\rCR\r\nrestored input\r\n/);
if (split) {
  assert.match(output, /\r\nstress=abcdefghijklmnopqrstuvwxyz\/abcdefghijklmnopqrstuvwxyz\r\n/);
} else {
  assert.match(output, /Out of space\r\n/);
}
console.log('Passed: ash runs loops, pipelines, substitution, external commands, redirection and an exit trap.');

const guest = spawn(process.env.QEMU || 'qemu-system-i386', [
  '-machine', 'isapc', '-cpu', '486', '-m', '4M',
  '-drive', `file=${disk},if=ide,format=raw,snapshot=on`,
  '-display', 'none', '-monitor', 'none', '-no-reboot', '-serial', 'stdio', '-nic', 'none',
], { stdio: ['pipe', 'pipe', 'inherit'] });
let received = '', fault;
const stopped = new Promise(resolve => guest.once('close', resolve));
guest.on('error', error => { fault = error; });
guest.stdin.on('error', error => { fault = error; });
guest.stdout.setEncoding('latin1').on('data', chunk => { received = (received + chunk).slice(-4096); });

async function expectSerial(pattern, timeout = 12000) {
  const deadline = Date.now() + timeout;
  while (!pattern.test(received)) {
    if (fault) throw fault;
    assert.ok(guest.exitCode === null && guest.signalCode === null && Date.now() < deadline, received);
    await pause(25);
  }
}

async function serialInput(line, pattern) {
  received = '';
  guest.stdin.write(line);
  await expectSerial(pattern);
}

try {
  await expectSerial(/at286% $/, 30000);
  await serialInput('/usr/ash -i\r', /(?:# |\$ )$/);
  await serialInput('echo draft\x15echo edited\r', /\r\nedited\r\n(?:# |\$ )$/);
  await serialInput('echo kept discard  \x17ok\r', /\r\nkept ok\r\n(?:# |\$ )$/);
  await serialInput('echo deletx\x7fed\r', /\r\ndeleted\r\n(?:# |\$ )$/);
  await serialInput('echo still\x04 here\r', /\r\nstill here\r\n(?:# |\$ )$/);
  await serialInput('\x04', /at286% $/);
  console.log('Passed: the Ash serial prompt handles backspace, line erase, word erase and EOF.');

  await serialInput('write /tmp/waiter.c int main(void){sleep(25);return 0;}\r', /at286% $/);
  await serialInput('cc -o /tmp/waiter /tmp/waiter.c\r', /cc: wrote \/tmp\/waiter\r\nat286% $/);
  await serialInput('/usr/ash /usr/ash-kill.sh\r', /\r\nAsh child signals passed\r\nat286% $/);
  console.log('Passed: Ash redirects background input and signals children and pipelines.');
  await serialInput("/usr/ash -c '/tmp/waiter; echo continued' &\r", /started PID [1-9]\d*\r\nat286% $/);
  const ashPid = received.match(/started PID ([1-9]\d*)/)[1];
  await serialInput('ps -ax\r', / +ttyv0 +S +waiter\r\nat286% $/);
  const childPid = received.match(/^ +([1-9]\d*) +ttyv0 +S +waiter\r?$/m)[1];
  await serialInput(`kill -INT ${childPid}\r`, /at286% $/);
  assert.doesNotMatch(received, /\r\ncontinued\r\n/);
  await serialInput(`wait ${ashPid}\r`, /at286% $/);
  assert.doesNotMatch(received, /\r\ncontinued\r\n/);
  await serialInput('echo $?\r', /\r\n130\r\nat286% $/);
  console.log('Passed: Ash returns 130 when its foreground child receives SIGINT.');
} finally {
  if (guest.exitCode === null && guest.signalCode === null) guest.kill('SIGTERM');
  await stopped;
}
