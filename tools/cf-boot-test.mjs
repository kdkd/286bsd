import assert from 'node:assert/strict';
import { execFileSync, spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { once } from 'node:events';
import { closeSync, copyFileSync, existsSync, mkdirSync, mkdtempSync, openSync, readdirSync, readFileSync, rmSync, statSync, utimesSync, writeFileSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as pause } from 'node:timers/promises';
import { bootLba, bootMax, checksumWords, extentSectors, generationOffset, groupCount, groupSectors, logLbaA, logLbaB, logPayloadBytes,
  moveChecksumOffset, moveLba, moveMagic, rootBankSectors, rootLba, rootSourceLba, sectorBytes, shellBinary, shellEnd, shellLba, spoolLba,
  legacySourceVolumeSectors, maxFileBytes, sourceLba, volumeSectors, wideGroupCount, wideVolumeSectors } from './cf-layout.mjs';
import { decodeUu } from './uu.mjs';
import { makeZStory, storySignal } from './z-story.mjs';
import { checkDoWhile, checkFileArrays, checkForLoops, checkLocalArrays, checkNameMutation, checkPointerHelpers,
  checkPrefixBumps, checkPrototypes, checkTernary, checkVoidHelpers } from './native-test.mjs';

const [qemu = 'qemu-system-i386', layout, kernelInput = 'build/286ATCF.COM',
  listingInput = 'build/kernel-at-cf.lst', shellInput, serverShellInput] = process.argv.slice(2);
const wide = layout === 'wide';
const directories = layout === 'directories' || wide;
const scratch = mkdtempSync(join(tmpdir(), '286bsd-cf-boot-'));
const partition = join(scratch, 'partition.img');
const disk = join(scratch, 'disk.img');
const kernel = join(scratch, 'kernel.com');
const listing = join(scratch, 'kernel.lst');
const mbr = join(scratch, 'cf-mbr.bin');
const shell = shellInput && join(scratch, 'workstation-shell.bin');
const serverShell = serverShellInput && join(scratch, 'server-shell.bin');
const prompt = 'at286% ';
const trace = process.env.BSD286_CF_TRACE === '1';

async function withGuest(io, check, commandTimeout = 10000, ram = '1M') {
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', ram, '-boot', 'c', '-no-reboot',
    '-drive', 'file=' + disk + ',if=ide,format=raw', '-display', 'none', ...io,
  ], { stdio: ['pipe', 'pipe', 'inherit'] });
  const closed = new Promise(resolve => guest.once('close', resolve));
  let fault;
  guest.on('error', error => { fault = error; });
  guest.stdin.on('error', error => { fault ??= error; });
  let output = '';
  guest.stdout.setEncoding('latin1');
  guest.stdout.on('data', (bytes) => {
    output += bytes;
    if (trace) process.stdout.write(bytes);
  });
  async function expect(fragment, waitForPrompt = true) {
    const deadline = Date.now() + commandTimeout;
    while (Date.now() < deadline) {
      if (output.includes(fragment) && (!waitForPrompt || output.endsWith(prompt))) return;
      if (fault) throw fault;
      if (guest.signalCode !== null || guest.exitCode !== null) {
        const reason = guest.signalCode ?? 'status ' + guest.exitCode;
        throw new Error('QEMU exited with ' + reason + ' waiting for ' + JSON.stringify(fragment) +
          ': ' + JSON.stringify(output.slice(-640)));
      }
      await pause(20);
    }
    throw new Error('Waiting for ' + JSON.stringify(fragment) + ': ' + JSON.stringify(output.slice(-640)));
  }
  try {
    return await check(guest, expect, async (line, expected, waitForPrompt) => {
      output = '';
      guest.stdin.write(line + '\r');
      await expect(expected, waitForPrompt);
      return output;
    });
  } finally {
    guest.kill();
    await closed;
  }
}

async function checkWorkerHeap(serial) {
  const source = join(scratch, 'heap-smoke.c');
  const { values } = shellBinary(readFileSync(shell));
  const bytes = values.get('native_worker_bytes');
  const limit = values.get('native_worker_heap_bytes');
  const extra = limit - bytes - 8001 - 20000;
  writeFileSync(source, [
    '#include <unistd.h>', '#include <stdio.h>', '#include <string.h>', '#include <fcntl.h>',
    'int main(int argc, char **argv){',
    'int local[2]={1221,204}; int status[1], child, fd, old;',
    'char *p, *q, *high; old=(int)sbrk(0); if(old!=7680) return 1;',
    'if(argc>1 && strcmp(argv[1],"exec-ok")==0){',
    'p=sbrk(8001); if((int)p!=old || p[0] || p[8000]) return 2;',
    'puts("exec reset and cleared the heap");return 0;}',
    'p=sbrk(8001);',
    'if(argc>1 && strcmp(argv[1],"low")==0){',
    'if((int)p!=-1 || (int)sbrk(0)!=old) return 3;',
    'puts("low memory keeps the original break");return 0;}',
    'if((int)p!=old || (int)sbrk(0)!=old+8001) return 4;',
    'if(argc>1 && !strcmp(argv[1],"medium")){',
    'if((int)sbrk(20000)!=old+8001 || (int)sbrk(13471)!=old+28001) return 24;',
    'if((int)sbrk(0)!=49152 || (int)sbrk(1)!=-1) return 25;',
    'puts("medium memory keeps the 48 KiB arena");return 0;}',
    'if(argc>1){',
    'if((int)sbrk(20000)!=-1 || (int)sbrk(0)!=old+8001) return 23;',
    'puts("compact memory grows the heap up to its limit");return 0;}',
    'if(local[0]!=1221 || local[1]!=204 || p[0] || p[8000]) return 5;',
    'p[0]=8; p[8000]=91; strcpy(p+100,"/spool/heap-output");',
    'fd=open(p+100,O_CREAT|O_TRUNC|O_RDWR,0600);',
    'if(fd<0 || write(fd,p+8000,1)!=1) return 6;',
    'if(write(fd,p+8000,2)!=-1) return 7;',
    'q=sbrk(-7999); if((int)q!=old+8001 || (int)sbrk(0)!=old+2) return 12;',
    'q=sbrk(7999); if((int)q!=old+2 || p[8000] || p[0]!=8) return 13;',
    'if((int)sbrk(-32768)!=-1) return 14;',
    'if((int)sbrk(20000)!=old+8001) return 15;',
    `high=sbrk(${extra}); if((int)high!=old+28001 || (int)sbrk(0)!=${limit}) return 16;`,
    `if(high[0] || high[${extra - 1}]) return 18; high[0]=79; high[${extra - 1}]=75;`,
    `if(write(fd,high,1)!=1 || write(fd,high+${extra - 1},2)!=-1 || close(fd)) return 19;`,
    'if((int)sbrk(1)!=-1 || (int)sbrk(32767)!=-1) return 20;',
    'child=fork(); if(child<0) return 8;',
    'if(child==0){',
    `if((int)sbrk(0)!=${limit} || p[0]!=8 || high[0]!=79 || high[${extra - 1}]!=75) return 9;`,
    'p[0]=77; high[0]=89; return 0;}',
    'if(waitpid(child,status,0)!=child || status[0]!=0) return 10;',
    'if(p[0]!=8 || high[0]!=79) return 11;',
    `if((int)sbrk(-32768)!=${limit} || (int)sbrk(0)!=${limit - 32768}) return 21;`,
    'if((int)sbrk(-32768)!=-1) return 22;',
    'strcpy(p+100,"/spool/heap-smoke");',
    'execl(p+100,"heap-smoke","exec-ok",0); return 17;}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'heap-smoke.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/heap-smoke /spool/heap-smoke.c', 'cc: wrote /spool/heap-smoke');
    await command('/spool/heap-smoke low', '\r\nlow memory keeps the original break\r\n');
    await command('echo $?', '\r\n0\r\n');
  });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/heap-smoke compact', '\r\ncompact memory grows the heap up to its limit\r\n');
    await command('echo $?', '\r\n0\r\n');
  }, 10000, '2M');
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/heap-smoke medium', '\r\nmedium memory keeps the 48 KiB arena\r\n');
    await command('echo $?', '\r\n0\r\n');
  }, 10000, '2176K');
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/heap-smoke', '\r\nexec reset and cleared the heap\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('cat /spool/heap-output', '\r\n[Oat286% ');
    await command('rm /spool/heap-smoke /spool/heap-smoke.c /spool/heap-output', prompt);
  }, 10000, '4M');
  console.log('Passed: sbrk checks memory limits and clears new bytes, fork copies the heap, and exec resets it.');
}

async function checkOrphanWorkers(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'orphan.c');
  writeFileSync(source, [
    '#include <unistd.h>', '#include <stdio.h>',
    'int main(int argc,char **argv){int child=fork(); if(child<0)return 40;',
    'if(child==0){if(argc>1){sleep(2); if(getppid()!=1)return 41;',
    'puts("orphan finished");} return 0;}',
    'if(argc==1)sleep(1); return 37;}', '',
  ].join('\n'));
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'orphan.c', source]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cc -o /spool/orphan /spool/orphan.c', 'cc: wrote /spool/orphan');
      await command('/spool/orphan', prompt);
      await command('echo $?', '\r\n37\r\n');
      assert.doesNotMatch(await command('ps -ax', prompt), /ttyv0 Z/);
      await command('/spool/orphan live', prompt);
      await command('echo $?', '\r\n37\r\n');
      await command('sleep 3', '\r\norphan finished\r\n');
      assert.doesNotMatch(await command('ps -ax', prompt), /ttyv0 Z/);
      const job = await command('sleep 1 &', 'started PID ');
      const [, pid] = job.match(/started PID (\d+)/);
      await command('sleep 2', prompt);
      await command('ps -ax', pid + ' ttyv0 Z');
      await command('wait ' + pid, prompt);
      await command('echo $?', '\r\n0\r\n');
      assert.doesNotMatch(await command('ps -ax', prompt), /ttyv0 Z/);
    }, 10000, '4M');
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: orphans release their worker slots and the shell retains its background job status.');
}

async function checkLargeExecStaging(serial) {
  const { values } = shellBinary(readFileSync(shell));
  const bytes = values.get('native_exec_heap_image_bytes');
  const origin = values.get('native_exec_heap_origin');
  const source = join(scratch, 'stage-test.s');
  const body = join(scratch, 'stage-test.raw');
  const program = join(scratch, 'stage-test');
  const replacement = join(scratch, 'stage-replace.c');
  writeFileSync(source, [
    'cpu 286', 'bits 16', `org ${origin}`,
    'mov bx, 77', 'cmp byte [last], 0x5a', 'je done', 'inc bx',
    'done: mov ax, 12', 'int 0x80',
    `times ${bytes - 9}-($-$$) db 0`, 'last: db 0x5a', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', body, source]);
  const code = readFileSync(body);
  assert.equal(code.length, bytes - 8);
  const header = Buffer.alloc(8);
  header.writeUInt16LE(0x286c, 0);
  header.writeUInt16LE(code.length, 2);
  header.writeUInt16LE(values.get('native_exec_heap_tag'), 6);
  writeFileSync(program, Buffer.concat([header, code]));
  writeFileSync(replacement, [
    '#include <unistd.h>',
    'int main(void) { execl("/spool/stage-test", "stage-test", 0); return 99; }', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'stage-test', program]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'stage-replace.c', replacement]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const hardware = await command('dmesg', 'vm0: process arenas mapped above 1 MiB');
    assert.match(hardware, /\r\na20: (?:already enabled|enabled by BIOS|enabled by keyboard controller|enabled at port 0x92)\r\n/);
    const memory = await command('meminfo', 'Extended memory:');
    assert.doesNotMatch(memory, /Assembler scratch:/);
    await command('/spool/stage-test', prompt);
    await command('echo $?', '\r\n77\r\n');
    await command('cc -o /spool/stage-replace /spool/stage-replace.c', 'cc: wrote /spool/stage-replace');
    await command('/spool/stage-replace', prompt);
    await command('echo $?', '\r\n77\r\n');
    await command('rm /spool/stage-test /spool/stage-replace /spool/stage-replace.c', prompt);
  }, 10000, '3M');
  console.log(`Passed: launch and execl load a full ${bytes / 1024} KiB executable while the assembler uses disk work extents.`);
}

async function checkAllocator(serial) {
  const source = join(scratch, 'alloc-smoke.c');
  const { values } = shellBinary(readFileSync(shell));
  const limit = values.get('native_worker_heap_bytes');
  const max = limit - values.get('native_worker_bytes') - 2;
  writeFileSync(source, [
    '#include <stdlib.h>', '#include <stdio.h>', '#include <string.h>',
    '#include <unistd.h>', '#include <sys/wait.h>',
    'int main(int argc, char **argv){',
    'char *a, *b, *c, *d; int child, status[1]; a=malloc(5);',
    'if(argc>1 && strcmp(argv[1],"low")==0){',
    'if(a || strdup("") || strndup("x",0) || (int)sbrk(0)!=7680) return 1;',
    'free(NULL); puts("low memory returned NULL"); return 0;}',
    'if((int)a!=7682) return 2;',
    'if(argc>1){if(a[0]) return 3; free(a); puts("exec reset the allocator"); return 0;}',
    'b=malloc(1); c=malloc(13);',
    `if((int)b!=7690 || (int)c!=7694 || malloc(0) || malloc(${max + 1})) return 4;`,
    "c[12]='C'; free(b); free(a); d=malloc(7);",
    "if((int)d!=(int)a || c[12]!='C') return 5;",
    'child=fork(); if(child<0) return 6;',
    "if(!child){free(d); a=malloc(5); if((int)a!=(int)d) return 7; c[12]='D'; return 0;}",
    "if(waitpid(child,status,0)!=child || status[0] || c[12]!='C') return 8;",
    'free(c); free(d);',
    'b=strdup("copy"); c=strndup("prefix",3); d=strndup("x",0);',
    'if(!b || !c || !d || strcmp(b,"copy") || strcmp(c,"pre") || d[0]) return 10;',
    'b[0]=67; if(strcmp(b,"Copy")) return 11;',
    `free(b); free(c); free(d); a=malloc(${max});`,
    `if((int)a!=7682 || (int)sbrk(0)!=${limit} || malloc(1) || strdup("x") || strndup("x",0)) return 9;`,
    `a[${max - 1}]=18; return execl("/spool/alloc-smoke","alloc-smoke","fresh",0);}`, '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'alloc-smoke.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/alloc-smoke /spool/alloc-smoke.c', 'cc: wrote /spool/alloc-smoke');
    await command('/spool/alloc-smoke low', '\r\nlow memory returned NULL\r\n');
    await command('echo $?', '\r\n0\r\n');
  });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/alloc-smoke', '\r\nexec reset the allocator\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('rm /spool/alloc-smoke /spool/alloc-smoke.c', prompt);
  }, 10000, '4M');
  console.log('Passed: native malloc reuses and extends free blocks and survives fork and exec.');
  console.log('Passed: strdup and strndup return writable, terminated copies and handle an exhausted heap.');
}

async function checkResize(serial) {
  const source = join(scratch, 'resize.c');
  const { values } = shellBinary(readFileSync(shell));
  const limit = values.get('native_worker_heap_bytes');
  const max = limit - values.get('native_worker_bytes') - 2;
  writeFileSync(source, [
    '#include <stdlib.h>', '#include <stdio.h>', '#include <string.h>', '#include <unistd.h>',
    'int main(int argc, char **argv){',
    'char *a, *b, *c, *d, *p; int i, old;',
    'if(calloc(0,16) || calloc(257,256)) return 1;',
    'if(argc>1 && strcmp(argv[1],"low")==0){',
    'if(calloc(1,16) || realloc(NULL,16) || (int)sbrk(0)!=7680) return 2;',
    'puts("calloc and realloc report low memory"); return 0;}',
    'if(argc>1){a=realloc(NULL,1); b=malloc(5); if(!a || !b) return 3; a[0]=81; free(b);',
    `p=realloc(a,${max});`,
    `if((int)p!=(int)a || a[0]!=81 || (int)sbrk(0)!=${limit}) return 4;`,
    `a[${max - 1}]=84; a[32767]=69; if(realloc(a,0)) return 5;`,
    'p=calloc(256,128); if(p!=a || p[0] || p[32767]) return 17; free(p);',
    'puts("calloc and realloc preserved allocations"); return 0;}',
    'a=malloc(16); b=malloc(48); if(!a || !b) return 6;',
    'for(i=0;i<16;i++) a[i]=88; b[0]=66; b[47]=90; free(a);',
    'c=calloc(4,4); if((int)c!=(int)a) return 7;',
    'for(i=0;i<16;i++) if(c[i]) return 8;',
    'c[0]=97; c[15]=98; p=realloc(b,63);',
    'if((int)p!=(int)b || b[0]!=66 || b[47]!=90) return 9;',
    'd=realloc(c,64); if(!d || (int)d==(int)c || d[0]!=97 || d[15]!=98) return 10;',
    'old=(int)sbrk(0);',
    `if(realloc(d,0xffff) || realloc(d,${max}) || (int)sbrk(0)!=old || d[15]!=98) return 11;`,
    'p=realloc(d,5); if((int)p!=(int)d || d[0]!=97) return 12;',
    'p=malloc(50); if((int)p!=(int)(d+8) || (int)sbrk(0)!=old) return 13;',
    'free(p); free(d); if(realloc(b,0)) return 14;',
    'a=malloc(16); b=malloc(32); c=malloc(16); if(!a || !b || !c) return 15;',
    'a[0]=65; c[0]=67; old=(int)sbrk(0); free(b); p=realloc(a,40);',
    'if((int)p!=(int)a || a[0]!=65 || c[0]!=67 || (int)sbrk(0)!=old) return 16;',
    'return execl("/spool/resize","resize","fresh",0);}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'resize.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/resize /spool/resize.c', 'cc: wrote /spool/resize');
    await command('/spool/resize low', '\r\ncalloc and realloc report low memory\r\n');
    await command('echo $?', '\r\n0\r\n');
  });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/resize', '\r\ncalloc and realloc preserved allocations\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('rm /spool/resize /spool/resize.c', prompt);
  }, 10000, '4M');
  console.log('Passed: calloc clears reused memory and realloc grows, moves, shrinks, and preserves allocations on failure.');
}

async function checkNativeStreams(serial) {
  const source = join(scratch, 'streams.c');
  const row = Array.from({ length: 359 }, (_, index) => String.fromCharCode(65 + index % 26)).join('');
  const sum = execFileSync('cksum', [], { input: (row + '\n').repeat(8), encoding: 'utf8' }).trim();
  writeFileSync(source, [
    '#include <stdio.h>', '#include <stdlib.h>',
    'static FILE *reader(char *name){return fopen(name,"r");}',
    'int main(int argc, char **argv){',
    'FILE *file, *other; char *bytes, block[361]; int i, count;',
    'if(argc>2){bytes=block;',
    'for(i=0;i<359;i++) bytes[i]=65+i%26;',
    'bytes[359]=10; bytes[360]=0; count=argv[2][0]==116?1:8;',
    'if(argv[1][0]==112){bytes[359]=0;',
    'for(i=0;i<count;i++) if(puts(bytes)==EOF) return 15;',
    '}else for(i=0;i<count;i++) if(fputs(bytes,stdout)==EOF) return 14;',
    'return 0;}',
    'if(argc>1){file=stdin; if(fgetc(stdin)!=65 || getc(file)!=66) return 1;',
    'file=stdout; if(fputs("native stdin and stdout",file) || putc(10,file)!=10) return 2;',
    'if(fclose(file) || putc(65,file)!=EOF || fputs("closed",file)!=EOF) return 12; return 0;}',
    'if(fopen("/spool/stream-data","w++") || reader("/spool/stream-data")) return 3;',
    'file=fopen("/spool/stream-data","wb+"); if(!file) return 4;',
    'if(fputs("A\\n",file) || fputc(255,file)!=255 || fclose(file)) return 5;',
    'file=fopen("/spool/stream-data","ab"); if(!file) return 6;',
    'if(putc(90,file)!=90 || fclose(file)) return 7;',
    'file=fopen("/spool/stream-data","rb+"); other=reader("/spool/stream-data");',
    'if(!file || !other || getc(file)!=65 || getc(other)!=65) return 8;',
    'if(getc(file)!=10 || getc(file)!=255 || getc(file)!=90 || getc(file)!=EOF) return 9;',
    'if(fclose(other) || fclose(file)) return 10;',
    'bytes=calloc(8,2); if(bytes){if(bytes[15]) return 11; free(bytes);}',
    'puts("native file streams passed"); return 0;}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'streams.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('man 3 fgetc | head -n 1', '\r\nFOPEN(3)  286BSD Library Functions\r\n');
    await command('whatis fclose', '\r\nfclose(3) - close a native file stream\r\n');
    await command('cc -o /spool/streams /spool/streams.c', 'cc: wrote /spool/streams');
    await command('/spool/streams', '\r\nnative file streams passed\r\n');
    await command('echo AB | /spool/streams stdio', '\r\nnative stdin and stdout\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('/spool/streams bulk terminal', '\r\n' + row + '\r\n');
    await command('/spool/streams bulk file > /spool/fputs-data', prompt);
    await command('cksum /spool/fputs-data', '\r\n' + sum + ' /spool/fputs-data\r\n');
    await command('/spool/streams bulk pipe | cksum', '\r\n' + sum + '\r\n');
    await command('/spool/streams puts terminal', '\r\n' + row + '\r\n');
    await command('/spool/streams puts pipe | cksum', '\r\n' + sum + '\r\n');
    await command('rm /spool/stream-data /spool/fputs-data', prompt);
  });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/streams', '\r\nnative file streams passed\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('rm /spool/stream-data /spool/streams /spool/streams.c', prompt);
  }, 10000, '4M');
  console.log('Passed: native FILE pointers support two open files, append, binary reads, EOF, and redirected standard streams.');
}

async function checkFileno(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'fileno-probe.c');
  writeFileSync(source, [
    '#include <stdio.h>', '#include <string.h>', '#include <unistd.h>',
    'int main(int argc, char **argv) {',
    'FILE *file; int fd;',
    'if(getopt(argc,argv,"a:")!=97 || strcmp(optarg,"proof")) return 1;',
    'if(fileno(stdin)!=0 || fileno(stdout)!=1 || fileno(stderr)!=2 || fileno(NULL)!=-1) return 2;',
    'file=fopen("/usr/fileno-out","w"); if(!file) return 3;',
    'fd=fileno(file); if(fd<3 || write(fd,"286",3)!=3) return 4;',
    'if(fclose(file) || write(fd,"x",1)!=-1) return 5;',
    'return 0;}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'fileno-probe.c', source]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cc -o /spool/fileno-probe /spool/fileno-probe.c', 'cc: wrote /spool/fileno-probe');
      await command('/spool/fileno-probe -a proof; echo $?', '\r\n0\r\n');
      await command('cat /usr/fileno-out', '\r\n286at286% ');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: fileno resolves standard streams and open files, and native getopt parses its argument.');
}

async function checkNativeFdopen(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'fdopen-probe.c');
  writeFileSync(source, [
    '#include <stdio.h>', '#include <fcntl.h>', '#include <unistd.h>',
    'static int check_write(void) {',
    'FILE *stream; char buf[3]; int fd;',
    'fd=open("/usr/fdopen-data",O_RDWR|O_CREAT|O_TRUNC);',
    'if(fd<0 || write(fd,"ab",2)!=2 || lseek(fd,0,SEEK_SET)!=0) return 1;',
    'stream=fdopen(fd,"w"); if(!stream || fileno(stream)!=fd || fputc(88,stream)!=88) return 2;',
    'if(fgetc(stream)!=EOF || !ferror(stream)) return 3;',
    'if(lseek(fd,0,SEEK_SET)!=0 || read(fd,buf,2)!=2 || buf[0]!=88 || buf[1]!=98) return 4;',
    'if(fclose(stream) || read(fd,buf,1)!=-1 || fdopen(fd,"r")) return 5;',
    'return 0;}',
    'static int check_read(void) {',
    'FILE *stream; int fd;',
    'fd=open("/usr/fdopen-data",O_RDONLY);',
    'if(fd<0 || fdopen(fd,"w") || fdopen(fd,"r+") || fdopen(fd,"rbb")) return 6;',
    'if(lseek(fd,1,SEEK_SET)!=1) return 7;',
    'stream=fdopen(fd,"rb"); if(!stream || ftell(stream)!=1 || fgetc(stream)!=98) return 8;',
    'if(fputs("bad",stream)!=EOF || !ferror(stream) || fclose(stream)) return 9;',
    'return 0;}',
    'static int check_append(void) {',
    'FILE *stream; char buf[3]; int fd;',
    'fd=open("/usr/fdopen-data",O_RDWR);',
    'stream=fdopen(fd,"a+b"); if(!stream || fputs("!",stream) || ftell(stream)!=3) return 10;',
    'if(fseek(stream,0,SEEK_SET) || write(fd,"Y",1)!=1 || fseek(stream,0,SEEK_SET)) return 11;',
    'if(fread(buf,1,3,stream)!=3 || buf[0]!=89 || buf[1]!=98 || buf[2]!=33) return 12;',
    'if(fclose(stream)) return 13;',
    'fd=open("/usr/fdopen-data",O_WRONLY|O_APPEND);',
    'stream=fdopen(fd,"a"); if(!stream || fputc(63,stream)!=63 || fclose(stream)) return 14;',
    'return 0;}',
    'int main(int argc,char **argv) {',
    'int status; FILE *input, *output;',
    'if(argc>1){',
    'if(fdopen(1,"r") || fdopen(0,"w") || fdopen(-1,"w") || fdopen(10,"r")) return 15;',
    'input=fdopen(0,"r"); output=fdopen(1,"w");',
    'if(!input || !output || fgetc(input)!=81) return 16;',
    'return fputs("native descriptor streams passed\\n",output);}',
    'status=check_write(); if(status) return status;',
    'status=check_read(); if(status) return status;',
    'return check_append();}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'fdopen-probe.c', source]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('man 3 fdopen | head -n 1', '\r\nFOPEN(3)  286BSD Library Functions\r\n');
      await command('cc -o /spool/fdopen-probe /spool/fdopen-probe.c', 'cc: wrote /spool/fdopen-probe');
      await command('/spool/fdopen-probe; echo $?', '\r\n0\r\n');
      await command('cat /usr/fdopen-data', '\r\nYb!?');
      await command('echo Q | /spool/fdopen-probe stdio', '\r\nnative descriptor streams passed\r\n');
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: fdopen shares a descriptor position, preserves files in write mode, applies stream-only append, and rejects incompatible modes.');
}

async function checkNativeFormatting(serial) {
  const source = join(scratch, 'formats.c');
  writeFileSync(source, [
    '#include <stdio.h>', '#include <string.h>', 'int main(void){',
    'char a[80], b[8]; int n;',
    'n=snprintf(a,sizeof a,"%#06x/%+d/%u/%#o",42,7,65535,9);',
    'if(n!=19 || strcmp(a,"0x002a/+7/65535/011")) return 11;',
    'n=snprintf(a,sizeof a,"%-*.*s!%.*d!%c%%",5,3,"abcdef",4,-12,\'Z\');',
    'if(n!=14 || strcmp(a,"abc  !-0012!Z%")) return 12;',
    'n=snprintf(a,sizeof a,"[%5.0u][%#.0o][%#X]",0,0,43981);',
    'if(n!=18 || strcmp(a,"[     ][0][0XABCD]")) return 13;',
    'a[5]=\'X\'; if(snprintf(a,5,"%s","abcde")!=5 || strcmp(a,"abcd") || a[5]!=\'X\') return 14;',
    'if(snprintf(0,0,"%d:%s",-32768,"abc")!=10) return 15;',
    'if(snprintf(a,1,"%d",9)!=1 || a[0]) return 16;',
    'if(snprintf(a,sizeof a,"%c%c",0,\'q\')!=2 || a[0] || a[1]!=\'q\' || a[2]) return 17;',
    'if(snprintf(b,sizeof b,"%d",snprintf(a,sizeof a,"nested"))!=1 || strcmp(b,"6") || strcmp(a,"nested")) return 18;',
    'if(snprintf(0,0,"%*s!",32767,"")!=-1) return 19;',
    'if(printf("%d",-32768)!=6) return 20; putchar(10);',
    'return printf("native formatter passed %04d %s\\n",42,"ok")!=32;}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'formats.c', source]);
  const streamSource = join(scratch, 'fprintf.c');
  writeFileSync(streamSource, [
    '#include <stdio.h>', '#include <string.h>', 'int main(void){',
    'FILE *file; char data[16];',
    'file=fopen("/spool/format-out","w"); if(!file) return 1;',
    'if(fprintf(file,"%s:%04x\\n","line",42)!=10) return 2;',
    'if(fprintf(file,"%c",0)!=1 || fclose(file)) return 3;',
    'file=fopen("/spool/format-out","r");',
    'if(!file || fread(data,1,sizeof data,file)!=11) return 4;',
    'if(strcmp(data,"line:002a\\n") || data[10]) return 5;',
    'if(fprintf(file,"blocked")!=-1 || !ferror(file)) return 6;',
    'if(fclose(file) || fprintf(NULL,"no stream")!=-1) return 7;',
    'if(fprintf(stderr,"format stderr: %d\\r\\n",7)!=18) return 8;',
    'return fprintf(stdout,"format stdout: %02d\\n",6)!=18;}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'fprintf.c', streamSource]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('man 3 printf | head -n 1', '\r\nSNPRINTF(3)  286BSD Library Functions\r\n');
    await command('cc -o /spool/formats /spool/formats.c', 'cc: wrote /spool/formats');
    await command('/spool/formats', '\r\n-32768\r\nnative formatter passed 0042 ok\r\n');
    await command('echo $?', '\r\n0\r\n');
    const encoded = await command('uuencode /spool/formats FORMAT', '\r\nend\r\n');
    assert.ok(decodeUu(encoded, 'FORMAT').readUInt16LE(2) < 896);
    await command('man 3 fprintf | head -n 1', '\r\nSNPRINTF(3)  286BSD Library Functions\r\n');
    await command('cc -o /spool/fprintf /spool/fprintf.c', 'cc: wrote /spool/fprintf');
    await command('/spool/fprintf', '\r\nformat stderr: 7\r\nformat stdout: 06\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('as -O -I /usr/src/sys/kern -b -o /spool/libworker.o /usr/src/sys/kern/worker-library.asm',
      'as: wrote /spool/libworker.o');
    await command('cmp /spool/libworker.o /lib/libworker.o', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('rm /spool/formats /spool/formats.c /spool/libworker.o', prompt);
    await command('rm /spool/fprintf /spool/fprintf.c /spool/format-out', prompt);
  });
  const clean = readFileSync(disk);
  const image = Buffer.from(clean);
  const { values } = shellBinary(readFileSync(shell));
  const locations = [rootLba, spoolLba - values.get('cf_root_extra_sectors'),
    spoolLba - values.get('cf_root_extra_sectors') + rootBankSectors];
  const bank = locations[values.get('cf_library_bank')];
  image[(image.readUInt32LE(454) + bank) * sectorBytes + values.get('cf_library_offset')] ^= 1;
  try {
    writeFileSync(disk, image);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect('native library unreadable or damaged');
      await command('echo ordinary shell commands still run', '\r\nordinary shell commands still run\r\n');
      await command('write /spool/puts-recovery.c int main(void) { puts("native output available"); return 0; }', prompt);
      await command('cc -o /spool/puts-recovery /spool/puts-recovery.c', 'cc: wrote /spool/puts-recovery');
      await command('/spool/puts-recovery', '\r\nnative output available\r\n');
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: native formatting uses shared CF code, which the guest rebuilds and the kernel rejects if damaged.');
}

async function checkNativeBlockIO(serial) {
  const source = join(scratch, 'blocks.c');
  const input = join(scratch, 'block-input');
  writeFileSync(input, Buffer.from(Array.from({ length: 600 }, (_, i) => i & 255)));
  writeFileSync(source, [
    '#include <stdio.h>',
    'int main(int argc, char **argv){',
    'FILE *file; char data[700]; char *line; size_t items;',
    'if(argc>1){if(fread(data,1,2,stdin)!=2 || fwrite(data,2,1,stdout)!=1) return 1;',
    'return fputs("\\n",stdout);}',
    'file=fopen("/spool/block-text","wb"); if(!file) return 2;',
    'if(fwrite("abcd\\nend",4,2,file)!=2 || fputc(255,file)!=255) return 3;',
    'if(fwrite(data,256,256,file) || fwrite(data,0,1,file) || fclose(file)) return 4;',
    'file=fopen("/spool/block-text","rb"); if(!file) return 5;',
    'items=fread(data,2,6,file);',
    'if(items!=4 || data[4]!=10 || (unsigned char)data[8]!=255) return 6;',
    'if(fread(data,1,6,file) || fclose(file)) return 7;',
    'file=fopen("/spool/block-text","r"); if(!file) return 8; data[0]=88;',
    'if(fgets(data,0,file) || data[0]!=88 || !fgets(data,1,file) || data[0]) return 9;',
    'line=fgets(data,4,file); if(!line || data[0]!=97 || data[2]!=99 || data[3]) return 10;',
    'if(!fgets(data,5,file) || data[0]!=100 || data[1]!=10 || data[2]) return 11;',
    'if(!fgets(data,15,file) || data[0]!=101 || (unsigned char)data[3]!=255 || data[4]) return 12;',
    'if(fgets(data,15,file) || data[0]!=101 || fclose(file)) return 13;',
    'file=fopen("/spool/block-input","r");',
    'if(!file || fread(data,300,2,file)!=2 || fclose(file)) return 14;',
    'file=fopen("/spool/block-copy","w");',
    'if(!file || fwrite(data,300,2,file)!=2 || fclose(file)) return 15;',
    'puts("native block and line I/O passed"); return 0;}', '',
  ].join('\n'));
  for (const [name, file] of [['blocks.c', source], ['block-input', input]]) {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, file]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/blocks /spool/blocks.c', 'cc: wrote /spool/blocks');
    await command('/spool/blocks', '\r\nnative block and line I/O passed\r\n');
    await command('cmp /spool/block-copy /spool/block-input', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('echo AB | /spool/blocks stdin', '\r\nAB\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('rm /spool/blocks /spool/blocks.c /spool/block-text /spool/block-input /spool/block-copy', prompt);
  });
  console.log('Passed: fgets handles bounded and unfinished lines; fread and fwrite transfer whole items across sectors and pipes.');
}

async function checkNativeStreamStatus(serial) {
  const source = join(scratch, 'stream-status.c');
  writeFileSync(source, [
    '#include <stdio.h>',
    '#include <unistd.h>', '#include <sys/wait.h>',
    'int main(int argc, char **argv){',
    'FILE *input, *output; char data[4]; int child, status[1];',
    'if(argc>1){if(feof(stdin) || ferror(stdin)) return 18;',
    'puts("native stream indicators passed"); return 0;}',
    'input=fopen("/spool/status-data","w+"); if(!input || fputs("A",input)) return 1;',
    'if(fclose(input)) return 2;',
    'input=fopen("/spool/status-data","r"); output=fopen("/spool/status-data","a");',
    'if(!input || !output || feof(input) || ferror(input)) return 3;',
    'if(fread(data,1,1,input)!=1 || data[0]!=65 || feof(input)) return 4;',
    'if(fgetc(input)!=EOF || !feof(input) || ferror(input)) return 5;',
    'if(fputc(66,output)!=66 || fclose(output) || fread(data,1,1,input)) return 6;',
    'clearerr(input); if(feof(input) || ferror(input) || fgetc(input)!=66) return 7;',
    'if(fwrite("X",1,1,input) || !ferror(input) || feof(input)) return 8;',
    'if(fgets(data,4,input) || !feof(input) || !ferror(input)) return 9;',
    'if(fclose(input)) return 10;',
    'input=fopen("/spool/status-data","a"); if(!input || feof(input) || ferror(input)) return 11;',
    'if(fread(data,1,4,input) || feof(input) || !ferror(input)) return 12;',
    'clearerr(input); if(ferror(input) || feof(input) || fclose(input)) return 13;',
    'if(fclose(stdin) || fgetc(stdin)!=EOF || !ferror(stdin) || feof(stdin)) return 14;',
    'child=fork(); if(child<0) return 15;',
    'if(!child){if(!ferror(stdin)) return 16; clearerr(stdin); return ferror(stdin);}',
    'if(waitpid(child,status,0)!=child || status[0] || !ferror(stdin)) return 17;',
    'return execl("/spool/stream-status","stream-status","fresh",0);}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'stream-status.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('man 3 feof | head -n 1', '\r\nFOPEN(3)  286BSD Library Functions\r\n');
    await command('cc -o /spool/stream-status /spool/stream-status.c', 'cc: wrote /spool/stream-status');
    await command('/spool/stream-status; echo $?', '\r\nnative stream indicators passed\r\n0\r\n');
    await command('rm /spool/status-data /spool/stream-status /spool/stream-status.c', prompt);
  });
  console.log('Passed: native stream indicators distinguish EOF from errors, survive fork, and reset on clearerr and exec.');
}

async function checkNativePushback(serial) {
  const source = join(scratch, 'pushback.c');
  const input = join(scratch, 'pushback-data');
  writeFileSync(input, Buffer.from([65, 255]));
  writeFileSync(source, [
    '#include <stdio.h>',
    'int main(int argc, char **argv){',
    'FILE *input, *other; char data[4];',
    'if(argc==3){',
    'puts("native terminal ready");',
    'if(getchar()!=EOF || !feof(stdin) || ferror(stdin)) return 12;',
    'if(ungetc(81,stdin)!=81 || feof(stdin) || getchar()!=81) return 13;',
    'puts("native terminal pushback passed"); return 0;}',
    'if(argc>1){',
    'if(getchar()!=65 || ungetc(90,stdin)!=90 || getchar()!=90 || getc(stdin)!=66) return 1;',
    'while(getchar()!=EOF){}',
    'if(!feof(stdin) || ferror(stdin) || ungetc(0,stdin) || feof(stdin) || getchar()) return 2;',
    'if(fclose(stdin) || getchar()!=EOF || !ferror(stdin) || feof(stdin)) return 14;',
    'puts("native stdin pushback passed"); return 0;}',
    'input=fopen("/spool/pushback-data","rb"); other=fopen("/spool/pushback-data","rb");',
    'if(!input || !other || ungetc(255,input)!=255) return 3;',
    'if(ungetc(EOF,input)!=EOF || ungetc(90,input)!=EOF || ferror(input)) return 4;',
    'clearerr(input);',
    'if(fread(data,1,2,input)!=2 || (unsigned char)data[0]!=255 || data[1]!=65) return 5;',
    'if(getc(other)!=65 || fgetc(input)!=255 || fgetc(input)!=EOF || !feof(input)) return 6;',
    'if(ungetc(10,input)!=10 || feof(input) || !fgets(data,4,input) || data[0]!=10 || data[1]) return 7;',
    'if(ungetc(0,input) || getc(input)) return 8;',
    'if(ungetc(90,input)!=90 || fclose(input) || ungetc(90,input)!=EOF) return 9;',
    'input=fopen("/spool/pushback-data","r"); if(!input || getc(input)!=65 || fclose(input)) return 10;',
    'input=fopen("/spool/pushback-data","a");',
    'if(!input || ungetc(90,input)!=EOF || ferror(input) || fclose(input) || fclose(other)) return 11;',
    'puts("native file pushback passed"); return 0;}', '',
  ].join('\n'));
  for (const [name, file] of [['pushback.c', source], ['pushback-data', input]]) {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, file]);
  }
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('man 3 ungetc | head -n 1', '\r\nFOPEN(3)  286BSD Library Functions\r\n');
    await command('cc -o /spool/pushback /spool/pushback.c', 'cc: wrote /spool/pushback');
    await command('/spool/pushback; echo $?', '\r\nnative file pushback passed\r\n0\r\n');
    await command('echo AB | /spool/pushback stdin; echo $?', '\r\nnative stdin pushback passed\r\n0\r\n');
    await command('/spool/pushback stdin terminal; echo $?', '\r\nnative terminal ready\r\n', false);
    guest.stdin.write('\x04');
    await expect('\r\nnative terminal pushback passed\r\n0\r\n');
    await command('rm /spool/pushback-data /spool/pushback.c /spool/pushback', prompt);
  });
  console.log('Passed: ungetc preserves one byte per stream and shares pushback with getchar, fgets, and fread.');
}

async function checkNativeStreamSeek(serial) {
  const source = join(scratch, 'stream-seek.c');
  writeFileSync(source, [
    '#include <stdio.h>',
    'int main(int argc, char **argv){',
    'FILE *file; int where;',
    'if(argc>1){',
    'if(getchar()!=65 || ungetc(90,stdin)!=90 || ftell(stdin)!=-1) return 1;',
    'if(fseek(stdin,0,SEEK_CUR)!=-1 || getchar()!=90 || getchar()!=66) return 2;',
    'puts("nonseekable stream passed"); return 0;}',
    'file=fopen("/spool/seek-data","w+"); if(!file || fputs("ABC",file)) return 3;',
    'if(ftell(file)!=3 || fseek(file,0,SEEK_SET) || ftell(file)) return 4;',
    'if(fgetc(file)!=65 || ftell(file)!=1 || ungetc(90,file)!=90 || ftell(file)) return 5;',
    'if(fseek(file,1,SEEK_CUR) || ftell(file)!=1 || fgetc(file)!=66) return 6;',
    'if(fseek(file,-1,SEEK_END) || fgetc(file)!=67 || fgetc(file)!=EOF || !feof(file)) return 7;',
    'if(fseek(file,0,SEEK_SET) || feof(file) || fgetc(file)!=65) return 8;',
    'if(ungetc(90,file)!=90 || fseek(file,0,9)!=-1 || fgetc(file)!=90) return 9;',
    'if(fseek(file,32767,SEEK_SET) || ftell(file)!=32767 || fseek(file,1,SEEK_CUR)) return 10;',
    'if(ftell(file)!=-1 || fgetc(file)!=EOF || !feof(file)) return 11;',
    'rewind(file); where=ftell(file); if(where || fgetc(file)!=65 || feof(file) || fclose(file)) return 12;',
    'file=fopen("/spool/seek-data","r");',
    'if(!file || fputc(88,file)!=EOF || !ferror(file) || fseek(file,1,SEEK_SET) || !ferror(file)) return 13;',
    'rewind(file); if(ferror(file) || fgetc(file)!=65 || fclose(file)) return 14;',
    'puts("native stream seek passed"); return 0;}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'stream-seek.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('man 3 fseek | head -n 1', '\r\nFOPEN(3)  286BSD Library Functions\r\n');
    await command('cc -o /spool/stream-seek /spool/stream-seek.c', 'cc: wrote /spool/stream-seek');
    await command('/spool/stream-seek; echo $?', '\r\nnative stream seek passed\r\n0\r\n');
    await command('echo AB | /spool/stream-seek stdin; echo $?', '\r\nnonseekable stream passed\r\n0\r\n');
    await command('rm /spool/seek-data /spool/stream-seek.c /spool/stream-seek', prompt);
  });
  console.log('Passed: fseek, ftell, and rewind handle pushback, indicator state, and nonseekable streams.');
}

async function checkNativeRev(serial) {
  const small = Buffer.from(Array.from({ length: 512 }, (_, i) => i & 1 ? 255 : 0));
  const large = Buffer.from(Array.from({ length: 16384 }, (_, i) => 65 + (i % 21)));
  const fixtures = [
    ['rev small', Buffer.concat([small, Buffer.from('\r\n\nEND')])],
    ['-rev', Buffer.from('ABC')],
    ['rev-stdin-ok', Buffer.from('CBA\n')],
    ['rev-small-ok', Buffer.concat([Buffer.from(small).reverse(), Buffer.from('\n\nDNE\nCBA\n')])],
    ['rev-large', Buffer.concat([large, Buffer.from('\r\n')])],
    ['rev-large-ok', Buffer.concat([Buffer.from(large).reverse(), Buffer.from('\n')])],
  ];
  for (const [name, bytes] of fixtures) {
    const source = join(scratch, name);
    writeFileSync(source, bytes);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/native-rev /usr/src/ports/extra/rev.c', 'cc: wrote /spool/native-rev');
    await command('cd /spool', prompt);
    await command('/spool/native-rev -- missing "rev small" -rev > /spool/rev-result',
      'rev: missing: cannot open');
    await command('echo $?', '\r\n1\r\n');
    await command('cmp /spool/rev-result /spool/rev-small-ok && echo rev-ok', '\r\nrev-ok\r\n');
    await command('cat ./-rev | /spool/native-rev > /spool/rev-result', prompt);
    await command('cmp /spool/rev-result /spool/rev-stdin-ok && echo rev-pipe-ok', '\r\nrev-pipe-ok\r\n');
    await command('/spool/native-rev /spool/rev-large > /spool/rev-result',
      'input line too long for available memory');
    await command('echo $?', '\r\n1\r\n');
  });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('/spool/native-rev /spool/rev-large > /spool/rev-result', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cmp /spool/rev-result /spool/rev-large-ok && echo rev-ok', '\r\nrev-ok\r\n');
    for (const [name] of fixtures) await command('rm "/spool/' + name + '"', prompt);
    await command('rm /spool/rev-result /spool/native-rev', prompt);
  }, 20000, '4M');
  console.log('Passed: native rev handles binary lines, multiple files, conventional memory, and 16 KiB lines.');
}

async function checkAwkHeap(serial) {
  const fixture = join(scratch, 'awk-long.txt');
  writeFileSync(fixture, 'x:'.repeat(1400) + 'tail\nshort:last\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'awk-long', fixture]);
  for (const [name, text] of [
    ['awk-rules', 'BEGIN {print "start"}\n/last/ {print NR, $1}\nEND {print "total", NR}\n'],
    ['awk-big-rules', ' '.repeat(192)],
    ['awk-bad-rules', 'BEGIN {print "start"}\0{}'],
  ]) {
    const path = join(scratch, name);
    writeFileSync(path, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/awk-test /usr/src/ports/extra/awk.c', 'cc: wrote /spool/awk-test');
    await command("echo a:b | /spool/awk-test -F: '{print NF, $2}'", '\r\n2 b\r\n');
    await command(`echo root:wheel | /spool/awk-test -F: '/root/ {print "user:", $1, "group:", $2}'`,
      '\r\nuser: root group: wheel\r\n');
    await command(String.raw`echo a | /spool/awk-test '{print "\"", "\\", "", NF}'`, '\r\n" \\  1\r\n');
    await command(`echo a | /spool/awk-test '{print "unterminated}'`, 'awk: expected { print ... }');
    await command('echo $?', '\r\n2\r\n');
    await command(`echo -n a:b | /spool/awk-test -F: 'END {print NR, NF, $2}'`, '\r\n1 2 b\r\n');
    await command(`/spool/awk-test 'END {print NR, NF}' /dev/null`, '\r\n0 0\r\n');
    await command('write /spool/awk-short first record', prompt);
    await command('append /spool/awk-short last text', prompt);
    await command('/spool/awk-test -f /spool/awk-rules /spool/awk-short',
      '\r\nstart\r\n2 last\r\ntotal 2\r\n');
    for (const name of ['awk-big-rules', 'awk-bad-rules']) {
      await command('/spool/awk-test -f /spool/' + name, 'awk: cannot read program');
      await command('echo $?', '\r\n1\r\n');
    }
    await command(`/spool/awk-test 'END {print NR, NF, $2}' /spool/awk-short /spool/awk-short /dev/null`,
      '\r\n4 2 text\r\n');
    await command(`/spool/awk-test 'END{print NR, $2}; BEGIN{print "start", NR}; /last/{print NR, $1}' /spool/awk-short`,
      '\r\nstart 0\r\n2 last\r\n2 text\r\n');
    await command(`/spool/awk-test 'END {print NR}' /spool/nonexistent`, 'awk: cannot open input');
    await command('echo $?', '\r\n1\r\n');
    await command("/spool/awk-test '{print NF}' /spool/awk-long", 'awk: invalid or long record');
    await command('echo $?', '\r\n1\r\n');
  });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command("/spool/awk-test -F: '{print NF, $1401}' /spool/awk-long", '\r\n1401 tail\r\n2 \r\n');
    await command('echo $?', '\r\n0\r\n');
    await command(`/spool/awk-test -F: 'END {print NR, NF, $2}' /spool/awk-long /spool/awk-long`, '\r\n4 2 last\r\n');
    await command('rm /spool/awk-test /spool/awk-long /spool/awk-short /spool/awk-rules /spool/awk-big-rules /spool/awk-bad-rules', prompt);
  }, 10000, '4M');
  console.log('Passed: awk grows long records with extended RAM and preserves its conventional-memory limit.');
  console.log('Passed: awk END reports the total and final fields for pipes, empty input and multiple files.');
  console.log('Passed: awk reads multiline -f programs and rejects oversized or binary scripts.');
}

async function checkWhoStamp(serial) {
  const timed = [...serial, '-rtc', 'base=2024-02-29T12:34:00,clock=vm'];
  await withGuest(timed, async (_guest, expect, command) => {
    await expect(prompt);
    const initial = await command('who -Hm', 'root\tttyv0\t2024-02-29 12:34');
    assert.match(initial, /USER\tTTY\tLOGIN \(UTC\)/);
    await command('date 2403010102.00', '2024-03-01 01:02:');
    const current = await command('who am I', 'root\tttyv0\t2024-02-29 12:34');
    assert.doesNotMatch(current, /LOGIN \(UTC\)|2024-03-01/);
    await command('who am somebody', 'usage: who [-Hm] [am i]');
    await command('echo $?', '\r\n1\r\n');
    await command('man who', 'WHO(1)  286BSD General Commands');
    const named = await command('w root', 'root\tttyv0\t-\t12:34');
    assert.match(named, /FROM\tLOGIN@\tIDLE\(s\)\tWHAT/);
    const quiet = await command('w -nh 0', 'root\tttyv0\t-\t12:34');
    assert.doesNotMatch(quiet, /WHAT|load averages:/);
    const absent = await command('w -h games', prompt);
    assert.doesNotMatch(absent, /\ttty|WHAT/);
    await command('echo $?', '\r\n0\r\n');
    await command('w -h unknown', 'usage: w [-hn] [USER]');
    await command('echo $?', '\r\n1\r\n');
    await command('last -n 1', 'root\tttyv0\t2024-02-29 12:34 - still logged in');
    await command('last -n 1 root', 'root\tttyv0\t2024-02-29 12:34 - still logged in');
    const noHistory = await command('last games noaccount', 'LOGIN - LOGOUT');
    assert.doesNotMatch(noHistory, /\ttty/);
    await command('echo $?', '\r\n0\r\n');
    const empty = await command('last -n 0', 'LOGIN - LOGOUT');
    assert.doesNotMatch(empty, /\ttty/);
    await command('last -n 65536', 'usage: last [-n NUMBER]');
    await command('echo $?', '\r\n1\r\n');
    await command('man last', 'LAST(1)  286BSD General Commands');
  });
  console.log('Passed: who displays the saved UTC login time after the console changes the RTC.');
}

async function checkTimePipeline(serial) {
  const report = /\r\nreal (\d+)\.(\d{2})\r\n/;
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const elapsed = await command('time sleep 1', '\r\nreal ');
    const interval = elapsed.match(report);
    assert.ok(interval, elapsed);
    assert.ok(Number(interval[1]) >= 1, elapsed);
    await command('echo $?', '\r\n0\r\n');
    for (const [duration, ticks] of [['.001', 1], ['0.205', 21]]) {
      const sample = await command('time sleep ' + duration, '\r\nreal ');
      const parts = sample.match(report);
      assert.ok(parts && Number(parts[1]) * 100 + Number(parts[2]) >= ticks, sample);
      await command('echo $?', '\r\n0\r\n');
    }
    await command('sleep .25 &', 'started PID ');
    await command('wait $!', prompt);
    await command('echo $?', '\r\n0\r\n');
    for (const bad of ['.', '0.1.2', '300.0001']) {
      await command('sleep ' + bad, 'usage: sleep');
      await command('echo $?', '\r\n1\r\n');
    }

    const pipeline = await command('time echo cf-pipeline | grep cf > /tmp/timed', '\r\nreal ');
    assert.match(pipeline, report);
    assert.doesNotMatch(pipeline, /\r\ncf-pipeline\r\n/);
    const redirected = await command('cat /tmp/timed', '\r\ncf-pipeline\r\n');
    assert.doesNotMatch(redirected, report);
    await command('rm /tmp/timed', prompt);
    await command('time false || echo "failed=$?"', '\r\nfailed=1\r\n');

    const nested = await command("time sh -c 'time false'", '\r\nreal ');
    assert.equal(nested.split('\r\nreal ').length - 1, 2, nested);
    await command('echo $?', '\r\n1\r\n');
    await command('time', 'usage: time command');
    await command('echo $?', '\r\n2\r\n');
  });
  console.log('Passed: time reports PIT elapsed time on stderr and preserves nested pipelines and exit statuses.');
}

async function checkLastStamps(serial) {
  const clean = readFileSync(disk);
  const first = [...serial, '-rtc', 'base=2024-02-29T12:34:00,clock=vm'];
  const second = [...serial, '-rtc', 'base=2025-01-02T03:04:00,clock=vm'];
  try {
    await withGuest(first, async (_guest, expect, command) => {
      await expect(prompt);
      await command('date 2403010102.00', '2024-03-01 01:02:');
      await command('last', 'root\tttyv0\t2024-02-29 12:34 - still logged in');
      await command('sync', prompt);
      await command('echo $?', '\r\n0\r\n');
    });
    await withGuest(second, async (_guest, expect, command) => {
      await expect(prompt);
      const both = await command('last', 'root\tttyv0\t2024-02-29 12:34 - previous boot');
      assert.match(both, /root\tttyv0\t2025-01-02 03:04 - still logged in/);
    });

    const damaged = readFileSync(disk);
    const start = damaged.readUInt32LE(454);
    const firstBank = (start + logLbaA) * sectorBytes;
    assert.equal(damaged.readUInt16LE(firstBank + 16), 1);
    const historyStamps = sectorBytes + logPayloadBytes + 12 * 8;
    damaged[firstBank + historyStamps] ^= 1;
    writeFileSync(disk, damaged);
    await withGuest(second, async (_guest, expect, command) => {
      await expect(prompt);
      await command('last', 'root\tttyv0\t0s after boot - previous boot');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: last preserves UTC login times across clock changes and reboot, with a fallback for damaged timestamp data.');
}

async function checkSpoolExecMode(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'exec-mode.sh');
  try {
    writeFileSync(source, '#!/bin/sh\necho script ran\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'exec-mode', source]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('chmod +x /spool/exec-mode && test -x /spool/exec-mode && echo executable', '\r\nexecutable\r\n');
      await command('ls -lF /spool/exec-mode', '\r\n-rwxr-xr-x ');
      await command('/spool/exec-mode', '\r\nscript ran\r\n');
      await command('cp -p /spool/exec-mode /spool/exec-copy', prompt);
      await command('test -x /spool/exec-copy && echo mode-copied', '\r\nmode-copied\r\n');
      await command('chmod 0644 /spool/missing /spool/exec-mode', 'chmod: cannot change execute permission');
      await command('echo $?', '\r\n1\r\n');
      await command('test ! -x /spool/exec-mode && echo mode-cleared', '\r\nmode-cleared\r\n');
      await command('chmod 755 /spool/exec-mode && test -x /spool/exec-mode && echo mode-set', '\r\nmode-set\r\n');
      await command('chmod 0600 /spool/exec-mode', 'usage: chmod MODE FILE ...');
      await command('echo $?', '\r\n2\r\n');
      await command('test -x /spool/exec-mode && echo mode-preserved', '\r\nmode-preserved\r\n');
      await command('chmod 644 /spool/exec-mode && mv /spool/exec-mode /spool/no-exec', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cp -p /spool/exec-copy /spool/deny-copy', prompt);
      await command('test -x /spool/deny-copy && echo mode-before-replace', '\r\nmode-before-replace\r\n');
      await command('cp -p /spool/no-exec /spool/deny-copy', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('write /spool/sync-script write /root/sync-proof home', prompt);
      await command('append /spool/sync-script write /tmp/sync-proof shared', prompt);
      await command('append /spool/sync-script sync', prompt);
      await command('sh /spool/sync-script', 'Disk generation');
    });
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cat /root/sync-proof /tmp/sync-proof', '\r\nhome\r\nshared\r\n');
      await command('test -f /spool/no-exec && test ! -x /spool/no-exec && echo mode-saved', '\r\nmode-saved\r\n');
      await command('/spool/no-exec', 'permission denied');
      await command('echo $?', '\r\n126\r\n');
      await command('sh /spool/no-exec', '\r\nscript ran\r\n');
      await command('/spool/exec-copy', '\r\nscript ran\r\n');
      await command('/spool/deny-copy', 'permission denied');
      await command('echo $?', '\r\n126\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: chmod and cp -p save CF execute permission across copy, rename, and reboot.');
  console.log('Passed: sync saves home and temporary files edited earlier in the same script.');
}

async function checkDfInodes(serial) {
  const clean = readFileSync(disk);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const row = output => {
      assert.match(output, /iused +ifree +%iused/);
      const match = output.match(/\r\nusrfs +(\d+) +(\d+) +(\d+) +(\d+)% +(\d+) +(\d+) +(\d+)% {2}\/usr\r\n/);
      assert.ok(match, output);
      return match.slice(1).map(Number);
    };
    const normal = await command('df -i', prompt);
    assert.match(normal, /Filesystem +512-blocks +Used +Avail +Capacity +iused +ifree +%iused {2}Mounted on/);
    const root = normal.match(/\r\ncfroot +(\d+) +\1 +0 +100% +- +- +- {2}\/\r\n/);
    assert.ok(root && Number(root[1]) > 0, normal);
    assert.doesNotMatch(normal, /\r\nmsdosfs /);
    const types = result => [...result.matchAll(/\r\n(cfroot|ramfs|usrfs|msdosfs) +/g)].map(match => match[1]);
    assert.deepEqual(types(await command('df -t cfroot,usrfs', prompt)), ['cfroot', 'usrfs']);
    assert.deepEqual(types(await command('df -ht noramfs,cfroot', prompt)), ['usrfs']);
    assert.deepEqual(types(await command('df -t ramfs /usr /tmp /root', prompt)), ['ramfs', 'ramfs']);
    assert.deepEqual(types(await command('df -t msdosfs', prompt)), []);
    await command('echo $?', '\r\n0\r\n');
    await command('df -t cfroot,', 'usage: df');
    await command('echo $?', '\r\n2\r\n');
    await command('df -t cfroot -t ramfs', 'usage: df');
    await command('echo $?', '\r\n2\r\n');
    const before = row(normal);
    assert.equal(before[0], (before[4] + before[5]) * extentSectors);
    assert.equal(before[1], before[4] * extentSectors);
    assert.equal(before[2], before[5] * extentSectors);
    assert.equal(before[6], Math.ceil(before[4] * 100 / (before[4] + before[5])));
    const kilo = await command('df -k -i', prompt);
    assert.match(kilo, /1K-blocks/);
    assert.deepEqual(row(kilo), before.map((value, index) => index < 3 ? value / 2 : value));
    const human = await command('df -hi /spool', prompt);
    assert.match(human, /Filesystem +Size +Used +Avail +Capacity +iused +ifree +%iused/);
    const readable = human.match(/\r\nusrfs +([\d.]+M) +([\d.]+[BKM]) +([\d.]+[BKM]) +(\d+)% +(\d+) +(\d+) +(\d+)% {2}\/usr\r\n/);
    assert.ok(readable, human);
    assert.equal(readable[1], (before[0] / 2048).toFixed(1) + 'M');
    assert.deepEqual(readable.slice(4).map(Number), before.slice(3));
    await command('mkdir /spool/df-entry', prompt);
    await command('touch /spool/df-entry/file', prompt);
    const after = row(await command('df -ik', prompt));
    assert.deepEqual(after.slice(4, 6), [before[4] + 2, before[5] - 2]);
    await command('cd /spool/df-entry', prompt);
    const byFile = await command('df -ik file', prompt);
    assert.deepEqual(row(byFile), after);
    assert.doesNotMatch(byFile, /\r\n(?:ramfs|cfroot|msdosfs) /);
    const temporary = await command('df /tmp', prompt);
    assert.match(temporary, /\r\nramfs +12 [^\r\n]+ {2}\/tmp\r\n/);
    assert.doesNotMatch(temporary, / {2}\/(?:usr|root)\r\n/);
    const tmpUsed = Number(temporary.match(/\r\nramfs +12 +(\d+) /)[1]);
    if (!tmpUsed) {
      await command('touch /tmp/df-byte', prompt);
      assert.match(await command('df -h /tmp', prompt), /\r\nramfs +6\.0K +512B +5\.5K +9% {2}\/tmp\r\n/);
      await command('rm /tmp/df-byte', prompt);
    }
    const home = await command('df -k /root', prompt);
    assert.match(home, /\r\nramfs +4 [^\r\n]+ {2}\/root\r\n/);
    assert.doesNotMatch(home, / {2}\/(?:tmp|usr)\r\n/);
    const selected = await command('df -hi -- /spool /spool/df-entry/absent / /tmp /root', prompt);
    assert.match(selected, /No such file/);
    assert.equal([...selected.matchAll(/\r\nFilesystem /g)].length, 1);
    const mounts = [...selected.matchAll(/\r\n(?:usrfs|cfroot|ramfs) [^\r\n]+ {2}(\/\S*)/g)];
    assert.deepEqual(mounts.map(match => match[1]), ['/usr', '/', '/tmp', '/root']);
    await command('echo $?', '\r\n1\r\n');
    await command('df -h /tmp /usr', 'usrfs');
    await command('echo $?', '\r\n0\r\n');
    await command('df /spool/df-entry/absent', 'No such file');
    await command('echo $?', '\r\n1\r\n');
    assert.ok((await command('df /etc/passwd', prompt)).includes(' 100%  /\r\n'));
    const readOnly = await command('df -k /usr/include/stdio.h /usr/src/sys/kern/Makefile.at', prompt);
    assert.equal([...readOnly.matchAll(/\r\ncfroot [^\r\n]+ {2}\/(?=\r\n)/g)].length, 2, readOnly);
    assert.doesNotMatch(readOnly, /\r\nusrfs /);
    await command('echo $?', '\r\n0\r\n');
    assert.match(await command('df -kb /', prompt), /Filesystem +512-blocks/);
    assert.match(await command('df -hk /', prompt), /Filesystem +1K-blocks/);
    assert.match(await command('df -kh /', prompt), /Filesystem +Size/);
    await command('df /mnt/dos', 'df: /mnt/dos is not mounted');
    await command('echo $?', '\r\n1\r\n');
    await command('cd /root', prompt);
    await command('rm /spool/df-entry/file', prompt);
    await command('rmdir /spool/df-entry', prompt);
    assert.deepEqual(row(await command('df -i', prompt)), before);
    await command('df -x', 'usage: df [-bhik]');
    await command('echo $?', '\r\n2\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: df tracks used and free slots in blocks and human-readable units, with selection by path or filesystem type.');
}

async function checkSpoolMtime(serial) {
  const baseline = readFileSync(disk);
  const timed = [...serial, '-rtc', 'base=2024-02-29T12:34:00,clock=vm'];
  const earliest = 'Feb 29 12:34';
  const updated = 'Feb 29 12:36';
  const overwritten = 'Feb 29 12:37';
  const source = join(scratch, 'mtime-host.txt');
  const manifest = join(scratch, 'incremental.mk');
  const importedAt = new Date('1998-07-01T01:02:04Z');
  writeFileSync(source, 'imported content\n');
  utimesSync(source, importedAt, importedAt);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'mtime-host', source]);
  writeFileSync(manifest, [
    '.PHONY: /spool/inc-always-extra /spool/inc-always /spool/force-build',
    '/spool/inc-one: /spool/inc.c', '/spool/inc-two: /spool/inc.c',
    '\t@$(CC) -o $@ $<',
    '/spool/inc-always: /spool/inc.c', '\t@$(CC) -o ${.TARGET} $<',
    '/spool/inc-force: /spool/inc.c /spool/force-build', '\t@$(CC) -o $@ $<',
    '/spool/inc-many: /spool/inc.c /spool/inc-data', '\t@$(CC) -o $@ $<',
    '/spool/inc-gen: /spool/inc.c /spool/inc-generated', '\t@$(CC) -o $@ $<',
    '/spool/inc-generated: /spool/inc-data', '\tcat $< > $@',
    'recipe-cycle: recipe-cycle', '\t@echo unexpected cycle recipe', '',
    '.PHONY: /spool/ood-force',
    '/spool/ood-force: /spool/ood-old /spool/ood-pick', '\t@echo "phony [$?]"',
    'ood-empty:', '\t@echo "empty [${.OODATE}]"',
    '/spool/ood-report: /spool/ood-old /spool/ood-pick /spool/ood-pick',
    '\t@echo "short [$?]"', '\t@touch -t 202402291203.00 $@',
    '\t@echo "named [${.OODATE}]"', '\t@echo "selected [${.OODATE:M*/ood-pick}]"', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'incremental.mk', manifest]);
  await withGuest(timed, async (_guest, expect, command) => {
    await expect(prompt);
    await command('ls -l /spool/mtime-host', 'Jul  1  1998 /spool/mtime-host');
    await command('ls -lT /spool/mtime-host', 'Jul  1 01:02:04 1998 /spool/mtime-host');
    await command('mkdir /spool/stamped', prompt);
    await command('cp -p /spool/mtime-host /spool/stamped/file', prompt);
    await command('touch -t 200109090809.10 /spool/stamped', prompt);
    await command('cp -Rp /spool/stamped /spool/stamp-copy', prompt);
    await command('ls -ldT /spool/stamp-copy', 'Sep  9 08:09:10 2001 /spool/stamp-copy');
    await command('ls -lT /spool/stamp-copy/file', 'Jul  1 01:02:04 1998 /spool/stamp-copy/file');
    await command('cmp /spool/mtime-host /spool/stamp-copy/file && echo copy-ok', '\r\ncopy-ok\r\n');
    await command('rm -r /spool/stamped /spool/stamp-copy', prompt);
    await command('write /spool/mtime first', prompt);
    await command('ls -l /spool/mtime', earliest + ' /spool/mtime');
    await command('test /spool/mtime -nt /spool/mtime-host && echo newer-spool', '\r\nnewer-spool\r\n');
    await command('[ /spool/mtime-host -ot /spool/mtime ] && echo older-spool', '\r\nolder-spool\r\n');
    await command('date 2402291236.00', '2024-02-29 12:36:');
    await command('write /spool/mtime other', prompt);
    await command('ls -l /spool/mtime', updated + ' /spool/mtime');
    const namesByTime = output => output.split('\r\n').filter(name => ['mtime', 'mtime-host'].includes(name));
    assert.deepEqual(namesByTime(await command('ls -1t /spool', prompt)), ['mtime', 'mtime-host']);
    assert.deepEqual(namesByTime(await command('ls -1tr /spool', prompt)), ['mtime-host', 'mtime']);
    await command('date 2402291237.00', '2024-02-29 12:37:');
    await command('write /tmp/update.c int main(void){int f=open("/spool/mtime",1); if(f<0 || write(f,"B",1)!=1) return 1; return 0;}', prompt);
    await command('cc /tmp/update.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('mv /spool/mtime /spool/mtime-moved', prompt);
    await command('ls -l /spool', overwritten + ' mtime-moved');
    await command('cat /spool/mtime-moved', '\r\nBther\r\n');
    await command('date 2402291238.00', '2024-02-29 12:38:');
    await command('write /spool/inc.c int main(void) { return 13; }', prompt);
    await command('write /spool/inc-data input', prompt);
    const targets = ['/spool/inc-one', '/spool/inc-two', '/spool/inc-many'];
    const query = 'make -q -f /spool/incremental.mk ';
    const pending = await command('make -nq -f /spool/incremental.mk /spool/inc-one', prompt);
    assert.doesNotMatch(pending, /cc -o|cc: wrote/);
    await command('echo $?', '\r\n1\r\n');
    await command('test ! -e /spool/inc-one', prompt);
    await command('echo $?', '\r\n0\r\n');
    for (const target of targets) {
      await command('date 2402291238.00', '2024-02-29 12:38:');
      await command('make -f /spool/incremental.mk ' + target, 'cc: wrote ' + target);
      await command('date 2402291240.00', '2024-02-29 12:40:');
      await command('make -f /spool/incremental.mk ' + target, 'cc: wrote ' + target);
      const current = await command('make -f /spool/incremental.mk ' + target, target + ' is up to date.');
      assert.doesNotMatch(current, /cc: wrote/);
      assert.doesNotMatch(await command(query + target, prompt), /cc: wrote|up to date/);
      await command('echo $?', '\r\n0\r\n');
    }
    await command(query + '/spool/inc-gen', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('test ! -e /spool/inc-generated', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(query + 'recipe-cycle', 'make: bad or missing rule');
    await command('echo $?', '\r\n2\r\n');
    await command('date 2402291239.00', '2024-02-29 12:39:');
    await command('make -f /spool/incremental.mk /spool/inc-always', 'cc: wrote /spool/inc-always');
    await command('date 2402291240.00', '2024-02-29 12:40:');
    await command('make -f /spool/incremental.mk /spool/inc-always', 'cc: wrote /spool/inc-always');
    await command('make -f /spool/incremental.mk /spool/force-build', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('date 2402291239.00', '2024-02-29 12:39:');
    await command('write /spool/force-build dated file', prompt);
    await command('date 2402291240.00', '2024-02-29 12:40:');
    for (let run = 0; run < 2; run++) {
      await command('make -f /spool/incremental.mk /spool/inc-force', 'cc: wrote /spool/inc-force');
    }
    await command('date 2402291241.00', '2024-02-29 12:41:');
    await command('write /spool/inc.c int main(void) { return 17; }', prompt);
    for (const target of targets) {
      await command('make -f /spool/incremental.mk ' + target, 'cc: wrote ' + target);
      await command(target, prompt);
      await command('echo $?', '\r\n17\r\n');
    }
    await command('date 2402291242.00', '2024-02-29 12:42:');
    await command('write /spool/inc-data changed', prompt);
    await command('make -f /spool/incremental.mk /spool/inc-many', 'cc: wrote /spool/inc-many');
    const generated = await command('make -f /spool/incremental.mk /spool/inc-gen', 'cc: wrote /spool/inc-gen');
    assert.match(generated, /cat \/spool\/inc-data > \/spool\/inc-generated\r\ncc: wrote \/spool\/inc-gen/);
    await command('cat /spool/inc-generated', '\r\nchanged\r\n');
    await command('/spool/inc-gen', prompt);
    await command('echo $?', '\r\n17\r\n');
    await command('touch -t 202402291200.00 /spool/ood-old', prompt);
    await command('touch -t 202402291202.00 /spool/ood-pick', prompt);
    await command('touch -t 202402291201.00 /spool/ood-report', prompt);
    const rule = 'make -f /spool/incremental.mk ';
    const changed = await command(rule + '/spool/ood-report ood-empty', '\r\nempty []\r\n');
    assert.match(changed, /\r\nshort \[\/spool\/ood-pick\]\r\nnamed \[\/spool\/ood-pick\]\r\nselected \[\/spool\/ood-pick\]\r\n/);
    await command(rule + '/spool/ood-report', '/spool/ood-report is up to date.');
    await command('rm /spool/ood-report', prompt);
    await command(rule + '/spool/ood-report', '\r\nshort [/spool/ood-old /spool/ood-pick]\r\n');
    await command('touch -t 202402291203.00 /spool/ood-force', prompt);
    await command(rule + '/spool/ood-force', '\r\nphony [/spool/ood-old /spool/ood-pick]\r\n');
    const cycle = await command('make -f /spool/incremental.mk recipe-cycle', 'make: bad or missing rule');
    assert.doesNotMatch(cycle, /unexpected cycle recipe/);
    await command('date 2402291243.00', '2024-02-29 12:43:');
    await command('touch /spool/inc-data', prompt);
    await command('make -f /spool/incremental.mk /spool/inc-many', 'cc: wrote /spool/inc-many');
    await command('cat /spool/inc-data', '\r\nchanged\r\n');
    await command('touch /spool/touch-empty "/spool/touch second"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -l /spool/touch-empty', '0 Feb 29 12:43 /spool/touch-empty');
    await command('ls -l "/spool/touch second"', '0 Feb 29 12:43 /spool/touch second');
    await command('mkdir /spool/touch-dir', prompt);
    await command('ls -ld /spool/touch-dir', 'Feb 29 12:43 /spool/touch-dir');
    await command('date 2402291244.00', '2024-02-29 12:44:');
    await command('touch -c /spool/touch-dir /spool/touch-absent /spool/touch-missing/child', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -ld /spool/touch-dir', 'Feb 29 12:44 /spool/touch-dir');
    await command('test ! -e /spool/touch-absent && test ! -e /spool/touch-missing', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('touch -c "/spool/touch second" /tmp/touch-absent', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -l "/spool/touch second"', '0 Feb 29 12:44 /spool/touch second');
    await command('test ! -e /tmp/touch-absent', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('touch -r /spool/touch-empty /spool/touch-dir /spool/copied-stamp', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -ld /spool/touch-dir', 'Feb 29 12:43 /spool/touch-dir');
    await command('ls -l /spool/copied-stamp', '0 Feb 29 12:43 /spool/copied-stamp');
    await command('write /spool/time-content bytes stay put', prompt);
    await command('touch -c -r "/spool/touch second" /spool/copied-stamp /spool/ref-absent /spool/ref-missing/child', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -l /spool/copied-stamp', '0 Feb 29 12:44 /spool/copied-stamp');
    await command('test ! -e /spool/ref-absent && test ! -e /spool/ref-missing', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('touch -r /spool/touch-empty /spool/time-content', prompt);
    await command('ls -l /spool/time-content', 'Feb 29 12:43 /spool/time-content');
    await command('cat /spool/time-content', '\r\nbytes stay put\r\n');
    await command('touch -r /spool/ref-absent /spool/ref-invalid', 'reference file has no modification time');
    await command('echo $?', '\r\n1\r\n');
    await command('test ! -e /spool/ref-invalid', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('touch -t 200002291318.59 /spool/time-content /spool/explicit-stamp', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -lT /spool/time-content', 'Feb 29 13:18:58 2000 /spool/time-content');
    await command('cat /spool/time-content', '\r\nbytes stay put\r\n');
    await command('touch -c -t 9912312359 /spool/touch-dir /spool/ref-absent', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -ldT /spool/touch-dir', 'Dec 31 23:59:00 1999 /spool/touch-dir');
    await command('test ! -e /spool/ref-absent', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('touch -t 07070809.02 /spool/time-current-year', prompt);
    await command('ls -lT /spool/time-current-year', 'Jul  7 08:09:02 2024 /spool/time-current-year');
    await command('touch -t 210712312359.58 /spool/time-max', prompt);
    await command('ls -lT /spool/time-max', 'Dec 31 23:59:58 2107 /spool/time-max');
    for (const invalid of ['210002291212', '197912311200', '210801011200', '202404311626', '07072409', '07070809.7']) {
      await command('touch -t ' + invalid + ' /spool/time-invalid', 'touch: invalid timestamp');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('test ! -e /spool/time-invalid', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('date', '2024-02-29 12:44:');
    await command('rm /spool/inc-data', prompt);
    const missing = await command('make -f /spool/incremental.mk /spool/inc-many', 'make: bad or missing rule');
    assert.doesNotMatch(missing, /cc: wrote/);
  });
  await withGuest(timed, async (_guest, expect, command) => {
    await expect(prompt);
    await command('ls -l /spool/mtime-moved', overwritten + ' /spool/mtime-moved');
    await command('ls -ldT /spool/touch-dir', 'Dec 31 23:59:00 1999 /spool/touch-dir');
    await command('ls -l /spool/copied-stamp', '0 Feb 29 12:44 /spool/copied-stamp');
    await command('ls -l /spool/touch-empty', '0 Feb 29 12:43 /spool/touch-empty');
    await command('ls -lT /spool/explicit-stamp', 'Feb 29 13:18:58 2000 /spool/explicit-stamp');
  });
  writeFileSync(disk, baseline);
  console.log('Passed: CF modification times show in ls and survive host import, same-size shell and native updates, rename, and reboot.');
  console.log('Passed: touch creates multiple files, updates quoted names and directories, and skips missing paths with -c.');
  console.log('Passed: touch -r copies a timestamp to files and directories, including new files, with reboot persistence.');
  console.log('Passed: touch -t validates BSD timestamp forms, preserves file data and the RTC, and persists across reboot.');
  console.log('Passed: touch creates empty CF files, updates existing timestamps, and triggers make without changing source bytes.');
  console.log('Passed: make checks each prerequisite, builds generated dependencies first, and stops on missing or cyclic input.');
  console.log('Passed: make -q reports stale, current, and invalid targets without running recipes.');
  console.log('Passed: .PHONY rebuilds dated targets and satisfies or forces their prerequisites.');
  console.log('Passed: make expands only outdated prerequisites in $? and .OODATE across recipe lines.');
}

async function checkTextSwap(command) {
  const terms = 1040;
  await command('write /spool/swap.c static int state=40;', prompt);
  await command('append /spool/swap.c int main(void){state=state+2; sleep(4); puts("CF worker resumed"); return state-42', prompt);
  for (let term = 0; term < terms; term += 24) {
    await command('append /spool/swap.c ' + '+257'.repeat(Math.min(24, terms - term)), prompt);
  }
  await command('append /spool/swap.c ;}', prompt);
  await command('cc /spool/swap.c', 'bytes of 80286 code');
  await command('cc -o /spool/swap-test /spool/swap.c', 'cc: wrote /spool/swap-test');
  const encoded = await command('uuencode /spool/swap-test PROGRAM.BIN', '\r\nend\r\n');
  const program = decodeUu(encoded, 'PROGRAM.BIN');
  assert.ok(program.readUInt16LE(2) > 3072);
  const image = readFileSync(disk);
  const start = image.indexOf(program, (image.readUInt32LE(454) + spoolLba) * sectorBytes);
  const tailByte = 6 * sectorBytes + 23;
  assert.ok(start >= 0 && start % sectorBytes === 0 && 8 + program.readUInt16LE(2) > tailByte);
  const damage = start + tailByte;

  const written = [];
  for (const executable of ['./a.out', '/spool/swap-test']) {
    const before = await command('swapctl', 'sectors written ');
    await command(executable + ' &', 'started PID 5');
    await command('stop 5', prompt);
    const after = await command('swapctl out 5', 'sectors written ');
    written.push(Number(after.match(/sectors written (\d+)/)[1]) -
      Number(before.match(/sectors written (\d+)/)[1]));
    const name = executable === './a.out' ? executable : 'swap-test';
    await command('jobs', '5 ttyv0 W    ' + name);
    const selected = await command('ps -p 5', '5 ttyv0 W    ' + name);
    assert.doesNotMatch(selected, /\r\n\s+1 ttyv0/);
    await command('ps', '5 ttyv0 W    ' + name);
    const owners = await command('ps aux', 'USER     PID TTY   STAT    TIME COMMAND');
    assert.match(owners, /\r\nroot +5 ttyv0 W +\d+:\d\d /);
    const selectedOwner = await command('ps -p 5 -u', 'USER     PID TTY   STAT    TIME COMMAND');
    assert.match(selectedOwner, /\r\nroot +5 ttyv0 W +\d+:\d\d /);
    assert.doesNotMatch(selectedOwner, /\r\nroot +1 ttyv0/);
    if (executable === '/spool/swap-test') {
      const fd = openSync(disk, 'r+');
      try {
        assert.equal(writeSync(fd, Buffer.from([image[damage] ^ 1]), 0, 1, damage), 1);
        await command('bg 5', 'sh: no such job or no free process slot');
        await command('jobs', '5 ttyv0 W');
      } finally {
        assert.equal(writeSync(fd, image, damage, 1, damage), 1);
        closeSync(fd);
      }
    }
    await command('bg 5', prompt);
    await command('wait 5', '\r\nCF worker resumed\r\n');
    await command('echo $?', `\r\n${terms & 255}\r\n`);
    await command('ps -p5', prompt);
    await command('echo $?', '\r\n1\r\n');
  }
  assert.equal(written[0] - written[1], 7, written);
  await command('ps -z', 'usage: ps [-aux] [-p PID]');
  await command('echo $?', '\r\n1\r\n');
  await command('rm /spool/swap-test', prompt);
  await command('rm /spool/swap.c', prompt);
  console.log(`Passed: CF-backed worker wrote ${written[1]} sectors instead of ${written[0]}, kept a changed global, and resumed after text repair.`);
  console.log('Passed: ps selects one PID and shows account names, CPU time, and executable names for swapped workers.');
}

async function checkCatalogTextSwap(serial, diskLayout) {
  const clean = readFileSync(disk);
  const programs = join(scratch, 'catalog-programs');
  const source = join(scratch, 'catalog-swap.c');
  const raw = join(scratch, 'catalog-swap-volume.img');
  const packed = join(scratch, 'catalog-swap.img');
  const compiled = join(programs, 'swap-probe');
  const executable = '/usr/bin/swap-probe';
  const script = Buffer.from('#!/bin/sh\necho sector-spanning interpreter\n');
  const scriptStorage = Buffer.concat([script, Buffer.alloc(2 * sectorBytes, 32)]);
  mkdirSync(programs);
  writeFileSync(join(programs, 'split-script'), scriptStorage);
  const lines = ['static int value=40;',
    'int main(int argc, char **argv){value=value+2; sleep(4);',
    'if(argc==3 && argv[2][72]!=90) return 13;',
    'puts("CF worker resumed"); return value-42'];
  for (let term = 0; term < 1040; term += 24) {
    lines.push('+257'.repeat(Math.min(24, 1040 - term)));
  }
  writeFileSync(source, [...lines, ';}', ''].join('\n'));
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'catalog-swap.c', source]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cc -o /spool/swap-probe /spool/catalog-swap.c', 'cc: wrote /spool/swap-probe');
      await command('echo $?', '\r\n0\r\n');
    });
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'swap-probe', compiled]);
    const program = readFileSync(compiled);
    const nativeStorage = Buffer.concat([program, Buffer.alloc(sectorBytes)]);
    writeFileSync(join(programs, 'split-native'), nativeStorage);
    execFileSync(process.execPath, ['tools/mkbuilddisk.mjs', diskLayout, raw,
      kernel, listing, ...[shell, serverShell].filter(Boolean)], {
      env: { ...process.env, BSD286_PORT_BIN_DIR: programs },
    });
    execFileSync(process.execPath, ['tools/mkcfboot.mjs', packed, mbr, raw]);
    const image = readFileSync(packed);
    const partition = image.readUInt32LE(454);
    const index = (partition + sourceLba + 1) * sectorBytes;
    function packedFile(name) {
      const record = image.indexOf(Buffer.from(`/usr/bin/${name}\0`), index) - 1;
      assert.ok(record >= index && (record - index) % 64 === 0);
      const lba = image.readUInt16LE(record + 62);
      const start = (partition + (lba & 0x7fff)) * sectorBytes
        + ((lba >> 15) << 8) + image[record + 59];
      assert.ok(start >= partition * sectorBytes && start < image.length);
      return { record, start };
    }
    function splitPrefix(name, storage, contents, firstBytes) {
      const { record, start: oldStart } = packedFile(name);
      assert.deepEqual(image.subarray(oldStart, oldStart + storage.length), storage);
      let newStart = (Math.floor(oldStart / sectorBytes) + 1) * sectorBytes - firstBytes;
      if (newStart < oldStart) newStart += sectorBytes;
      assert.ok(newStart + contents.length <= oldStart + storage.length);
      contents.copy(image, newStart);
      image[record + 59] = (sectorBytes - firstBytes) & 255;
      image.writeUInt16LE(contents.length, record + 60);
      image.writeUInt16LE((Math.floor(newStart / sectorBytes) - partition) | 0x8000, record + 62);
    }
    assert.ok(program.readUInt16LE(2) > 3072);
    const { start } = packedFile('swap-probe');
    const damage = start + 6 * sectorBytes + 23;
    splitPrefix('split-script', scriptStorage, script, 5);
    splitPrefix('split-native', nativeStorage, program, 3);
    writeFileSync(disk, image);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('which split-script', '\r\n/usr/bin/split-script\r\n');
      await command('split-script', '\r\nsector-spanning interpreter\r\n');
      await command('file -b /usr/bin/split-native', '\r\n286BSD native i286 executable\r\n');
      await command('write /spool/relay.c int main(void){return execl("' + executable + '","swap-probe",0);}', prompt);
      await command('cc -o /spool/relay /spool/relay.c', 'cc: wrote /spool/relay');
      const wideRelay = [
        'int main(void){char word[74]; int i;',
        'for(i=0;i<72;++i) word[i]=120;',
        'word[72]=90; word[73]=0;',
        'return execl("' + executable + '","swap-probe",word,word,0);}',
      ];
      for (const [index, line] of wideRelay.entries())
        await command((index ? 'append' : 'write') + ' /spool/relay-wide.c ' + line, prompt);
      await command('cc -o /spool/relay-wide /spool/relay-wide.c', 'cc: wrote /spool/relay-wide');
      const count = output => Number(output.match(/sectors written (\d+)/)[1]);
      for (const [path, sectors] of [[executable, 4], ['/spool/relay', 4], ['/spool/relay-wide', 5]]) {
        const before = count(await command('swapctl', 'sectors written '));
        const started = await command(path + ' &', 'started PID ');
        const pid = started.match(/started PID (\d+)/)[1];
        await command('sleep 1', prompt);
        await command('stop ' + pid, prompt);
        const after = count(await command('swapctl out ' + pid, 'sectors written '));
        assert.equal(after - before, sectors);
        await command('jobs', pid + ' ttyv0 W    swap-probe');
        if (path === executable) {
          const fd = openSync(disk, 'r+');
          try {
            assert.equal(writeSync(fd, Buffer.of(image[damage] ^ 1), 0, 1, damage), 1);
            await command('bg ' + pid, 'sh: no such job or no free process slot');
            await command('jobs', pid + ' ttyv0 W    swap-probe');
          } finally {
            assert.equal(writeSync(fd, image, damage, 1, damage), 1);
            closeSync(fd);
          }
        }
        await command('bg ' + pid, prompt);
        await command('wait ' + pid, '\r\nCF worker resumed\r\n');
        await command('echo $?', '\r\n16\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: direct and execl launches restore discarded text and preserve arguments sharing its first sector.');
}

async function checkGlobalState(command) {
  const lines = [
    'static int tally=(2 << 2) - 1, spare;', 'int extra=3 - 5;',
    'int bump(int delta){tally=tally+delta; return tally;}',
    'int shadow(void){int tally=99; tally++; return tally;}',
    'int main(void){int i=0; if(tally!=7 || spare!=0 || extra!=-2) return 1;',
    'if(bump(3)!=10 || shadow()!=100 || tally!=10) return 2;',
    'for(i=0;i<3;tally++) i++; spare=tally; spare--;',
    "switch(tally){case '\\t' + 4: break; default: return 3;}",
    'puts("global and string data"); return spare+100;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + '/spool/globals.c ' + line, prompt);
  }
  await command('cc /spool/globals.c', 'bytes of 80286 code');
  await command('cc -o /spool/global-test /spool/globals.c', 'cc: wrote /spool/global-test');
  for (const program of ['./a.out', '/spool/global-test', '/spool/global-test']) {
    await command(program, '\r\nglobal and string data\r\n');
    await command('echo $?', '\r\n112\r\n');
  }
  await command('write /spool/globals.c int a; int a; int main(void) { return a; }', prompt);
  await command('cc /spool/globals.c', 'cc: source line ');
  await command('echo $?', '\r\n1\r\n');
  await command('write /spool/globals.c int a=1, b=a+1; int main(void) { return b; }', prompt);
  await command('cc /spool/globals.c', 'cc: source line ');
  await command('echo $?', '\r\n1\r\n');
  await command('write /spool/globals.c int main(void) { switch(7) {case 3+4: break; case 7: break;} return 0; }', prompt);
  await command('cc /spool/globals.c', 'cc: source line ');
  await command('echo $?', '\r\n1\r\n');
  await command('rm /spool/globals.c', prompt);
  await command('rm /spool/global-test', prompt);
  console.log('Passed: global initializers and case labels accept constant expressions and reject invalid values.');
  console.log('Passed: native globals initialize per execution, share values with helpers, and honor local shadowing.');
}

async function checkSignedTypes(command) {
  const path = '/spool/signed-types.c';
  await command('write ' + path + ' #include <sys/types.h>', prompt);
  for (const line of [
    '#include <unistd.h>',
    'static ssize_t count;',
    'static signed short twice(register signed value) { return value * 2; }',
    'static pid_t current(pid_t value) { return value; }',
    'signed int main(register signed argc, register char **argv) {',
    'auto signed short words[2]; register signed int *p; char bytes[1]; register pid_t pid; ssize_t n;',
    'if (argc!=2 || strcmp(argv[1],"types")) return 5;',
    'words[1]=-123; p=words; pid=getpid();',
    'if (pid<=0 || current(pid)!=pid || twice(p[1])!=-246) return 1;',
    'if (sizeof(short int)!=2 || sizeof(ssize_t)!=2 || sizeof(pid_t)!=2 || sizeof(signed)!=2) return 2;',
    'n=read(-1,bytes,1); if (n>=0) return 3;',
    'count=write(1,"signed native types",19); if (count!=19) return 4;',
    'return 0; }',
  ]) {
    await command('append ' + path + ' ' + line, prompt);
  }
  await command('cc ' + path, 'bytes of 80286 code');
  await command('./a.out types', '\r\nsigned native types');
  await command('echo $?', '\r\n0\r\n');
  await command('write ' + path + ' main(argc,argv) register signed argc; register char **argv;', prompt);
  await command('append ' + path + ' { register signed n=argc; return n+argv[1][0]; }', prompt);
  await command('cc ' + path, 'bytes of 80286 code');
  await command('./a.out A', prompt);
  await command('echo $?', '\r\n67\r\n');
  await command('write ' + path + ' typedef const short int Word;', prompt);
  for (const line of [
    'static const int base=7;',
    'int classify(char const * const p, const Word n);',
    'const char * same_text(const char *x) {return x;}',
    'int main(int const argc, char * const *argv) {',
    'const Word offset=2; unsigned const char high=255; const unsigned char top=254;',
    'int constant=3; int const data[2]={1,8}; const int * const ref=data;',
    'if (classify(same_text("abc"),offset)!=106) return 11;',
    'if (sizeof(char const * const)!=2 || sizeof(const char)!=1) return 12;',
    'if (sizeof(short const int)!=2 || ref[1]!=8) return 13;',
    'if (high!=255 || top!=254 || constant!=3 || argc!=1) return 14;',
    'puts("qualified native types"); return 0;}',
    'int classify(char const *p, const Word n){return p[n]+base;}',
  ]) {
    await command('append ' + path + ' ' + line, prompt);
  }
  await command('cc ' + path, 'bytes of 80286 code');
  await command('./a.out', '\r\nqualified native types\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command('write ' + path + ' #define BYTE_CODE ((unsigned char)511)', prompt);
  for (const line of [
    '#if (2+1)==3',
    'int v=(unsigned char)-2;',
    '#endif',
    'enum Key { CODE=(unsigned char)258, UNDER=(signed short)-4 };',
    'int pass(int v){return v;}',
    'int main(void){int x=-1; char data[(unsigned char)257];',
    'if ((unsigned char)x++!=255 || x!=0) return 11;',
    'if ((int)(-3+2)!=-1 || (short)pass(10)!=10) return 12;',
    'if ((const unsigned char)0x0108!=8 || sizeof(data)!=1) return 13;',
    'if (BYTE_CODE!=255 || v!=254 || CODE!=2 || UNDER!=-4) return 14;',
    'if ((unsigned char)255+3!=258 || (unsigned char)(255+3)!=2) return 15;',
    'puts("native cast results"); return 0;}',
  ]) {
    await command('append ' + path + ' ' + line, prompt);
  }
  await command('cc ' + path, 'bytes of 80286 code');
  await command('./a.out', '\r\nnative cast results\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command('write ' + path + ' int main(void) {return (int);}', prompt);
  await command('cc ' + path, 'unsupported syntax');
  await command('echo $?', '\r\n1\r\n');
  await command('write ' + path + ' int main(void) { register return 1; }', prompt);
  await command('cc ' + path, 'unsupported syntax');
  await command('echo $?', '\r\n1\r\n');
  await command('rm ' + path, prompt);
  console.log('Passed: signed types and storage hints work with local declarations, ANSI and K&R parameters, and signed system call results.');
  console.log('Passed: const-qualified declarations, typedefs, prototypes, and sizeof compile and run.');
  console.log('Passed: native scalar casts preserve precedence and work in constant expressions.');
}

async function checkLegacyParameters(command) {
  const path = '/spool/legacy-params.c';
  const program = '/spool/legacy-params';
  await command('write ' + path + ' legacy(const char *a, int b, const char *c);', prompt);
  for (const line of [
    'static sum(a,b) int b; {return a+b;}',
    'int step(v,n) int n; signed *v; {return v[n];}',
    'const char *label(s) const char *s; {return s;}',
    'int main(void){int sample[2]={4,8};',
    'if (legacy(label("abc"),1,"ABC")!=164) return 11;',
    'if (sum(4,9)!=13 || step(sample,1)!=8) return 12;',
    'puts("old-style helper parameters"); return 0;}',
    'int legacy(a,b,c)',
    'register const char *a, *c;',
    'signed short b;',
    '{return a[b]+c[b];}',
  ]) {
    await command('append ' + path + ' ' + line, prompt);
  }
  await command('cc -o ' + program + ' ' + path, 'cc: wrote ' + program);
  await command(program, '\r\nold-style helper parameters\r\n');
  await command('echo $?', '\r\n0\r\n');
  for (const invalid of [
    'garbage;',
    'int f(a) int a,a; {return a;}',
    'int f(a) int b; {return a;}',
    'int f(a,a) int a; {return a;}',
  ]) {
    await command('write ' + path + ' ' + invalid + ' int main(void){return 0;}', prompt);
    await command('cc ' + path, 'cc: unsupported syntax or size');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm ' + path + ' ' + program, prompt);
  console.log('Passed: K&R declarations and implicit int returns match ANSI prototypes and reject malformed declarations.');
}

async function checkTypedefs(command) {
  const path = '/spool/type-alias.c';
  await command('write ' + path + ' typedef short int Word;', prompt);
  for (const line of [
    'typedef Word Value;',
    'typedef ssize_t Count;',
    'static Value total;',
    'static Word first(Value *words) { return words[0]; }',
    'int main(void) { Word words[2]; Value *cursor; Count n;',
    'words[0]=-19; cursor=words; total=first(cursor); n=sizeof(Value);',
    'if (total!=-19 || n!=2) return 1; return 72; }',
  ]) {
    await command('append ' + path + ' ' + line, prompt);
  }
  await command('cc ' + path, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n72\r\n');
  for (const source of [
    'int main(void) { Word missing; return 0; }',
    'typedef int main; int main(void) { return 0; }',
    'typedef int Dup; typedef short Dup; int main(void) { return 0; }',
    'typedef int Dup; int Dup; int main(void) { return 0; }',
    'typedef int Dup; int main(void) { int Dup; return 0; }',
  ]) {
    await command('write ' + path + ' ' + source, prompt);
    await command('cc ' + path, 'cc: unsupported syntax or size');
  }
  for (let index = 0; index < 9; index++) {
    await command((index ? 'append ' : 'write ') + path + ' typedef int Type' + index + ';', prompt);
  }
  await command('append ' + path + ' int main(void) { return 0; }', prompt);
  await command('cc ' + path, 'cc: unsupported syntax or size');
  await command('rm ' + path, prompt);
  console.log('Passed: native integer typedefs apply to declarations, pointers, globals and sizeof, with per-file scope and name and table limits.');
}

async function checkEnums(command) {
  const path = '/spool/native-enum.c';
  const program = '/spool/native-enum';
  for (const [index, line] of [
    '#define EXTRA (Count+2)',
    'enum { Start=-3, Next, Count=(Next+5)*2, Last, Max=32767, Reset=0, };',
    'typedef enum { First=Count, Second } Mode;',
    'enum State { State=4, Ready }; typedef enum State StateType;',
    'static enum State stateval=Ready;',
    'static enum State identity(enum State state) {return state;}',
    'static int value=EXTRA;',
    'int main(void){ Mode n=Second; int items[Count]; items[Last-2]=value;',
    'enum State current=identity(stateval); StateType other=State;',
    'if(current!=5 || other!=4 || sizeof(enum State)!=2) return 3;',
    'if (n!=7 || sizeof(Mode)!=2 || items[5]!=8 || Reset!=0 || Max!=32767) return 1;',
    'switch(n){case Count+1: return 79; default: return 2;}}',
  ].entries()) {
    await command((index ? 'append ' : 'write ') + path + ' ' + line, prompt);
  }
  await command(`cc -o ${program} ${path}`, 'cc: wrote ' + program);
  await command(program, prompt);
  await command('echo $?', '\r\n79\r\n');
  for (const declaration of ['enum { E=1, E=2 };', 'enum { E=E };', 'enum { E=32767, More };',
    'enum { E }; int E;', 'enum { E }; typedef int E;', 'enum { E }; int E(void){return 1;}',
    'enum { main };', 'enum State { Value }; enum State { Another };', 'enum Unknown state;']) {
    await command(`write ${path} ${declaration} int main(void){return 0;}`, prompt);
    await command(`cc -o ${program} ${path}`, 'cc: unsupported syntax or size');
  }
  await command(`write ${path} #if Count`, prompt);
  await command(`append ${path} #error enumerator leaked across translation units`, prompt);
  await command(`append ${path} #endif`, prompt);
  await command(`append ${path} int main(void){return 80;}`, prompt);
  await command(`cc ${path}`, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n80\r\n');
  await command(program, prompt);
  await command('echo $?', '\r\n79\r\n');
  await command(`rm ${path} ${program}`, prompt);
  console.log('Passed: C enumerators initialize globals, size arrays and select cases, and enum types work in declarations and calls.');
}

async function checkBuildPaths(command) {
  await command('mkdir "/spool/build work"', prompt);
  await command('write "/spool/build work/config values.h" #define RESULT 61', prompt);
  await command('write "/spool/build work/c source.c" #include "config values.h"', prompt);
  await command('append "/spool/build work/c source.c" int main(void) { return RESULT; }', prompt);
  await command('cc -o "/spool/build work/c output" "/spool/build work/c source.c"',
    'cc: wrote /spool/build work/c output');
  await command('"/spool/build work/c output"', prompt);
  await command('echo $?', '\r\n61\r\n');
  await command('cc -o "/spool/build work/c output" "/spool/build work/c source.c" extra', 'usage: cc');
  await command('"/spool/build work/c output"', prompt);
  await command('echo $?', '\r\n61\r\n');
  await command('CC_EMPTY=', prompt);
  await command('cc -o /spool/build\\ work/other /spool/build work/c source.c $CC_EMPTY',
    'cc: wrote /spool/build work/other');
  await command('unset CC_EMPTY', prompt);
  await command('write "/spool/build work/asm source.s" mov ax, 62', prompt);
  await command('append "/spool/build work/asm source.s" ret', prompt);
  await command('as -o "/spool/build work/asm output" "/spool/build work/asm source.s"',
    'as: wrote /spool/build work/asm output');
  await command('"/spool/build work/asm output"', prompt);
  await command('echo $?', '\r\n62\r\n');
  await command('write "/spool/build work/raw source.s" db "raw output",13,10', prompt);
  await command('as -b -o "/spool/build work/raw output" "/spool/build work/raw source.s"',
    'as: wrote /spool/build work/raw output');
  await command('cat "/spool/build work/raw output"', '\r\nraw output\r\n');
  for (const name of [
    'config values.h', 'c source.c', 'c output', 'other', 'asm source.s', 'asm output', 'raw source.s', 'raw output',
  ]) {
    await command('rm "/spool/build work/' + name + '"', prompt);
  }
  await command('rmdir "/spool/build work"', prompt);
  console.log('Passed: cc and as read quoted sources and headers, write quoted outputs, and preserve them on bad arguments.');
}

async function checkSizeof(command) {
  const source = '/spool/sizeof.c';
  const lines = [
    '#define PARTS (sizeof(void *) * 2)',
    'int global=sizeof("ok");',
    'int main(int argc, char **argv) {',
    'int words[PARTS+1]; char bytes[sizeof(words)-3]; char *p = "abc"; int value=12;',
    'int *q=words;',
    'if (sizeof(int)!=2 || sizeof(char)!=1 || sizeof(void *)!=2 || sizeof(char **)!=2) return 1;',
    'if (sizeof(char const * const **)!=2) return 10;',
    'if (sizeof(words)!=10 || sizeof bytes!=7 || sizeof p!=2 || sizeof global!=2 || global!=3) return 2;',
    'if (sizeof(argc)!=2 || sizeof argv!=2 || sizeof value!=2 || sizeof(42)!=2) return 3;',
    'if (sizeof("a\\nb\\0c")!=6 || sizeof(\'a\')!=2) return 4;',
    'if (sizeof *p++!=1 || p[0]!=\'a\' || sizeof(*q)!=2 || sizeof(*bytes)!=1) return 6;',
    'if (sizeof(words[sizeof(*q)-1])!=2 || sizeof(p[1/0])!=1 || sizeof bytes[9]!=1) return 7;',
    'switch (sizeof words) { case sizeof(int)*5: break; default: return 5; }',
    'return sizeof words + sizeof bytes + value;',
    '}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n29\r\n');
  await command('write ' + source + ' int main(void){return sizeof(void);}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  await command('write ' + source + ' int main(void){int n;return sizeof(*n);}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  await command('write ' + source + ' int main(void){int n;return sizeof(n[0]);}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  await command('write ' + source + ' #if sizeof(int)', prompt);
  await command('append ' + source + ' #endif', prompt);
  await command('append ' + source + ' int main(void){return 0;}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  console.log('Passed: native sizeof folds byte counts and handles unevaluated pointer and array elements.');
  const byteLocals = [
    'int main(void) {',
    'unsigned char b=255, bytes[]={6}; char ch=300; int count=0, value;',
    'if (sizeof(b)!=1 || sizeof ch!=1 || sizeof bytes!=1 || ch!=44) return 1;',
    'if (b++!=255 || b!=0) return 2;',
    'if (--b!=255 || ++b!=0) return 3;',
    'ch-=45; if (ch!=255) return 4;',
    'value=(ch=257); if (value!=1 || ch!=1) return 5;',
    'for (b=254; b!=0; b++) count++;',
    'if (count!=2 || bytes[0]!=6) return 6;',
    'return 76; }',
  ];
  for (const [index, line] of byteLocals.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n76\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: byte locals promote when read and wrap on assignments, increments, and loop updates.');
}

async function checkArrayInitializers(command) {
  const source = '/spool/array-init.c';
  const lines = [
    'int step(int *n) { n[0]=n[0]+1; return n[0]; }',
    'int main(void) {',
    'int counter[1]={5}; int words[5]={step(counter), step(counter), -3,};',
    "unsigned char bytes[4]={'A', 255};",
    'if (counter[0]!=7 || words[0]!=6 || words[1]!=7 || words[2]!=-3) return 1;',
    'if (words[3] || words[4] || bytes[1]!=255 || bytes[2] || bytes[3]) return 2;',
    'return words[1]+bytes[0]; }',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/array-init ' + source, 'cc: wrote /spool/array-init');
  for (const invalid of [
    'int main(void){ int list[1]={1,2}; return 0; }',
    'int main(void){ char list[2]={1,,}; return 0; }',
    'int main(void){ int list[2]={}; return 0; }',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc -o /spool/array-init ' + source, 'unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('/spool/array-init', prompt);
  await command('echo $?', '\r\n72\r\n');
  console.log('Passed: automatic array initializers evaluate in order, zero-fill unused bytes and words, and reject excess or malformed lists.');
  await command('write ' + source + ' int main(void) { unsigned char bytes[6]="B\\0" "\\xff"; char exact[3]="BSD";', prompt);
  await command('append ' + source + ' if (bytes[0]!=66 || bytes[1] || bytes[2]!=255 || bytes[3] || bytes[4] || bytes[5]) return 1;', prompt);
  await command('append ' + source + ' if (exact[0]!=66 || exact[1]!=83 || exact[2]!=68) return 2; return 73; }', prompt);
  await command('cc -o /spool/array-init ' + source, 'cc: wrote /spool/array-init');
  for (const invalid of [
    'int main(void){ char list[2]="BSD"; return 0; }',
    'int main(void){ int list[4]="BSD"; return 0; }',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc -o /spool/array-init ' + source, 'unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('/spool/array-init', prompt);
  await command('echo $?', '\r\n73\r\n');
  console.log('Passed: string array initializers preserve embedded bytes, zero-fill the tail and accept a string without room for its terminator.');
  const macroString = String.raw`#define TEXT "a\000b"`;
  await command('write ' + source + ' ' + macroString, prompt);
  for (const line of [
    'char global[] = TEXT; char padded[6] = TEXT;',
    'int main(void) { char local[] = TEXT; char exact[3] = TEXT;',
    'if (sizeof(TEXT)!=4 || sizeof(global)!=4 || sizeof(local)!=4) return 1;',
    "if (global[0]!='a' || global[1] || global[2]!='b' || global[3]) return 2;",
    "if (local[0]!='a' || local[1] || local[2]!='b' || local[3]) return 3;",
    "if (exact[0]!='a' || exact[1] || exact[2]!='b' || padded[5]) return 4;",
    'return 75; }',
  ]) {
    await command('append ' + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/array-init ' + source, 'cc: wrote /spool/array-init');
  await command('/spool/array-init', prompt);
  await command('echo $?', '\r\n75\r\n');
  for (const invalid of [
    'char bytes[2] = TEXT; int main(void) { return 0; }',
    'int main(void) { char bytes[2] = TEXT; return 0; }',
  ]) {
    await command('write ' + source + ' ' + macroString, prompt);
    await command('append ' + source + ' ' + invalid, prompt);
    await command('cc -o /spool/array-init ' + source, 'unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  console.log('Passed: string macros initialize global and local byte arrays and retain their full size.');
  const mixed = [
    'int main(void) {',
    'int a[2]={3}, value=a[0]+4, *q=a, b[2]={value,8};',
    'unsigned char title[4]="CF", *p=title, tag[2]={88};',
    'q[1]=5;',
    'if (a[0]!=3 || a[1]!=5 || b[0]!=7 || b[1]!=8) return 1;',
    'if (p[1]!=70 || tag[0]!=88 || tag[1] || title[2]) return 2;',
    'return 74; }',
  ];
  for (const [index, line] of mixed.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/array-init ' + source, 'cc: wrote /spool/array-init');
  for (const invalid of [
    'int main(void){ int a[1], a[2]; return 0; }',
    'int main(void){ int a[1], b[1], c[1], d[1], e[1]; return 0; }',
    'int main(void){ char a[1], ; return 0; }',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc -o /spool/array-init ' + source, 'unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('/spool/array-init', prompt);
  await command('echo $?', '\r\n74\r\n');
  console.log('Passed: C declarations combine arrays, pointers, scalar locals and initializers without losing their base type.');
  const inferred = [
    'int bump(int *n, int step) { n[0]=n[0]+step; return n[0]; }',
    'int main(void) {',
    'int n[]={2}, words[]={bump(n,3), 1+(2*3), bump(n,4),};',
    `unsigned char bytes[]="B\\0" "SD", chars[]={',', '}'};`,
    'if (sizeof words!=6 || words[0]!=5 || words[1]!=7 || words[2]!=9) return 1;',
    'if (sizeof bytes!=5 || bytes[1] || bytes[3]!=68 || bytes[4]) return 2;',
    'if (sizeof chars!=2 || chars[0]!=44 || chars[1]!=125 || n[0]!=9) return 3;',
    'return 75; }',
  ];
  for (const [index, line] of inferred.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/array-init ' + source, 'cc: wrote /spool/array-init');
  for (const invalid of [
    'int main(void){int list[];return 0;}',
    'int main(void){int list[]={};return 0;}',
    'int main(void){char list[]={1,,};return 0;}',
    'int main(void){int list[]="bad";return 0;}',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc -o /spool/array-init ' + source, 'unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('/spool/array-init', prompt);
  await command('echo $?', '\r\n75\r\n');
  await command('rm ' + source + ' /spool/array-init', prompt);
  console.log('Passed: automatic array bounds are inferred from string and brace initializers, including calls and quoted delimiters.');
}

async function checkLongIdentifiers(command) {
  const source = '/spool/ident.c';
  const lines = [
    'int counter_prefix0=7, counter_prefix1=11;',
    'int helper_routine0(int incoming_value){',
    'int local_array_001[2]; local_array_001[1]=incoming_value;',
    'return local_array_001[1]+counter_prefix0;}',
    'int helper_routine1(int incoming_value){return incoming_value+counter_prefix1;}',
    'int main(void){int computed_result;',
    'computed_result=helper_routine0(9)+helper_routine1(4); return computed_result;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n31\r\n');
  await command('write ' + source + ' int main(void){int counter_prefix00; return 0;}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  await command('rm ' + source, prompt);
  console.log('Passed: native identifiers keep all 15 characters in functions, globals, arguments, and arrays.');
}

async function checkCompoundAssignments(command) {
  const source = '/spool/compound.c';
  const lines = [
    'int total=5, negative=-13, calls=0;',
    'int adjust(int step){total += step; return 7;}',
    'int slot(void){calls++; return 1;}',
    'int main(void){int x=20, i, words[6]; char bytes[5]; char *p=bytes; int *q=words;',
    'x += adjust(3)+2; x -= 4; x *= 3; x /= 5; x %= 7;',
    'x |= 8; x ^= 3; x &= 6;',
    'for(i=0;i<6;i+=2) total+=i;',
    'negative %= -5;',
    'if(x!=2 || total!=14 || negative!=-3) return 1;',
    'p += adjust(0)-5; *p=67; p -= -2; *p=69;',
    'for(i=0;i<6;q+=2){*q=i; i+=2;} q -= 2;',
    'if(bytes[2]!=67 || bytes[4]!=69 || words[2]!=2 || *q!=4) return 2;',
    'p[-2] |= adjust(0)+25; *p ^= 7; q[-2] += 40; *q &= 5;',
    'if(bytes[2]!=99 || bytes[4]!=66 || words[2]!=42 || *q!=4) return 3;',
    'q[-1]=9; q[-slot()] += adjust(0);',
    'if(calls!=1 || q[-1]!=16) return 4;',
    'q[-slot()] *= 3; q[-1] /= 2; *p %= 16;',
    'if(calls!=2 || q[-1]!=24 || *p!=2) return 5;',
    'return x+total;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n16\r\n');
  await command('write ' + source + ' int main(void){char *p="a"; p *= 2; return 0;}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  await command('echo $?', '\r\n1\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native compound assignments handle scalars, pointer subscripts and dereferences, helper calls, and loop steps.');
}

async function checkAssignmentValues(command) {
  const source = '/spool/values.c';
  const lines = [
    'int global=6;',
    'int main(void){int a=1, b=2, sum=0, ch;',
    'if((a=b=4)!=4 || a!=4 || b!=4) return 1;',
    'if(a++!=4 || a!=5 || global--!=6 || global!=5) return 2;',
    'if(0 && (a=99)) return 3;',
    'if((global=a+b)!=9 || a!=5) return 4;',
    'if((global += a ^= b += 1)!=9 || a!=0 || b!=5) return 6;',
    'if(0 && (global |= 2)) return 7;',
    '{char byte=250; if((byte += 8)!=2 || byte!=2) return 8;}',
    "while((ch=getchar())!=EOF){if(ch!='\\n' && ch!='\\r') sum+=ch;}",
    'if(sum!=131) return 5;',
    'return global+sum;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('echo AB | ./a.out', prompt);
  await command('echo $?', '\r\n140\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native plain and compound assignment expressions preserve side effects and evaluation order.');
}

async function checkNativePrintf(command) {
  const source = '/spool/format.c';
  const lines = [
    'int trace(int n){puts("before"); return n;}',
    'int main(void){',
    'printf("values %d %u %s %c %%\\n",trace(-32768),0xffff,"text",\'!\');',
    'printf("zero=%d\\n",0);',
    'return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\nbefore\r\nvalues -32768 65535 text ! %\r\nzero=0\r\n');
  await command('write ' + source + ' int main(void){printf("%q",1); return 0;}', prompt);
  await command('cc ' + source, 'unsupported syntax');
  await command('rm ' + source, prompt);
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  const original = '/usr/src/freebsd-2.2.8/usr.bin/file2c/file2c.c';
  await command('cc -o /spool/origfile2c ' + original, 'cc: wrote /spool/origfile2c');
  await command('echo -n ABC | /spool/origfile2c begin end', '\r\nbegin\r\n65,66,67\r\nend\r\n');
  await command('rm /spool/origfile2c', prompt);
  console.log('Passed: native printf evaluates arguments first and the original FreeBSD 2.2.8 file2c builds and runs.');
}

async function checkHistoricalStrcmp(command) {
  const original = '/usr/src/freebsd-2.2.8/lib/libc/string/strcmp.c';
  const driver = '/spool/strcmp-main.c';
  const source = '/spool/strcmp-test.c';
  const binary = '/spool/bsd-strcmp';
  const lines = [
    'static int mark;',
    'int putchar(int n){mark=n+1;return n;}',
    'char *getenv(const char *key){return "local";}',
    'int puts(const char *);',
    'int main(void){',
    'int words[4]={0x1234,0x5678,0x4321,0x3456};',
    'const unsigned char *v=(const unsigned char *)(words+1);',
    'int *w=(int *)(v+2); char *z=(char *)0;',
    'char *p=getenv("HOME"); putchar(4);',
    'if (*p!=108 || mark!=5 || *v!=0x78 || *w!=0x4321 || z) return 17;',
    'if (*(const unsigned char *)(v-1)!=0x12) return 18;',
    'if (strcmp("abcd","abx")!=-21 || strcmp("ab","ab")) return 20;',
    'if (strcmp("\\377A","\\200A")!=127 || strcmp("a","z")!=-25) return 21;',
    'puts("stock BSD strcmp ran"); return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + driver + ' ' + line, prompt);
  }
  await command('cat ' + original + ' ' + driver + ' > ' + source, prompt);
  await command('cc -o ' + binary + ' ' + source, 'cc: wrote ' + binary);
  await command(binary, '\r\nstock BSD strcmp ran\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command('rm ' + driver + ' ' + source + ' ' + binary, prompt);
  console.log('Passed: the original FreeBSD 2.2.8 strcmp builds and runs with pointer casts and local definitions.');
}

async function checkNpx(command) {
  const lines = [
    'int main(void){int sample[4]={3,32760,32761,-1};',
    'if (atinfo(-2,sample,2)!=1 || atinfo(-2,sample+1,2)!=180) return 1;',
    'if (atinfo(-2,sample+2,2)!=181 || atinfo(-2,sample+3,2)!=-1) return 2;',
    'if (atinfo(-2,0,2)!=-1 || atinfo(-2,sample,1)!=-1) return 3;',
    'return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + '/spool/npx-api.c ' + line, prompt);
  }
  await command('cc -o /spool/npx-api /spool/npx-api.c', 'cc: wrote /spool/npx-api');
  await command('/spool/npx-api', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('write /spool/x87.s db 0xdb, 0xe3', prompt);
  await command('append /spool/x87.s ret', prompt);
  await command('as -o /spool/x87 /spool/x87.s', 'as: wrote /spool/x87');
  await command('/spool/x87', prompt);
  await command('echo $?', '\r\n126\r\n');
  await command('/spool/npx-api', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm /spool/npx-api.c /spool/npx-api /spool/x87.s /spool/x87', prompt);
  console.log('Passed: x87 square roots round down, validate their operand buffer, and survive a user x87 trap.');
}

async function checkMakeParents(command) {
  await command('mkdir -p /spool/install/lib /spool/install/man "/spool/install/share/doc set"', prompt);
  await command('mkdir -p /spool/install/lib /tmp/install/child', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('ls -1 /spool/install/share', '\r\ndoc set\r\n');
  await command('mkdir "/spool/install/share/other set"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cd "/spool/install/share/other set"', prompt);
  await command('pwd', '\r\n/spool/install/share/other set\r\n');
  await command('cd ../doc\\ set', prompt);
  await command('pwd', '\r\n/spool/install/share/doc set\r\n');
  await command('cd "/root" extra', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('pwd', '\r\n/spool/install/share/doc set\r\n');
  await command('cd /root', prompt);
  await command('write /spool/install/man/file keep this file', prompt);
  await command('mkdir -p /spool/install/man/file/x /spool/install/bin', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('cat /spool/install/man/file', '\r\nkeep this file\r\n');
  await command('test -d /spool/install/bin && echo built-other-operand', '\r\nbuilt-other-operand\r\n');
  for (const path of ['lib', 'bin', 'share/doc set', 'share/other set', 'share', 'man']) {
    if (path === 'man') await command('rm /spool/install/man/file', prompt);
    await command('rmdir /spool/install/' + path, prompt);
  }
  await command('rmdir /spool/install ; rmdir /tmp/install/child ; rmdir /tmp/install', prompt);
  console.log('Passed: mkdir -p creates nested CF and RAM paths, accepts existing directories, and preserves files.');
  console.log('Passed: mkdir and cd accept quoted paths, and cd keeps its directory after a malformed operand.');
}

async function checkShellEval(command) {
  await command(`eval 'NAME="from eval"'`, prompt);
  await command('echo "$NAME"', '\r\nfrom eval\r\n');
  await command(`eval echo '"$NAME"'`, '\r\nfrom eval\r\n');
  await command("eval 'echo first ; echo second | cat' ; echo outer", '\r\nfirst\r\nsecond\r\nouter\r\n');
  await command("eval 'echo saved > /spool/eval-out'", prompt);
  await command('cat /spool/eval-out', '\r\nsaved\r\n');
  await command("eval 'cat < /spool/eval-out | rev'", '\r\ndevas\r\n');
  await command('write /spool/eval.c int main(void){return puts("built during eval")<0;}', prompt);
  await command("eval 'cc /spool/eval.c && ./a.out'", '\r\nbuilt during eval\r\n');
  await command('eval false', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command(`eval 'eval "NAME=nested ; echo inner" ; echo "$NAME"'`, '\r\ninner\r\nnested\r\n');
  await command("eval 'eval false || echo recovered; echo outer'", '\r\nrecovered\r\nouter\r\n');
  await command("eval 'eval false'; echo $?", '\r\n1\r\n');
  await command(`eval 'eval "echo $(echo substitution)"; echo after'`, '\r\nsubstitution\r\nafter\r\n');
  await command(`EVAL_RECURSE='eval "$EVAL_RECURSE"'`, prompt);
  await command('eval "$EVAL_RECURSE"', 'eval: nesting too deep');
  await command('echo $?', '\r\n2\r\n');
  await command('unset EVAL_RECURSE', prompt);
  await command(`eval 'NAME="from eval"'`, prompt);
  await command('eval echo bad | cat', 'eval: place pipelines and redirections inside one evaluation');
  await command('echo pipe | (eval "sed s/pipe/saved/")> /spool/eval-out', prompt);
  await command('cat /spool/eval-out', '\r\nsaved\r\n');
  await command('(echo first; echo second) | (sed s/first/changed/)', '\r\nchanged\r\nsecond\r\n');
  await command('echo pipe | (NAME=private)', prompt);
  await command('echo "$NAME"', '\r\nfrom eval\r\n');
  const plain = await command('cksum /usr/share/man/whatis', prompt);
  const sum = plain.match(/\r\n(\d+ \d+) /)[1];
  await command('cat /usr/share/man/whatis | (eval "cksum")', '\r\n' + sum + '\r\n');
  await command('echo pipe | (cat', 'sh:');
  await command('echo $?', '\r\n2\r\n');
  await command('echo first | (read X; echo "$X"; echo second | cat)', '\r\nfirst\r\nsecond\r\n');
  await command('echo outer | (exec 3< /spool/eval-out; read -u 3 A; read B; exec 3<&-; echo "$A:$B")',
    '\r\nsaved:outer\r\n');
  await command('write /spool/eval.c int main(void){char b[7];int n=read(0,b,7);return n!=7||read(10,b,1)!=-1||write(1,b,n)!=n;}',
    prompt);
  await command('cc /spool/eval.c', 'bytes of 80286 code');
  await command('echo worker | (./a.out) >> /spool/eval-out', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cat /spool/eval-out', '\r\nsaved\r\nworker\r\n');
  await command('write /spool/eval.sh eval false || echo recovered', prompt);
  await command("append /spool/eval.sh eval 'true && echo continued'", prompt);
  await command('sh -e /spool/eval.sh', '\r\nrecovered\r\ncontinued\r\n');
  await command('unset NAME', prompt);
  await command('rm /spool/eval-out /spool/eval.c /spool/eval.sh', prompt);
  console.log('Passed: nested eval preserves command lists, variables and exit status, and reports a bounded nesting error.');
}

async function checkPreviousDirectory(command) {
  await command('cd -', 'cd: OLDPWD is unset');
  await command('echo $?', '\r\n1\r\n');
  await command('cd /spool', prompt);
  await command('echo "$PWD:$OLDPWD"', '\r\n/spool:/root\r\n');
  await command('cd /etc/passwd', 'Not a directory');
  await command('make -C /tmp -f /spool/no-manifest', prompt);
  await command('echo "$PWD:$OLDPWD"', '\r\n/spool:/root\r\n');
  await command('cd -', '\r\n/root\r\n');
  await command('env', '\r\nPWD=/root\r\nOLDPWD=/spool\r\n');
  await command('cd -', '\r\n/spool\r\n');
  await command('cd', prompt);
  await command('echo "$PWD:$OLDPWD"', '\r\n/root:/spool\r\n');
  await command('mkdir /spool/-P', prompt);
  await command('cd -LP /spool', prompt);
  await command('pwd -P', '\r\n/spool\r\n');
  await command('cd -- -P', prompt);
  await command('pwd -L --', '\r\n/spool/-P\r\n');
  await command('pwd unwanted', 'usage: pwd');
  await command('echo $?', '\r\n2\r\n');
  await command('cd -P -', '\r\n/spool\r\n');
  await command('rmdir /spool/-P', prompt);
  await command('cd', prompt);
  console.log('Passed: cd and pwd accept directory mode flags, preserve OLDPWD on failure, and handle a dash-prefixed directory.');
}

async function checkPagerStart(serial) {
  const longLine = 'wide line ' + 'x'.repeat(2000);
  const longPath = join(scratch, 'numbered input');
  writeFileSync(longPath, 'first marker\r\n' + longLine + '\r\nlast marker');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'numbered input', longPath]);
  const casePath = join(scratch, 'pager-case');
  const page = Array.from({ length: 28 }, (_, i) => 'leading row ' + i);
  const prefix = page.join('\r\n') + '\r\n';
  const padding = '.'.repeat(sectorBytes - 6 - prefix.length);
  writeFileSync(casePath, prefix + padding + '\r\nMarkerAlpha first\r\nmarkeralpha second\r\n' + '.'.repeat(1200));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'pager-case', casePath]);
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    const path = '"/spool/pager words"';
    await command('write ' + path + ' first marker', prompt);
    await command('append ' + path + ' second marker', prompt);
    await command('append ' + path + ' third marker', prompt);
    const more = await command('more +2 ' + path, '\r\nsecond marker\r\nthird marker\r\n');
    assert.doesNotMatch(more, /\r\nfirst marker\r\n/);
    const less = await command('less +3 ' + path, '(END)', false);
    assert.match(less, /\r\nthird marker\r\n/);
    assert.doesNotMatch(less, /\r\n(?:first|second) marker\r\n/);
    guest.stdin.write('g');
    await expect('\x1b[Jfirst marker\r\n', false);
    guest.stdin.write('q');
    await expect(prompt);
    await command('less +0 ' + path, 'usage: more [+LINE]');
    const numbered = await command('less +2 -N ' + path, '(END)', false);
    assert.match(numbered, /\r\n {6}2 second marker\r\n {6}3 third marker\r\n/);
    guest.stdin.write('g');
    await expect('      1 first marker\r\n', false);
    guest.stdin.write('q');
    await expect(prompt);
    await command('less -N ' + path + ' | head -n 1', '\r\nfirst marker\r\n');
    const streamed = await command('less -N +2 "/spool/numbered input"', '(END)', false);
    assert.ok(streamed.includes('\r\n      2 ' + longLine + '\r\n      3 last marker'), streamed);
    guest.stdin.write('q');
    await expect(prompt);
    await command('less -i /spool/pager-case', 'leading row 22', false);
    guest.stdin.write('/markeralpha\r');
    await expect('\x1b[JMarkerAlpha first\r\n', false);
    guest.stdin.write('n');
    await expect('\x1b[Jmarkeralpha second\r\n', false);
    guest.stdin.write('q');
    await expect(prompt);
    await command('less -i /spool/pager-case', 'leading row 22', false);
    guest.stdin.write('/MARKERALPHA\r');
    await expect('Pattern not found', false);
    guest.stdin.write('q');
    await expect(prompt);
    await command('less -I /spool/pager-case', 'leading row 22', false);
    guest.stdin.write('/MARKERALPHA\r');
    await expect('\x1b[JMarkerAlpha first\r\n', false);
    guest.stdin.write('q');
    await expect(prompt);
    await command('rm /spool/pager-case', prompt);
    await command('rm "/spool/numbered input"', prompt);
    await command('rm ' + path, prompt);
  });
  console.log('Passed: more and less start at a selected CF line, and less numbers lines and matches the requested case.');
}

async function checkCommandLists(command) {
  const list = await command('echo first ; false && echo skipped || echo second ; true || echo skipped',
    '\r\nfirst\r\nsecond\r\n');
  assert.doesNotMatch(list, /\r\nskipped\r\n/);
  const adjacent = await command('echo first;false&&echo skipped||echo second;true||echo skipped',
    '\r\nfirst\r\nsecond\r\n');
  assert.doesNotMatch(adjacent, /\r\nskipped\r\n/);
  await command('echo "one;two&&three||four";echo end', '\r\none;two&&three||four\r\nend\r\n');
  await command('echo one\\;two;echo end', '\r\none;two\r\nend\r\n');
  await command('echo ${OUTER:-${INNER:-left;right}};echo end', '\r\nleft;right\r\nend\r\n');
  await command('touch /spool/list-bad&&;echo skipped', 'sh: missing command in a list');
  await command('false ; echo status=$?', '\r\nstatus=1\r\n');
  await command('echo alpha | grep alpha && echo pipe-ok', '\r\nalpha\r\npipe-ok\r\n');
  await command('echo alpha|grep alpha|wc -w', '\r\n1\r\n');
  await command('echo "literal|pipe" escaped\\|pipe ${MISSING:-parameter|pipe}',
    '\r\nliteral|pipe escaped|pipe parameter|pipe\r\n');
  await command('echo ignored|', 'up to eight pipeline commands');
  await command('echo $?', '\r\n2\r\n');
  await command('>/spool/redirect-only', prompt);
  await command('wc -c /spool/redirect-only', '\r\n0 /spool/redirect-only\r\n');
  await command('echo redirected >/spool/redirect-only', prompt);
  await command('>>/spool/redirect-only', prompt);
  await command('cat </spool/redirect-only', '\r\nredirected\r\n');
  await command('> /spool/redirect-only', prompt);
  await command('wc -c /spool/redirect-only', '\r\n0 /spool/redirect-only\r\n');
  await command('rm /spool/redirect-only', prompt);
  await command('REDIR="/spool/redirect name"', prompt);
  await command('echo expanded >"$REDIR"', prompt);
  await command('cat <"$REDIR" | head -n 1', '\r\nexpanded\r\n');
  await command("echo literal >'/spool/$REDIR'", prompt);
  await command("cat '/spool/$REDIR'", '\r\nliteral\r\n');
  await command("rm \"$REDIR\" '/spool/$REDIR'", prompt);
  await command('REDIR=', prompt);
  await command('echo invalid >"$REDIR"', 'sh: invalid or ambiguous redirect');
  await command('echo $?', '\r\n2\r\n');
  await command('unset REDIR', prompt);
  await command('echo "one ; two && three || four" ;', '\r\none ; two && three || four\r\n');
  await command('touch /spool/list-bad && ; echo skipped', 'sh: missing command in a list');
  await command('echo $?', '\r\n2\r\n');
  await command('test -e /spool/list-bad', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('write /spool/list.sh false || echo from-script', prompt);
  await command('append /spool/list.sh exit 4 ; echo skipped', prompt);
  const script = await command('sh /spool/list.sh', '\r\nfrom-script\r\n');
  assert.doesNotMatch(script, /\r\nskipped\r\n/);
  await command('echo $?', '\r\n4\r\n');
  await command('rm /spool/list.sh', prompt);
  await command('echo piped | sh -c \'cat; echo tail\'', '\r\npiped\r\ntail\r\n');
  await command('echo redirected > /spool/list-in', prompt);
  await command("sh -c 'cat; echo tail' < /spool/list-in > /spool/list-out", prompt);
  await command('cat /spool/list-out', '\r\nredirected\r\ntail\r\n');
  await command("sh -c 'cat | wc -l' < /spool/list-in > /spool/list-out", prompt);
  await command('cat /spool/list-out', '\r\n1\r\n');
  await command("echo piped | sh -c 'cat | wc -l'", '\r\n1\r\n');
  await command('append /spool/list-in second', prompt);
  await command("sh -c 'read first; echo $first; cat' < /spool/list-in", '\r\nredirected\r\nsecond\r\n');
  await command("sh -ec 'false || echo recovered; false; echo skipped' > /spool/list-out", prompt);
  await command('echo $?', '\r\n1\r\n');
  const redirected = await command('cat /spool/list-out', '\r\nrecovered\r\n');
  assert.doesNotMatch(redirected, /\r\nskipped\r\n/);
  await command('rm /spool/list-in /spool/list-out', prompt);
  console.log('Passed: shell command lists validate first, preserve quoted and literal text, and respect status and exit.');
  await command('ARCH=$(uname -m)', prompt);
  await command('echo scratch | wc -c', '\r\n8\r\n');
  await command('LABEL="$(echo \'hello, 286\')"', prompt);
  await command('PIPED="$(echo ./configure|sed \'s%/[^/][^/]*$%%\')"', prompt);
  await command('echo "$PIPED"', '\r\n.\r\n');
  await command('echo after | wc -c', '\r\n6\r\n');
  await command('PROGRAM=$(which uname)', prompt);
  await command('echo "$ARCH $LABEL $PROGRAM"', '\r\ni286 hello, 286 /bin/uname\r\n');
  await command('LOOKUP=$(command -v "$PROGRAM")', prompt);
  await command('echo "$LOOKUP"', '\r\n/bin/uname\r\n');
  await command('command -v jobs', '\r\njobs\r\n');
  await command('command -v no-such-command', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('command command -- echo "$ARCH $LABEL"', '\r\ni286 hello, 286\r\n');
  await command("command echo 'literal $ARCH' | grep literal", '\r\nliteral $ARCH\r\n');
  await command('command grep -E ^telnet < /etc/services', '\r\ntelnet');
  await command('command false', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('command no-such-command', 'sh: command not found');
  await command('echo $?', '\r\n127\r\n');
  await command('ARCH=$(command cd /tmp)', prompt);
  await command('echo $?', '\r\n2\r\n');
  await command('pwd', '\r\n/root\r\n');
  await command('command', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cc -o /tmp/capture-test /root/hello.c', 'cc: wrote /tmp/capture-test');
  await command('command /tmp/capture-test', '\r\nHello from the 80286.\r\n');
  await command("echo 'MESSAGE=$(/tmp/capture-test)' > /spool/capture.sh", prompt);
  await command("echo 'echo \"$MESSAGE\"' >> /spool/capture.sh", prompt);
  await command('sh /spool/capture.sh', '\r\nHello from the 80286.\r\n');
  await command('rm /spool/capture.sh', prompt);
  await command('rm /tmp/capture-test', prompt);
  await command('FALSE_RESULT=$(echo discarded | false)', prompt);
  await command('echo "$? [${FALSE_RESULT}]"', '\r\n1 []\r\n');
  await command('DEBUG="$(echo diagnostic 1>& 2)"', '\r\ndiagnostic\r\n');
  await command('echo "$? [$DEBUG]"', '\r\n0 []\r\n');
  await command('DEBUG=$(false >&2)', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n1 []\r\n');
  await command('DEBUG=$(echo "quoted >&2")', prompt);
  await command('echo "$DEBUG"', '\r\nquoted >&2\r\n');
  await command('write /spool/substderr.c int main(void){write(1,"out",3);write(2,"err",3);return 7;}', prompt);
  await command('cc -o /spool/substderr /spool/substderr.c', 'cc: wrote /spool/substderr');
  await command('DEBUG=$(/spool/substderr 2>&1)', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n7 [outerr]\r\n');
  await command('DEBUG="`/spool/substderr 2>& 1`"', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n7 [outerr]\r\n');
  await command(`sh -c 'case "$(/spool/substderr 2>&1)" in outerr) echo matched;; esac'`, '\r\nmatched\r\n');
  await command('DEBUG=`(/spool/substderr | tr a-z A-Z) 2>&1`', prompt);
  await command('echo "$DEBUG:$?"', '\r\nerrOUT:0\r\n');
  await command('DEBUG=`(hostname || uname -n) 2>/dev/null | sed 1q`', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n0 [at286]\r\n');
  await command('DEBUG=$( (/spool/substderr) 2>/dev/null | cat)', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n0 [out]\r\n');
  await command('DEBUG=$( (/spool/substderr) 2>&1 | cat)', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n0 [outerr]\r\n');
  await command('DEBUG=$( (echo discarded) | false)', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n1 []\r\n');
  await command('exec 3>/spool/sub-output', prompt);
  await command('{ /spool/substderr 2>&1; } >&3', prompt);
  await command('echo $?', '\r\n7\r\n');
  await command('exec 3>&-', prompt);
  const mergedOutput = await command('uuencode /spool/sub-output SUBOUT', '\r\nend\r\n');
  assert.deepEqual(decodeUu(mergedOutput, 'SUBOUT'), Buffer.from('outerr'));
  await command('rm /spool/sub-output', prompt);
  await command('rm /spool/substderr /spool/substderr.c', prompt);
  await command("echo '#!/bin/sh' > /spool/subscript", prompt);
  await command("echo 'echo -n script' >> /spool/subscript", prompt);
  await command("echo 'echo -n diagnostic >&2' >> /spool/subscript", prompt);
  await command("echo 'exit 7' >> /spool/subscript", prompt);
  await command('chmod +x /spool/subscript', prompt);
  await command('DEBUG=$(/spool/subscript 2>&1)', prompt);
  await command('echo "$? [$DEBUG]"', '\r\n7 [scriptdiagnostic]\r\n');
  await command('rm /spool/subscript', prompt);
  await command('SUBST_LOCAL=286 ; export SUBST_PUBLIC=BSD', prompt);
  await command("DEBUG=$(set | grep '^SUBST_LOCAL=')", prompt);
  await command('echo "$? [$DEBUG]"', "\r\n0 [SUBST_LOCAL='286']\r\n");
  await command("DEBUG=$(export | grep '^SUBST_PUBLIC=')", prompt);
  await command('echo "$? [$DEBUG]"', '\r\n0 [SUBST_PUBLIC=BSD]\r\n');
  await command('DEBUG=$(set -- invalid)', 'invalid command substitution');
  await command('echo $?', '\r\n2\r\n');
  await command('DEBUG=$(export SUBST_PUBLIC=invalid)', 'invalid command substitution');
  await command('echo "$? [$SUBST_PUBLIC]"', '\r\n2 [BSD]\r\n');
  await command('unset SUBST_LOCAL ; unset SUBST_PUBLIC', prompt);
  await command('DEBUG=$(echo fail > /spool/subst-bad)', 'invalid command substitution');
  await command('test ! -e /spool/subst-bad && echo untouched', '\r\nuntouched\r\n');
  await command('unset DEBUG', prompt);
  await command('REVERSED=$(echo i286 | rev)', prompt);
  await command('echo "$REVERSED"', '\r\n682i\r\n');
  await command('true&&REVERSED=$(echo alpha | rev)&&echo "$REVERSED"', '\r\nahpla\r\n');
  await command('false && REVERSED=$(echo skipped) ; echo "$REVERSED"', '\r\nahpla\r\n');
  await command("sh -ec 'REVERSED=$(echo ignored | false) || echo recovered'", '\r\nrecovered\r\n');
  await command('touch /spool/bad-list-subst ; REVERSED=$(echo bad ; true)', 'invalid command substitution');
  await command('test -e /spool/bad-list-subst', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('ARCH=$(echo skipped ; echo again)', 'invalid command substitution');
  await command('ARCH=$(cd /tmp)', prompt);
  await command('echo $?', '\r\n2\r\n');
  await command('pwd', '\r\n/root\r\n');
  await command('ARCH=$(echo ignored |)', 'up to eight pipeline commands');
  await command('echo $?', '\r\n2\r\n');
  await command('ARCH=$(unset ARCH | touch /spool/bad-subst)', 'invalid command substitution');
  await command('test -e /spool/bad-subst', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('write /spool/subst-lines one', prompt);
  await command('append /spool/subst-lines two', prompt);
  await command('ARCH=$(cat /spool/subst-lines)', prompt);
  await command('echo "$? [$ARCH]"', '\r\n0 [one\r\ntwo]\r\n');
  await command('rm /spool/subst-lines', prompt);
  await command('unset ARCH ; unset LABEL ; unset PROGRAM ; unset MESSAGE ; unset FALSE_RESULT', prompt);
  await command('unset LOOKUP REVERSED', prompt);
  console.log('Passed: assignment substitution captures multiline pipeline output and preserves the command status.');
  await command('ARCH=`uname -m`', prompt);
  await command('WORDS="`echo \'quoted ; words\'`"', prompt);
  await command('TICK=`echo left\\`right`', prompt);
  await command('echo "$ARCH $WORDS $TICK"', '\r\ni286 quoted ; words left`right\r\n');
  await command('RESULT=`false`', prompt);
  await command('echo "$? [$RESULT]"', '\r\n1 []\r\n');
  await command('RESULT=`echo backtick | rev`', prompt);
  await command('echo "$RESULT"', '\r\nkcitkcab\r\n');
  await command('RESULT=`echo backtick >&2`', '\r\nbacktick\r\n');
  await command('echo "$? [$RESULT]"', '\r\n0 []\r\n');
  await command('ARCH=`touch /spool/bad-tick ; true`', 'invalid command substitution');
  await command('ARCH=`touch /spool/bad-tick', 'invalid command substitution');
  await command('test -e /spool/bad-tick', prompt);
  await command('echo "$? $ARCH"', '\r\n1 i286\r\n');
  await command("echo 'HOST=`uname -m`' > /spool/backtick.sh", prompt);
  await command("echo 'echo \"host=$HOST\"' >> /spool/backtick.sh", prompt);
  await command('sh /spool/backtick.sh', '\r\nhost=i286\r\n');
  await command('rm /spool/backtick.sh', prompt);
  await command('unset ARCH ; unset WORDS ; unset TICK ; unset RESULT ; unset HOST', prompt);
  console.log('Passed: legacy backtick assignments capture commands in scripts and preserve quoting and status.');
}

async function checkQuotedArguments(command) {
  await command('"echo" quoted builtin', '\r\nquoted builtin\r\n');
  await command('"/bin/echo" first stage | "cat"', '\r\nfirst stage\r\n');
  await command('QUOTED_COMMAND=echo; "$QUOTED_COMMAND" expanded; echo next', '\r\nexpanded\r\nnext\r\n');
  await command('unset QUOTED_COMMAND', prompt);
  const lines = [
    'int main(int argc, char **argv) {',
    'if (argc == 16) {',
    'if (strcmp(argv[8],"") || strcmp(argv[15],"last")) return 4;',
    'puts("full argument vector"); return 0; }',
    'if (argc!=5 || strcmp(argv[1],"alpha beta") || strcmp(argv[2],"")) return 2;',
    'if (strcmp(argv[3],"x | y > z") || strcmp(argv[4],"one two")) return 3;',
    'puts("quoted arguments"); return 0; }',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append' : 'write') + ' /root/argv.c ' + line, prompt);
  }
  await command('cc /root/argv.c', 'bytes of 80286 code');
  await command(`./a.out 'alpha beta' '' "x | y > z" one\\ two > '/spool/quoted output'`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`cat < '/spool/quoted output'`, '\r\nquoted arguments\r\n');
  await command(`cat < '/spool/quoted output' | grep arguments`, '\r\nquoted arguments\r\n');
  await command(`cp '/spool/quoted output' "/spool/copy 'bytes'"`, prompt);
  await command(`cat < "/spool/copy 'bytes'"`, '\r\nquoted arguments\r\n');
  await command(`mv "/spool/copy 'bytes'" /spool/moved\\ bytes`, prompt);
  await command(`test ! -e "/spool/copy 'bytes'"`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`cat < '/spool/moved bytes'`, '\r\nquoted arguments\r\n');
  await command(`cp '/spool/moved bytes' "/spool/extra operand" extra`, 'target must be a directory');
  await command(`test ! -e '/spool/extra operand'`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`rm '/spool/moved bytes'`, prompt);
  await command('cc -o /spool/argv-run /root/argv.c', 'cc: wrote /spool/argv-run');
  await command('QUOTED_TEST_PATH=$PATH; export PATH=/spool:$PATH', prompt);
  await command(`"argv-run" 'alpha beta' '' 'x | y > z' 'one two'`, '\r\nquoted arguments\r\n');
  await command('export PATH=$QUOTED_TEST_PATH; unset QUOTED_TEST_PATH', prompt);
  await command('mv /spool/argv-run "/spool/argv with spaces"', prompt);
  await command(`"/spool/argv with spaces" 'alpha beta' "" 'x | y > z' 'one two'`, '\r\nquoted arguments\r\n');
  await command(`../spool/"argv with spaces" 'alpha beta' '' 'x | y > z' 'one two'`, '\r\nquoted arguments\r\n');
  await command('rm /spool/argv with spaces', prompt);
  await command('./a.out "unfinished', 'sh: malformed or oversized native arguments');
  const arguments16 = '1 2 3 4 5 6 7 "" 9 10 11 12 13 14 last';
  await command('./a.out ' + arguments16, '\r\nfull argument vector\r\n');
  await command('./a.out ' + arguments16 + ' excess', 'sh: malformed or oversized native arguments');
  await command("echo don't | grep don", "\r\ndon't\r\n");
  await command('rm /spool/quoted output', prompt);
  await command('rm /root/argv.c', prompt);
  console.log('Passed: quoted command words, native arguments and escapes, and quoted pipeline redirection.');
}

async function checkRecursiveCopy(command) {
  await command('mkdir -p "/spool/cp-tree/inner lab/empty" /spool/cp-parent', prompt);
  await command('write "/spool/cp-tree/inner lab/source" subtree', prompt);
  await command('write /spool/cp-tree/leaf top', prompt);
  await command('exec 3>/spool/cp-descriptor', prompt);
  await command('cp -Rf /spool/cp-tree /spool/cp-copy', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cat "/spool/cp-copy/inner lab/source"', '\r\nsubtree\r\n');
  const checksum = await command('cksum /spool/cp-copy/inner lab/source', prompt);
  assert.match(checksum, /\r\n\d+ \d+ \/spool\/cp-copy\/inner lab\/source\r\n/);
  const quoted = await command('cksum "/spool/cp-copy/inner lab/source"', prompt);
  assert.equal(quoted.split('\r\n')[1], checksum.split('\r\n')[1]);
  const leafSum = await command('cksum /spool/cp-copy/leaf', prompt);
  const both = await command('cksum "/spool/cp-copy/inner lab/source" /spool/cp-copy/leaf', prompt);
  assert.deepEqual(both.split('\r\n').slice(1, 3), [quoted.split('\r\n')[1], leafSum.split('\r\n')[1]]);
  await command('cksum /spool/missing-sum /spool/cp-copy/leaf', leafSum.split('\r\n')[1]);
  await command('echo $?', '\r\n1\r\n');
  await command('test -d "/spool/cp-copy/inner lab/empty"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cp -R /spool/cp-tree /spool/cp-copy /spool/cp-parent', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cat /spool/cp-parent/cp-tree/leaf', '\r\ntop\r\n');
  await command('write /spool/cp-parent/cp-tree/leaf keep', prompt);
  await command('touch /spool/cp-tree/empty-file', prompt);
  await command('cp -Rn /spool/cp-tree /spool/cp-parent', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cat /spool/cp-parent/cp-tree/leaf', '\r\nkeep\r\n');
  await command('test -f /spool/cp-parent/cp-tree/empty-file && echo empty-copied', '\r\nempty-copied\r\n');
  await command('cp -n /spool/cp-missing /spool/cp-parent/cp-tree/leaf', 'No such file');
  await command('echo $?', '\r\n1\r\n');
  await command('cp -nf /spool/cp-tree/leaf /spool/cp-parent/cp-tree/leaf', prompt);
  await command('cat /spool/cp-parent/cp-tree/leaf', '\r\ntop\r\n');
  await command('cp -R /spool/cp-tree "/spool/cp-tree/inner lab/cycle"', 'destination is within');
  await command('echo $?', '\r\n1\r\n');
  await command('test ! -e "/spool/cp-tree/inner lab/cycle"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cp /spool/not-present "/spool/cp-tree/inner lab/source" /spool/cp-parent', 'No such file');
  await command('echo $?', '\r\n1\r\n');
  await command('cat /spool/cp-parent/source', '\r\nsubtree\r\n');
  await command('mv -fn "/spool/cp-tree/inner lab/source" /spool/cp-parent', prompt);
  await command('test -f "/spool/cp-tree/inner lab/source" && echo source-kept', '\r\nsource-kept\r\n');
  await command('mv -n /spool/cp-tree/empty-file /spool/cp-parent', prompt);
  await command('test -f /spool/cp-parent/empty-file && echo new-target', '\r\nnew-target\r\n');
  await command('mv /spool/cp-tree/leaf "/spool/cp-tree/inner lab/source" /spool/cp-parent', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('test ! -e /spool/cp-tree/leaf', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cat /spool/cp-parent/leaf', '\r\ntop\r\n');
  await command('echo still-open >&3', prompt);
  await command('exec 3>&-', prompt);
  await command('cat /spool/cp-descriptor', '\r\nstill-open\r\n');
  await command('rm -rf /spool/cp-tree /spool/cp-copy /spool/cp-parent /spool/cp-descriptor', prompt);
  console.log('Passed: cp copies directory trees and mv moves several files. Both support quoted paths and -n.');
}

async function checkCopyPrompt(guest, expect, command) {
  await command('echo old > /tmp/copy-target; echo new > /tmp/copy-source', prompt);
  await command('cp -i /tmp/copy-source /tmp/copy-target', 'Overwrite /tmp/copy-target? [y/N] ', false);
  guest.stdin.write('y\bN\r');
  await expect(prompt);
  await command('cat /tmp/copy-target', '\r\nold\r\n');
  await command('cp -fi /tmp/copy-source /tmp/copy-target', 'Overwrite /tmp/copy-target? [y/N] ', false);
  guest.stdin.write('\x03');
  await expect(prompt);
  await command('echo $?', '\r\n130\r\n');
  await command('cat /tmp/copy-target', '\r\nold\r\n');
  await command('echo n > /tmp/copy-answers; echo y >> /tmp/copy-answers', prompt);
  await command('exec 3< /tmp/copy-answers', prompt);
  await command('cp -i /tmp/copy-source /tmp/copy-target <&3', 'Overwrite /tmp/copy-target?');
  await command('read -u 3 ANSWER; echo "$ANSWER"', '\r\ny\r\n');
  await command('exec 3<&-', prompt);
  await command('echo y | mv -i /tmp/copy-source /tmp/copy-target', 'Overwrite /tmp/copy-target?');
  await command('test ! -e /tmp/copy-source && echo moved', '\r\nmoved\r\n');
  await command('cat /tmp/copy-target', '\r\nnew\r\n');
  await command('rm /tmp/copy-target /tmp/copy-answers', prompt);
  console.log('Passed: cp and mv prompt for overwrites, consume one answer per file, and handle Ctrl-C.');
}

async function checkBackgroundArguments(command) {
  await command('write /root/job.c int main(int argc, char **argv){if(argc!=3 || strcmp(argv[2],"&")) return 1;', prompt);
  await command('append /root/job.c sleep(2); return atoi(argv[1]); }', prompt);
  await command('cc /root/job.c', 'bytes of 80286 code');
  await command(`./a.out 67 '&' &`, 'started PID 5');
  await command('wait 5', prompt);
  await command('echo $?', '\r\n67\r\n');
  const output = await command(`./a.out 68 '&'`, prompt);
  assert.ok(!output.includes('started PID'), output);
  await command('echo $?', '\r\n68\r\n');
  await command(`./a.out 69 '&' & | cat`, 'sh: up to eight pipeline commands');
  await command('rm /root/job.c', prompt);
  console.log('Passed: a trailing ampersand backgrounds a native command with arguments, and a quoted one stays literal.');
}

async function checkRegexGrep(command) {
  const path = '/spool/regexp';
  const lines = ['foo-9', 'bar-42', 'FOO-123', 'foo-9a', 'literal.txt',
    'literalXtxt', 'has space', 'xa', 'x9', 'xyxyz', '-flag'];
  for (const [index, line] of lines.entries()) {
    await command(`${index ? 'append' : 'write'} ${path} ${line}`, prompt);
  }
  for (const [args, expected] of [
    ["'^foo-[0-9]$'", ['foo-9']],
    [String.raw`-Gi '^foo-\(9\|123\)$'`, ['foo-9', 'FOO-123']],
    [String.raw`'^bar-[0-9]\{2\}$'`, ['bar-42']],
    ["-En '^(foo|bar)-[0-9]+$'", ['1:foo-9', '2:bar-42']],
    ["-E '^FOO-[0-9]{2,4}$'", ['FOO-123']],
    ["-E '^[[:alpha:]]{3}-[[:digit:]]+$'", ['foo-9', 'bar-42', 'FOO-123']],
    ["-E '^[[:lower:][:digit:]]+$'", ['xa', 'x9', 'xyxyz']],
    ["-Ei '^[[:upper:]]+-[[:xdigit:]]+$'", ['foo-9', 'bar-42', 'FOO-123', 'foo-9a']],
    ["-E '^x[^[:digit:]]$'", ['xa']],
    ["-E '^[[:punct:]-][[:alpha:]]+$'", ['-flag']],
    ["-E '^[[:alpha:]]+[[:blank:]][[:alpha:]]+$'", ['has space']],
    ["-E '^(x{1}y){2}z{0,1}$'", ['xyxyz']],
    ["-Ein '^[f-h]oo-([0-9]?)+$'", ['1:foo-9', '3:FOO-123']],
    ["-E '^literal\\.txt$'", ['literal.txt']],
    ["-E '^has space$'", ['has space']],
    ["-E '^x[^0-9]$'", ['xa']],
    ["-Ec '^(xy)*z?$'", ['1']],
    ["-Ec ''", ['11']],
    ['foo-9', ['foo-9', 'foo-9a']],
    ["-F 'has space'", ['has space']],
    ["-EF 'literal.txt'", ['literal.txt']],
    ["-FEx 'foo-9|bar-42'", ['foo-9', 'bar-42']],
    ['-Fw foo-9', ['foo-9']],
    ['-Fiw foo', ['foo-9', 'FOO-123', 'foo-9a']],
    ["-Ew 'foo-[0-9]+'", ['foo-9']],
    ["-Ewx 'foo-[0-9]+'", ['foo-9']],
    ['-x foo-9', ['foo-9']],
    ['-ix foo-123', ['FOO-123']],
    ['-xe-flag', ['-flag']],
    ['-- -flag', ['-flag']],
    ['"-xe-flag"', ['-flag']],
    ['"--" "-flag"', ['-flag']],
    ["-Ex 'a|foo-9a'", ['foo-9a']],
    ["-Ecx 'foo-9|bar-42'", ['2']],
    ['-cvx foo-9', ['10']],
    ['-m1 foo-9', ['foo-9']],
    ["-Enm '2' 'foo|FOO'", ['1:foo-9', '3:FOO-123']],
    ['"-Enm2" "foo|FOO"', ['1:foo-9', '3:FOO-123']],
    ["-Env -m 2 'foo|FOO'", ['2:bar-42', '5:literal.txt']],
    ['-cm0 foo-9', ['0']],
  ]) {
    const output = await command(`grep ${args} ${path}`, prompt);
    assert.deepEqual(output.split('\r\n').slice(1, -1), expected, output);
  }
  await command('cat /spool/regexp > "/spool/regexp copy"', prompt);
  await command('grep -cm 1 foo-9 /spool/regexp "/spool/regexp copy"',
    '\r\n/spool/regexp:1\r\n/spool/regexp copy:1\r\n');
  await command('grep -m 0 foo-9 /spool/regexp', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('grep -m0 foo-9 /spool/grep-limit-missing', 'grep: cannot read');
  await command('echo $?', '\r\n2\r\n');
  for (const count of ['-1', '1x', '4294967296']) {
    await command(`grep -m ${count} foo-9 /spool/regexp`, 'usage: grep');
    await command('echo $?', '\r\n2\r\n');
  }
  await command(`grep -F "has space" '/spool/regexp copy'`, '\r\nhas space\r\n');
  await command(`rm '/spool/regexp copy'`, prompt);
  await command("echo | grep -Fcx ''", '\r\n1\r\n');
  await command("echo | grep -Ecx ''", '\r\n1\r\n');
  await command("echo 'xsea _sea sea_ sea9' | grep -Fwc sea", '\r\n0\r\n');
  await command("echo 'xsea _sea sea_ sea9' | grep -Ewc 's[e]a'", '\r\n0\r\n');
  await command("echo 'xsea _sea sea_ sea9 sea-sea' | grep -Fw sea", '\r\nxsea _sea sea_ sea9 sea-sea\r\n');
  await command("echo 'xsea _sea sea_ sea9 sea-sea' | grep -Ew 's[e]a'", '\r\nxsea _sea sea_ sea9 sea-sea\r\n');
  await command("echo '' | grep -Fwc ''", '\r\n1\r\n');
  await command("echo ocean | sed -n '/cea/p'", '\r\nocean\r\n');
  await command("echo '[' | grep -x '[[:digit:][]'", '\r\n[\r\n');
  await command(`grep -x -e foo-9 -q ${path}`, prompt);
  await command('echo $?', '\r\n0\r\n');
  for (const invalid of ['(', '[z-a]', '[[:unknown:]]', '[[:alpha]', '[a-[:digit:]]',
    '[[:digit:]-a]', 'a**', 'a{3,2}', 'a{66}', '\\1', 'a'.repeat(70)]) {
    await command(`grep -E '${invalid}' ${path}`, 'grep: invalid or too complex expression');
    await command('echo $?', '\r\n2\r\n');
  }
  await command('write /root/re-long.c int main(void){char b[180]; int i; memset(b,97,180);', prompt);
  await command('append /root/re-long.c for(i=0;i<28;i++) if(write(1,b,180)!=180) return 1;', prompt);
  await command('append /root/re-long.c if(write(1,"\\r\\n",2)!=2) return 2; return 0;}', prompt);
  await command('cc /root/re-long.c', 'bytes of 80286 code');
  await command(`./a.out > ${path}`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`grep -Eq '^a+$' ${path}`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`grep -Eq '^[a]{16}' ${path}`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`grep -Eq '^((a?)*b)$' ${path}`, prompt);
  await command('echo $?', '\r\n1\r\n');
  await command("echo foo-9 | grep -Eq '^foo-[0-9]+$'", prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`rm ${path}`, prompt);
  await command('rm /root/re-long.c', prompt);
  const basic = '/spool/grep-basic';
  const longLiteral = 'a' + '^()'.repeat(29);
  const basicLines = ['a+b', 'a?b', 'a^b', 'a$b', 'ab', '*star', longLiteral];
  for (const [index, line] of basicLines.entries()) {
    await command(`echo '${line}' ${index ? '>>' : '>'} ${basic}`, prompt);
  }
  for (const [args, expected] of [
    ["'a+b'", ['a+b']],
    ["'a^b'", ['a^b']],
    ["'a$b'", ['a$b']],
    ["'^a[+?]b$'", ['a+b', 'a?b']],
    ["-EG 'a+b'", ['a+b']],
    ["-GE '^a+b$'", ['ab']],
    ["'^*star$'", ['*star']],
    [`-x '${longLiteral}'`, [longLiteral]],
  ]) {
    const output = await command(`grep ${args} ${basic}`, prompt);
    assert.deepEqual(output.split('\r\n').slice(1, -1), expected, output);
  }
  await command(`rm ${basic}`, prompt);
  const first = '/spool/grep first';
  const second = '/spool/grep-second';
  const third = '/spool/grep-third';
  const missing = '/spool/grep-missing';
  await command(`write "${first}" hit one`, prompt);
  await command(`append "${first}" hit two`, prompt);
  await command(`write ${second} skip`, prompt);
  await command(`append ${second} hit three`, prompt);
  await command(`touch ${third}`, prompt);
  const operands = `"${first}" ${second} ${third}`;
  await command(`grep -n hit ${operands}`,
    '\r\n' + first + ':1:hit one\r\n' + first + ':2:hit two\r\n' + second + ':2:hit three\r\n');
  await command(`grep -h hit ${operands}`, '\r\nhit one\r\nhit two\r\nhit three\r\n');
  await command(`grep -hH hit "${first}"`, '\r\n' + first + ':hit one\r\n' + first + ':hit two\r\n');
  await command(`grep -Hh hit "${first}"`, '\r\nhit one\r\nhit two\r\n');
  await command('echo hit piped | grep -H hit', '\r\n(standard input):hit piped\r\n');
  await command(`grep -Hc hit ${second}`, '\r\n' + second + ':1\r\n');
  await command(`grep -c hit ${operands}`, '\r\n' + first + ':2\r\n' + second + ':1\r\n' + third + ':0\r\n');
  await command(`grep -l hit ${operands}`, '\r\n' + first + '\r\n' + second + '\r\n');
  await command(`grep -L hit ${operands}`, '\r\n' + third + '\r\n');
  await command('echo $?', '\r\n0\r\n');
  const noMatch = `grep -L hit ${third}`;
  assert.equal(await command(noMatch, prompt), noMatch + '\r\n' + third + '\r\n' + prompt);
  await command('echo $?', '\r\n1\r\n');
  const inverted = `grep -Lv hit ${operands}`;
  assert.equal(await command(inverted, prompt), inverted + '\r\n' + first + '\r\n' + third + '\r\n' + prompt);
  await command('echo miss | grep -L hit', '\r\n(standard input)\r\n');
  const missingNoMatch = `grep -sL hit ${missing} ${third}`;
  assert.equal(await command(missingNoMatch, prompt), missingNoMatch + '\r\n' + third + '\r\n' + prompt);
  await command('echo $?', '\r\n2\r\n');
  await command(`echo hit piped | grep hit - ${second}`,
    '\r\n(standard input):hit piped\r\n' + second + ':hit three\r\n');
  const partial = await command(`grep hit ${missing} ${second}`, second + ':hit three');
  assert.match(partial, /\r\ngrep: cannot read \/spool\/grep-missing\r\n/);
  await command('echo $?', '\r\n2\r\n');
  const silent = await command(`grep -s hit ${missing} ${second}`, second + ':hit three');
  assert.doesNotMatch(silent, /cannot read|No such file/);
  await command('echo $?', '\r\n2\r\n');
  const missingOnly = `grep -s hit ${missing}`;
  assert.equal(await command(missingOnly, prompt), missingOnly + '\r\n' + prompt);
  await command('echo $?', '\r\n2\r\n');
  await command("grep -s '[' " + second, 'grep: invalid or too complex expression');
  await command('echo $?', '\r\n2\r\n');
  await command(`grep -q hit ${missing} ${second}`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(`grep -l absent ${operands}`, prompt);
  await command('echo $?', '\r\n1\r\n');
  for (const name of [first, second, third]) await command(`rm "${name}"`, prompt);
  console.log('Passed: grep handles basic, extended, and literal patterns, quoted files, dash-prefixed patterns, and whole-line matching.');
  console.log('Passed: grep searches several inputs, lists files with or without matches, and returns a combined status.');
}

async function checkStderrRedirect(command) {
  await command('write /root/stderr.c int main(void){write(1,"out\\r\\n",5);', prompt);
  await command('append /root/stderr.c if(isatty(2)) write(2,"tty\\r\\n",5); else write(2,"err\\r\\n",5); return 37;}', prompt);
  await command('cc /root/stderr.c', 'bytes of 80286 code');
  for (const path of ['/tmp/io', '/spool/io']) {
    for (const operator of ['>', '>>']) {
      const line = `./a.out ${operator} ${path} 2>&1`;
      assert.equal(await command(line, prompt), line + '\r\n' + prompt);
      await command('echo $?', '\r\n37\r\n');
    }
    await command(`cat ${path}`, '\r\nout\r\nerr\r\nout\r\nerr\r\n');
    await command(`./a.out > ${path}`, '\r\ntty\r\n');
    await command(`cat ${path}`, '\r\nout\r\n' + prompt);
    await command(`rm ${path}`, prompt);
  }
  const discard = './a.out > /dev/null 2>&1';
  assert.equal(await command(discard, prompt), discard + '\r\n' + prompt);
  const quiet = './a.out 2>/dev/null';
  assert.equal(await command(quiet, prompt), quiet + '\r\nout\r\n' + prompt);
  await command('echo $?', '\r\n37\r\n');
  await command('ERRFILE="/spool/err output"', prompt);
  const separate = './a.out > /spool/io 2>"$ERRFILE"';
  assert.equal(await command(separate, prompt), separate + '\r\n' + prompt);
  await command('echo $?', '\r\n37\r\n');
  await command('cat /spool/io', '\r\nout\r\n' + prompt);
  await command('cat "$ERRFILE"', '\r\nerr\r\n' + prompt);
  await command('./a.out 2>>"$ERRFILE" >/dev/null', prompt);
  await command('cat "$ERRFILE"', '\r\nerr\r\nerr\r\n' + prompt);
  await command('false && ./a.out 2>"$ERRFILE"', prompt);
  await command('cat "$ERRFILE"', '\r\nerr\r\nerr\r\n' + prompt);
  const refused = await command('./a.out 2>/etc/readonly', 'Read-only, bad path, or full');
  assert.doesNotMatch(refused, /\r\n(?:tty|out|err)\r\n/);
  await command('echo $?', '\r\n1\r\n');
  await command('rm /spool/io "$ERRFILE"', prompt);
  await command('unset ERRFILE', prompt);
  for (const line of ['./a.out 1>&2', './a.out >& 2']) {
    assert.equal(await command(line, prompt), line + '\r\nout\r\ntty\r\n' + prompt);
    await command('echo $?', '\r\n37\r\n');
  }
  const quietAlias = '(echo hidden >&2; ./a.out 1>&2) 2>/dev/null';
  assert.equal(await command(quietAlias, prompt), quietAlias + '\r\n' + prompt);
  await command('echo $?', '\r\n37\r\n');
  const quietStdout = '(./a.out) 1>> /dev/null';
  assert.equal(await command(quietStdout, prompt), quietStdout + '\r\ntty\r\n' + prompt);
  const quietGroup = '(./a.out) >/dev/null 2>&1';
  for (let attempt = 0; attempt < 9; ++attempt) {
    assert.equal(await command(quietGroup, prompt), quietGroup + '\r\n' + prompt);
  }
  await command('echo $?', '\r\n37\r\n');
  const quietFinal = 'echo input | (cat) >/dev/null 2>&1';
  assert.equal(await command(quietFinal, prompt), quietFinal + '\r\n' + prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('exec 3>/spool/group.log', prompt);
  const nestedTarget = '((echo hidden; echo recorded >&2) 2>&3) >"/dev/null" 2>&1';
  assert.equal(await command(nestedTarget, prompt), nestedTarget + '\r\n' + prompt);
  await command('exec 3>&-', prompt);
  await command('cat /spool/group.log', '\r\nrecorded\r\n' + prompt);
  await command('rm /spool/group.log', prompt);
  await command('false && (echo unexpected) >/dev/null 2>&1 || echo skipped-group',
    '\r\nskipped-group\r\n');
  const quietType = '(test ! -t 1 1>&2 && echo quiet-is-file) 2>/dev/null';
  await command(quietType, '\r\nquiet-is-file\r\n');
  const pipeAlias = '(echo diagnostic 1>&2; ./a.out >&2; echo input) | wc -l';
  const pipeResult = await command(pipeAlias, prompt);
  assert.match(pipeResult, /\r\ndiagnostic\r\nout\r\ntty\r\n *1\r\n/);
  const inheritedAlias = "(sh -c 'echo foo | wc -l' >&2) 2>/dev/null";
  assert.equal(await command(inheritedAlias, prompt), inheritedAlias + '\r\n' + prompt);
  const quietCapture = 'INNER=`(echo captured; echo discarded >&2) 2>/dev/null`; echo "value=$INNER"';
  assert.equal(await command(quietCapture, prompt), quietCapture + '\r\nvalue=captured\r\n' + prompt);
  await command('unset INNER', prompt);
  await command('echo stderr-restored >&2', '\r\nstderr-restored\r\n');
  const scriptPipe = await command("sh -c 'echo foo | wc -l' >&2", prompt);
  assert.match(scriptPipe, /\r\n *1\r\n/);
  await command('write /spool/io literal 1>&2', prompt);
  await command('cat /spool/io', '\r\nliteral 1>&2\r\n');
  await command('rm /spool/io', prompt);
  for (const line of [
    '(./a.out) 2>/dev/null', '{ ./a.out; } 2> /dev/null',
    '(./a.out) 2>"/dev/null"', "{ ./a.out; } 2>'/dev/null'",
  ]) {
    assert.equal(await command(line, prompt), line + '\r\nout\r\n' + prompt);
    await command('echo $?', '\r\n37\r\n');
  }
  const nestedQuiet = '((./a.out) 2>/dev/null; ./a.out)';
  assert.equal(await command(nestedQuiet, prompt),
    nestedQuiet + '\r\nout\r\nout\r\ntty\r\n' + prompt);
  await command("echo 'if (./a.out; exit) 2>/dev/null; then' > /spool/quiet-if", prompt);
  await command('append /spool/quiet-if echo unexpected', prompt);
  await command('append /spool/quiet-if else', prompt);
  await command('append /spool/quiet-if echo conditional-recovered', prompt);
  await command('append /spool/quiet-if fi', prompt);
  const condition = await command('sh /spool/quiet-if', prompt);
  assert.match(condition, /\r\nout\r\nconditional-recovered\r\n/);
  assert.doesNotMatch(condition, /err|tty|unexpected/);
  await command('rm /spool/quiet-if', prompt);
  await command('touch /spool/bad-quiet; (./a.out) 2>/dev/nullx', 'sh: missing command');
  await command('test ! -e /spool/bad-quiet && echo group-validated', '\r\ngroup-validated\r\n');
  const quietFile = './a.out > /spool/io 2> "/dev/null"';
  assert.equal(await command(quietFile, prompt), quietFile + '\r\n' + prompt);
  await command('cat /spool/io', '\r\nout\r\n' + prompt);
  const quietInput = './a.out < /spool/io 2>/dev/null';
  assert.equal(await command(quietInput, prompt), quietInput + '\r\nout\r\n' + prompt);
  await command('rm /spool/io', prompt);
  await command('echo foo | test -t 2 2>/dev/null', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('test -t 2', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('./a.out', '\r\nout\r\ntty\r\n');
  await command('write /root/stderr.c #include <stdio.h>', prompt);
  await command('append /root/stderr.c int main(void){char message[321]; int i;', prompt);
  await command("append /root/stderr.c for(i=0;i<320;i++) message[i]='e'; message[320]=0;", prompt);
  await command('append /root/stderr.c fputs("out\\n",stdout);', prompt);
  await command('append /root/stderr.c if(fputs("",stderr) || fputs(message,stderr)) return 12;', prompt);
  await command('append /root/stderr.c if(close(2) || fputs("closed",stderr)!=-1) return 13; return 0;}', prompt);
  await command('cc /root/stderr.c', 'bytes of 80286 code');
  await command('./a.out > /spool/io 2>&1', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cat /spool/io', '\r\nout\r\n' + 'e'.repeat(320) + prompt);
  await command('./a.out 2>/dev/null', '\r\nout\r\n' + prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm /spool/io', prompt);
  await command('rm /root/stderr.c', prompt);
  const quietCc = 'cc /root/bad.c 2>/dev/null';
  for (const source of ['int main(void) { return ;', '#error configure probe']) {
    await command(`write /root/bad.c ${source}`, prompt);
    assert.equal(await command(quietCc, prompt), quietCc + '\r\n' + prompt);
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm /root/bad.c', prompt);
  console.log('Passed: stderr redirection combines streams or discards fd 2 independently, preserves status, and restores the terminal.');
  console.log('Passed: stdout can follow stderr for builtins and native programs, including quiet groups and the first stage of a grouped pipe.');
  console.log('Passed: native fputs streams more than 255 bytes through stderr and reports a closed descriptor.');
}

async function checkNumberedOutput(command) {
  const file = '/spool/shell-fd';
  const moved = '/spool/shell-fd-moved';
  const live = '/tmp/numbered-output';
  await command(`exec 3> ${live}; echo numbered >&3; cat < ${live}; exec 3>&-`, '\r\nnumbered\r\n');
  await command(`exec 3> ${live}; wc -c ${live}; exec 3>&-`, `\r\n0 ${live}\r\n`);
  await command(`rm ${live}`, prompt);
  await command('write /root/fd.c int main(void){if(write(5,"fd5\\r\\n",5)!=5) return 71;', prompt);
  await command('append /root/fd.c write(1,"stdout\\r\\n",8); write(2,"stderr\\r\\n",8); return 37;}', prompt);
  await command('cc /root/fd.c', 'bytes of 80286 code');
  await command(`echo previous > ${file}`, prompt);
  await command(`exec 5> "${file}"`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('test ! -t 1 1>&5', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('echo builtin >&5', prompt);
  const line = './a.out 1>&5';
  assert.equal(await command(line, prompt), line + '\r\nstderr\r\n' + prompt);
  await command('echo $?', '\r\n37\r\n');
  await command(`mv ${file} ${moved}`, prompt);
  await command(`echo replacement > ${file}`, prompt);
  await command('exec 5> /etc/rc.conf', 'exec: cannot open redirection');
  await command('./a.out', '\r\nstdout\r\nstderr\r\n');
  await command(`cat ${moved}`, '\r\nbuiltin\r\nfd5\r\nstdout\r\nfd5\r\n');
  await command(`cat ${file}`, '\r\nreplacement\r\n');
  await command('exec 5>&-', prompt);
  await command('touch /spool/closed-fd >&5', 'sh: bad file descriptor');
  await command('test ! -e /spool/closed-fd && echo closed', '\r\nclosed\r\n');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n71\r\n');
  await command(`exec 5>> ${file}`, prompt);
  await command(line, '\r\nstderr\r\n');
  await command(`cat ${file}`, '\r\nreplacement\r\nfd5\r\nstdout\r\n');
  await command('exec 5>&-', prompt);
  await command(`rm /root/fd.c ${file} ${moved}`, prompt);
  await command('exec 6>&1', prompt);
  await command('test -t 6 && echo saved-terminal', '\r\nsaved-terminal\r\n');
  await command('echo to-terminal >&6', '\r\nto-terminal\r\n');
  await command('exec 7>&0; test -t 7 && echo saved-input', '\r\nsaved-input\r\n');
  await command('exec 7<&-', prompt);
  await command('echo pipe-input | (exec 7<&0; read -u 7 SAVED; exec 7<&-; echo "$SAVED")',
    '\r\npipe-input\r\n');
  await command(`echo first-line > ${file}; echo second-line >> ${file}`, prompt);
  await command(`exec 5<${file}`, prompt);
  const copyInput = `sh -c 'exec 7<&0; read -u 7 COPY; exec 7<&-; echo "$COPY"'`;
  await command(copyInput + ' <&5', '\r\nfirst-line\r\n');
  await command('read -u 5 NEXT; echo "$NEXT"; exec 5<&-', '\r\nsecond-line\r\n');
  await command(copyInput + ' < ' + file, '\r\nfirst-line\r\n');
  const source = '/usr/src/ports/extra/fetch.c';
  const checksum = (await command('cksum < ' + source, prompt)).match(/\r\n\d+ \d+\r\n/)[0];
  await command('cat ' + source + ' | (exec 7<&0; cksum <&7; exec 7<&-)', checksum);
  await command(`exec 5>${file}`, prompt);
  await command('exec 9>& 5', prompt);
  await command('echo first >&5', prompt);
  await command('exec 5>&-', prompt);
  await command('echo second >&9', prompt);
  await command('exec 9>&-', prompt);
  await command('exec 6>&-', prompt);
  await command(`cat ${file}`, '\r\nfirst\r\nsecond\r\n');
  await command('write /root/fd.c int main(int argc,char **argv){char b[1]; int fd=atoi(argv[1]);', prompt);
  await command('append /root/fd.c if(argc>2) return write(fd,"X",1)!=1;', prompt);
  await command('append /root/fd.c if(read(fd,b,1)!=1) return 20; putchar(b[0]); putchar(10); return 0;}', prompt);
  await command('cc /root/fd.c', 'bytes of 80286 code');
  await command(`echo ABCD > ${file}`, prompt);
  await command(`exec 5<${file}`, prompt);
  await command('exec 7<&5', prompt);
  await command('./a.out 5', '\r\nA\r\n');
  await command('exec 5</spool/absent-fd-source', 'exec: cannot open redirection');
  await command('./a.out 5', '\r\nB\r\n');
  await command('exec 5<&-', prompt);
  await command('./a.out 7', '\r\nC\r\n');
  await command('exec 7<&-', prompt);
  await command(`exec 5<>${file}`, prompt);
  await command('./a.out 5 write', prompt);
  await command('./a.out 5', '\r\nB\r\n');
  await command('exec 5>&-', prompt);
  await command(`cat ${file}`, '\r\nXBCD\r\n');
  await command('rm /root/fd.c', prompt);
  await command(`rm ${file}`, prompt);
  console.log('Passed: numbered shell descriptors share access and offsets with workers across rename, duplication, close, and failed reopen.');
}

async function checkGroupedOutput(command) {
  const log = '/spool/group-output';
  await command('write /root/group.c int main(void){write(1,"stdout\\r\\n",8);', prompt);
  await command('append /root/group.c write(2,"stderr\\r\\n",8); return 37;}', prompt);
  await command('LIBS=', prompt);
  await command('cc /root/group.c $LIBS', 'bytes of 80286 code');
  await command(`exec 5>${log}`, prompt);
  await command("{ (eval 'echo invocation') 1>&5; (eval './a.out') 2>&5; }", '\r\nstdout\r\n');
  await command('echo $?', '\r\n37\r\n');
  const nested = '{ echo body; (echo child; ./a.out) 2>&5; } >&5';
  assert.equal(await command(nested, prompt), nested + '\r\n' + prompt);
  await command('echo $?', '\r\n37\r\n');
  await command('./a.out > /spool/group-stdout 2>&5', prompt);
  await command('cat /spool/group-stdout', '\r\nstdout\r\n');
  await command('(./a.out) 2>&1 | cat', '\r\nstdout\r\nstderr\r\n');
  await command('(./a.out; echo builtin >&2) 2>&1 | wc -l', '\r\n3\r\n');
  await command('(test ! -t 1 && test ! -t 2 && echo combined) 2>&1 | cat', '\r\ncombined\r\n');
  await command('sh -x -c echo trace-scoped 2>&5', '\r\ntrace-scoped\r\n');
  await command('RESULT=$(echo captured-stderr >&5)', prompt);
  await command('echo "$? [$RESULT]"', '\r\n0 []\r\n');
  await command(`cat ${log}`,
    '\r\ninvocation\r\nstderr\r\nbody\r\nchild\r\nstdout\r\nstderr\r\nstderr\r\n+ echo trace-scoped\r\ncaptured-stderr\r\n');
  await command('write /root/group.c #line 421 "configure"', prompt);
  await command('append /root/group.c int main(void) { return ;', prompt);
  const failed = 'cc /root/group.c 2>&5';
  assert.equal(await command(failed, prompt), failed + '\r\n' + prompt);
  await command('echo $?', '\r\n1\r\n');
  await command(`tail -n 1 ${log}`, '\r\ncc: source line 421\r\n');
  await command('exec 5>&-', prompt);
  await command('(touch /spool/closed-group) 1>&5', 'sh: bad file descriptor');
  await command('test ! -e /spool/closed-group && echo checked', '\r\nchecked\r\n');
  await command('echo restored', '\r\nrestored\r\n');
  await command(`rm /root/group.c /spool/group-stdout ${log}`, prompt);
  await command('unset LIBS RESULT', prompt);
  console.log('Passed: numbered descriptors route nested shell groups, native diagnostics and compiler errors and restore the caller streams.');
}

async function checkContinuedPipes(command) {
  const file = '/spool/continued-pipe.sh';
  const lines = [
    'echo input |',
    'wc -l',
    '(echo output; echo diagnostic >&2) 2>&1 | # first stage',
    '# Skip a comment between stages.',
    '',
    'wc -l',
    'echo "quoted |"',
    'echo escaped\\|',
    'write /spool/continued-literal raw|',
    'echo after-literal',
    'cat /spool/continued-literal',
  ];
  for (const [index, line] of lines.entries()) {
    await command(`echo '${line}' ${index ? '>>' : '>'} ${file}`, prompt);
  }
  await command(`sh ${file}`, '\r\n1\r\n2\r\nquoted |\r\nescaped|\r\nafter-literal\r\nraw|\r\n');
  await command(`echo 'echo unfinished |' > ${file}`, prompt);
  await command(`sh ${file}`, 'up to eight pipeline commands');
  await command('echo $?', '\r\n2\r\n');
  await command(`rm ${file} /spool/continued-literal`, prompt);
  console.log('Passed: scripts continue pipelines across comments and newlines, preserve literal pipes, and detect a missing last stage.');
}

async function checkPreprocessorOutput(command) {
  const source = '/spool/pre-expand.c';
  const output = '/spool/pre-render.c';
  await command('write /spool/pre-expand.h #define RESULT (BASE + 2)', prompt);
  await command('append /spool/pre-expand.h #define WORD "macro\\"line"', prompt);
  await command('append /spool/pre-expand.h typedef short item_t;', prompt);
  await command(`write ${source} #include <stdio.h>`, prompt);
  await command(`append ${source} #include "pre-expand.h"`, prompt);
  await command(`append ${source} #ifdef __GNUC__`, prompt);
  await command(`append ${source} #error unexpected GNU compiler`, prompt);
  await command(`append ${source} #endif`, prompt);
  await command(`append ${source} #line 40 "pre-expand"`, prompt);
  await command(`append ${source} int main(void){item_t x; x=RESULT; puts(WORD); puts("WORD"); return x;}`, prompt);
  await command(`cc -DBASE=40 -E ${source} > ${output}`, prompt);
  await command('echo $?', '\r\n0\r\n');
  const expanded = await command(`cat ${output}`, 'return x;}');
  assert.match(expanded, /\r\n#include <stdio\.h>\r?\ntypedef int item_t;\r\n/);
  assert.ok(expanded.includes('x=(40 + 2); puts("macro\\"line"); puts("WORD");'));
  await command('command -v cpp', '\r\n/usr/bin/cpp\r\n');
  await command(`cpp -DBASE=40 ${source} > /spool/from-cpp.c`, prompt);
  await command(`cmp ${output} /spool/from-cpp.c`, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command("echo 'VALUE' | cpp -DVALUE=37 -", '\r\n37');
  await command("echo 'VALUE' | /lib/cpp -DVALUE=38 -", '\r\n38');
  await command(`cc ${output}`, 'bytes of 80286 code');
  await command('./a.out', 'macro"line\r\nWORD');
  await command('echo $?', '\r\n42\r\n');
  await command(`rm ${source} ${output} /spool/pre-expand.h /spool/from-cpp.c`, prompt);
  console.log('Passed: cc -E applies headers, conditionals, integer, string and expression macros, and emits compilable C.');
}

async function checkStdioInput(command) {
  const source = '/root/stdio.c';
  await command(`write ${source} int main(void){putchar(65); putchar(255); putchar(66); return 0;}`, prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out > /spool/stdio-input', prompt);
  await command(`write ${source} #include <stdio.h>`, prompt);
  await command(`append ${source} int main(void){if(getc(stdin)!=65 || fgetc(stdin)!=255) return 1;`, prompt);
  await command(`append ${source} if(getchar()!=66 || fgetc(stdin)!=EOF || getc(stdin)!=EOF) return 2; return 0;}`, prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  for (const line of ['./a.out < /spool/stdio-input', 'cat /spool/stdio-input | ./a.out']) {
    await command(line, prompt);
    await command('echo $?', '\r\n0\r\n');
  }
  await command(`write ${source} #include <stdio.h>`, prompt);
  await command(`append ${source} int main(void){if(fgetc(stdout)!=EOF || !ferror(stdout) || feof(stdout)) return 1; return 0;}`, prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm ' + source, prompt);
  await command('rm /spool/stdio-input', prompt);
  console.log('Passed: getc and fgetc share native stdin from files and pipes and distinguish byte 255 from EOF.');
}

async function checkNativeShifts(command) {
  const lines = [
    'int main(void){int shift=3, value=-64;',
    'if (1 + 2<<2 + 1 != 24 || 1<<3<<1 != 16) return 1;',
    'if (value>>shift != -8 || 9<<shift != 72) return 2;',
    'if ((1<<shift|5) != 13 || ~3 != -4 || ~-4 != 3) return 3;',
    'return 42;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append' : 'write') + ' /root/shift.c ' + line, prompt);
  }
  await command('cc /root/shift.c', 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n42\r\n');
  await command('rm /root/shift.c', prompt);
  console.log('Passed: native shifts with immediate and variable counts, signed right shifts, and bitwise complement.');

  const bitwise = [
    'int main(void){int a=5,b=12,m=0xf0,c=(a^b)&15;',
    'if(c!=9 || (a&b)!=4 || (a|b)!=13) return 1;',
    'if(1&2==0 || (31&6^2|32)!=36) return 2;',
    'if((3<4==1)!=1 || (2!=2)!=0) return 3;',
    'if((3>4|2)!=2 || (5==a&1)!=1) return 4;',
    'if(!(a<b) || (5<4<1)!=1) return 5;',
    'if(((b<<1)&m)!=16 || (a^0xffff)!=-6) return 6;',
    'return 43;}',
  ];
  for (const [index, line] of bitwise.entries()) {
    await command((index ? 'append' : 'write') + ' /root/bits.c ' + line, prompt);
  }
  await command('cc /root/bits.c', 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n43\r\n');
  await command('rm /root/bits.c', prompt);
  console.log('Passed: native bitwise operators and comparisons follow C precedence and produce integer values.');

  const logic = [
    'int mark(int c){putchar(c); return c;}',
    'int main(void){int a=0,b=1,c,d,e;',
    "c=a&&mark('x'); d=b||mark('y'); if(c!=0 || d!=1) return 1;",
    "if((a || (b && mark('A')))!=1) return 2;",
    "if(!(a && mark('x')) && (b || mark('y'))) putchar('B');",
    "d=1 || 0 && mark('z'); e=0&&1||mark('C');",
    'if(d!=1 || e!=1) return 3;',
    "return 42+((a||b)&&(b||mark('q')));}",
  ];
  for (const [index, line] of logic.entries()) {
    await command((index ? 'append' : 'write') + ' /root/logic.c ' + line, prompt);
  }
  await command('cc /root/logic.c', 'bytes of 80286 code');
  const result = await command('./a.out', '\r\nABC' + prompt);
  assert.equal(result, './a.out\r\nABC' + prompt);
  await command('echo $?', '\r\n43\r\n');
  await command('rm /root/logic.c', prompt);
  console.log('Passed: logical expressions nest and short-circuit without evaluating skipped function calls.');
}

async function checkCfCache(command) {
  const lines = [
    'int main(void){char byte[1]; int f, g, i;',
    'f=open("/spool/cache-test",O_RDWR|O_CREAT|O_TRUNC);',
    'if(f<0 || write(f,"X",1)!=1 || lseek(f,0,0)!=0) return 1;',
    'if(read(f,byte,1)!=1 || byte[0]!=\'X\' || lseek(f,0,0)!=0) return 2;',
    'if(write(f,"Y",1)!=1 || lseek(f,0,0)!=0 || read(f,byte,1)!=1 || byte[0]!=\'Y\') return 3;',
    'close(f); f=open("/spool/guest.bin",0); if(f<0) return 4;',
    'for(i=0;i<1025;i++) {if(read(f,byte,1)!=1 || byte[0]!=i*23%256) return 5;}',
    'close(f); f=open("/etc/services",0); if(f<0) return 6;',
    'for(i=0;i<635;i++) {if(read(f,byte,1)!=1) return 7;}',
    'g=open("/spool/guest.bin",0); if(g<0 || lseek(g,1024,0)!=1024 || lseek(f,512,0)!=512) return 8;',
    'for(i=0;i<64;i++) {if(read(g,byte,1)!=1 || byte[0]!=i*23%256 || read(f,byte,1)!=1) return 9;}',
    'return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append' : 'write') + ' /spool/cache.c ' + line, prompt);
  }
  await command('cc /spool/cache.c', 'bytes of 80286 code');
  async function statistics() {
    const output = await command('diskctl cache', 'CF data cache hits ');
    return output.match(/CF data cache hits (\d+), misses (\d+)/).slice(1).map(Number);
  }
  async function ataStatistics() {
    const output = await command('diskctl io', prompt);
    const match = output.match(/wdc0: (\d+) sectors read, (\d+) sectors written, (\d+) I\/O errors/);
    assert.ok(match, output);
    return match.slice(1).map(Number);
  }
  const [readsBefore, writesBefore, errorsBefore] = await ataStatistics();
  const before = await statistics();
  await command('./a.out', prompt);
  await command('echo $?', '\r\n0\r\n');
  const after = await statistics();
  const [hits, misses] = after.map((count, index) => count - before[index]);
  assert.equal(hits + misses, 1790);
  // Packing can place the first 635 bytes of /etc/services in two or three sectors.
  assert.ok(misses === 7 || misses === 8, 'Cache misses for ' + (hits + misses) + ' data reads: ' + misses);
  const [readsAfter, writesAfter, errorsAfter] = await ataStatistics();
  assert.ok(readsAfter >= readsBefore + misses, 'ATA read counter includes the cache misses');
  assert.ok(writesAfter >= writesBefore + 2, 'ATA write counter includes both data writes');
  assert.equal(errorsAfter, errorsBefore);
  await command('rm /spool/cache.c', prompt);
  await command('rm /spool/cache-test', prompt);
  console.log('Passed: 1,790 one-byte CF reads used ' + misses + ' cache fills, including alternating spool and root reads.');
}

async function checkComm(command) {
  await command('cc -o /spool/comm /usr/src/ports/extra/comm.c', 'cc: wrote /spool/comm');
  await command('/spool/comm /spool/comm-left /spool/comm-right',
    '\r\n\t\talpha\r\n\tbeta\r\nonly-left\r\n\t\tsame\r\n\ty\r\nzebra\r\n');
  await command('/spool/comm -12 /spool/comm-left /spool/comm-right', '\r\nalpha\r\nsame\r\n');
  await command('echo alpha | /spool/comm -12 - /spool/comm-right', '\r\nalpha\r\n');
  await command('echo ALPHA | /spool/comm -i -1 -2 -- - /spool/comm-right', '\r\nALPHA\r\n');
  await command('echo ALPHA | /spool/comm -12i /spool/comm-left -', '\r\nalpha\r\n');
  const sensitive = await command('echo ALPHA | /spool/comm -12 - /spool/comm-right', prompt);
  assert.doesNotMatch(sensitive, /\r\n(?:ALPHA|alpha)\r\n/);
  await command('man comm | cat', 'comm - compare two sorted files line by line');
  const edge = await command('/spool/comm -23 /spool/comm-edge /spool/comm-right', 'comm: I/O error or invalid line');
  assert.ok(edge.includes('\r\n' + 'a'.repeat(255) + '\r\n'), edge);
  await command('echo $?', '\r\n2\r\n');
  for (const name of ['comm', 'comm-left', 'comm-right', 'comm-edge']) {
    await command('rm /spool/' + name, prompt);
  }
  console.log('Passed: native comm merges sorted CF files, folds case on request, suppresses columns, and validates line lengths.');
}

async function checkPathnameTools(command) {
  await command('basename "/spool/final report.log" .log', '\r\nfinal report\r\n');
  await command("basename '/spool/build old files' ' old files'", '\r\nbuild\r\n');
  await command("basename /spool/.profile .profile", '\r\n.profile\r\n');
  await command("basename /spool/current ''", '\r\ncurrent\r\n');
  await command("basename ''", '\r\n\r\n');
  await command('basename -- -flag', '\r\n-flag\r\n');
  await command('basename -a /spool/first "/spool/second item/"', '\r\nfirst\r\nsecond item\r\n');
  await command('basename -s .c /a/main.c /b/other.c /b/unchanged', '\r\nmain\r\nother\r\nunchanged\r\n');
  await command('basename -as.c /a/main.c /b/other.c', '\r\nmain\r\nother\r\n');
  await command('dirname "/spool/dir B/gamma///"', '\r\n/spool/dir B\r\n');
  await command('dirname /spool/dir\\ B/gamma', '\r\n/spool/dir B\r\n');
  await command("dirname ''", '\r\n.\r\n');
  await command('dirname ///', '\r\n/\r\n');
  await command('dirname "/spool/dir B/gamma" /etc/passwd one', '\r\n/spool/dir B\r\n/etc\r\n.\r\n');
  await command('basename one two three', 'usage: basename PATH [SUFFIX]');
  await command('echo $?', '\r\n1\r\n');
  await command('dirname -a one', 'usage: dirname PATH');
  await command('echo $?', '\r\n1\r\n');
  console.log('Passed: basename and dirname decode quoted paths and suffixes, handle empty operands and roots, and validate operands.');
}

async function checkLsOptions(command) {
  const dir = '/spool/Ls';
  await command('mkdir ' + dir, prompt);
  await command('write ' + dir + '/zeta last', prompt);
  await command('mkdir ' + dir + '/alpha', prompt);
  await command('write ' + dir + '/.hidden dot', prompt);
  await command('write ' + dir + '/middle middle', prompt);
  await command('ls ' + dir, '\r\n.hidden  alpha    middle   zeta\r\n');
  await command('ls ' + dir + ' | cat', '\r\n.hidden\r\nalpha\r\nmiddle\r\nzeta\r\n');
  await command('ls -1r ' + dir, '\r\nzeta\r\nmiddle\r\nalpha\r\n.hidden\r\n');
  await command('ls -1S ' + dir, '\r\nmiddle\r\nzeta\r\n.hidden\r\nalpha\r\n');
  await command('ls -1Sr ' + dir, '\r\nalpha\r\n.hidden\r\nzeta\r\nmiddle\r\n');
  await command('ls -1a ' + dir, '\r\n.\r\n..\r\n.hidden\r\n');
  const classified = await command('ls -AlF ' + dir, ' alpha/\r\n');
  assert.match(classified, /\r\ndrwxr-xr-x +0 [A-Z][a-z]{2} +\d+ \d\d:\d\d alpha\/\r\n/);
  assert.ok(!classified.includes('\r\n.\r\n') && !classified.includes('\r\n..\r\n'), classified);
  await command('ls -dF -- ' + dir, '\r\n' + dir + '/\r\n');
  await command('ls -C ' + dir, '\r\n.hidden  alpha    middle   zeta\r\n');
  const color = await command('ls -GF1 ' + dir, '\r\n\x1b[1;34malpha\x1b[0m/\r\n');
  assert.ok(color.includes('\r\nmiddle\r\n'), color);
  await command('ls -G1 /bin/ls', '\r\n\x1b[1;31m/bin/ls\x1b[0m\r\n');
  await command('ls -G ' + dir + ' | cat', '\r\n.hidden\r\nalpha\r\nmiddle\r\nzeta\r\n');
  await command('ls -G ' + dir + ' > /spool/ls-output', prompt);
  await command('cat /spool/ls-output', '\r\n.hidden\r\nalpha\r\nmiddle\r\nzeta\r\n');
  await command('rm /spool/ls-output', prompt);
  await command('ls -mF ' + dir + ' | cat', '\r\n.hidden, alpha/, middle, zeta\r\n');
  await command('ls -d1Fp /etc /bin/ls', '\r\n/bin/ls\r\n/etc/\r\n');
  await command('ls -d1pF /etc /bin/ls', '\r\n/bin/ls*\r\n/etc/\r\n');
  const columns = dir + '/columns';
  const names = ['a', 'b', 'c', 'd', 'e'].map(letter => letter.repeat(27));
  const [a, b, c, d, e] = names;
  await command('mkdir ' + columns, prompt);
  for (const name of names) await command('touch ' + columns + '/' + name, prompt);
  await command('ls -x ' + columns, `\r\n${a}  ${b}\r\n${c}  ${d}\r\n${e}\r\n`);
  await command('ls -xC ' + columns, `\r\n${a}  ${d}\r\n${b}  ${e}\r\n${c}\r\n`);
  await command('ls -Cm ' + columns, `\r\n${a}, ${b},\r\n${c}, ${d},\r\n${e}\r\n`);
  await command('ls -m1 ' + columns, `\r\n${names.join('\r\n')}\r\n`);
  for (const name of names) await command('rm ' + columns + '/' + name, prompt);
  await command('rmdir ' + columns, prompt);
  await command('touch "' + dir + '/space name"', prompt);
  await command('mkdir "' + dir + '/dir B"', prompt);
  await command('write "' + dir + '/dir B/gamma"  leading text', prompt);
  await command('append ' + dir + '/dir\\ B/gamma  more text', prompt);
  await command('cat "' + dir + '/dir B/gamma"', '\r\n leading text\r\n more text\r\n');
  await command('ls -1 ' + dir + '/space name', '\r\n' + dir + '/space name\r\n');
  await command('ls -1 ' + dir + '/zeta "' + dir + '/space name" ' + dir + '/.hidden | cat',
    '\r\n' + dir + '/.hidden\r\n' + dir + '/space name\r\n' + dir + '/zeta\r\n');
  await command('ls -d1F ' + dir + '/alpha ' + dir + '/zeta "' + dir + '/dir B"',
    '\r\n' + dir + '/alpha/\r\n' + dir + '/dir B/\r\n' + dir + '/zeta\r\n');
  await command('ls -1 ' + dir + '/zeta "' + dir + '/dir B" ' + dir + '/alpha',
    '\r\n' + dir + '/zeta\r\n\r\n' + dir + '/alpha:\r\n\r\n' + dir + '/dir B:\r\ngamma\r\n');
  const missing = await command('ls -1 ' + dir + '/missing ' + dir + '/zeta', prompt);
  assert.ok(missing.includes('ls: ' + dir + '/missing: No such file or directory\r\n'), missing);
  assert.ok(missing.includes('\r\n' + dir + '/zeta\r\n'), missing);
  await command('echo $?', '\r\n1\r\n');
  await command('ls -1 ' + dir + '/missing ' + dir + '/zeta 2>/dev/null', '\r\n' + dir + '/zeta\r\n');
  await command('mkdir ' + dir + '/alpha/deep', prompt);
  await command('mkdir ' + dir + '/alpha/next', prompt);
  await command('write ' + dir + '/alpha/deep/leaf nested', prompt);
  await command('ls -1aR "' + dir + '/dir B" ' + dir + '/alpha',
    '\r\n' + dir + '/alpha:\r\n.\r\n..\r\ndeep\r\nnext\r\n\r\n' +
    dir + '/alpha/deep:\r\n.\r\n..\r\nleaf\r\n\r\n' +
    dir + '/alpha/next:\r\n.\r\n..\r\n\r\n' + dir + '/dir B:\r\n.\r\n..\r\ngamma\r\n');
  await command('ls -1RdF ' + dir + '/alpha', '\r\n' + dir + '/alpha/\r\n');
  for (const name of ['zeta', '.hidden', 'middle', 'space name', 'dir B/gamma', 'alpha/deep/leaf']) {
    await command('rm "' + dir + '/' + name + '"', prompt);
  }
  await command('rmdir "' + dir + '/dir B"', prompt);
  await command('rmdir ' + dir + '/alpha/deep', prompt);
  await command('rmdir ' + dir + '/alpha/next', prompt);
  await command('rmdir ' + dir + '/alpha', prompt);
  await command('rmdir ' + dir, prompt);
  const depthRoot = '/spool/depth';
  const nest = depth => depthRoot + '/d'.repeat(depth);
  await command('mkdir -p ' + nest(17), prompt);
  const deep = await command('ls -1R ' + depthRoot, 'ls: recursive path or depth limit');
  assert.ok(deep.includes('\r\n' + nest(16) + ':\r\n') && !deep.includes(nest(17) + ':'), deep);
  await command('echo $?', '\r\n1\r\n');
  for (let depth = 17; depth >= 0; depth--) await command('rmdir ' + nest(depth), prompt);
  console.log('Passed: ls sorts and formats entries, groups operands, walks directories in order, and reports missing paths to stderr.');
}

async function checkLsEscapes(command) {
  const directory = '/spool/ls-escapes';
  const source = '/spool/ls-names.c';
  const program = '/spool/ls-names';
  await command('mkdir ' + directory, prompt);
  await command('write ' + source + ' #include <fcntl.h>', prompt);
  const lines = [
    '#include <unistd.h>',
    'static int use(char *name,int clean){int fd;',
    'if(clean) return unlink(name);',
    'fd=open(name,O_WRONLY|O_CREAT,0666); if(fd<0) return 1; return close(fd);}',
    'int main(int argc,char **argv){ if(chdir("' + directory + '")) return 1;',
    String.raw`return use("a\tb",argc>1) || use("a\"b",argc>1) || use("a\\b",argc>1) ||`,
    String.raw`use("a\376b",argc>1) || use("plain",argc>1);}`,
  ];
  for (const line of lines) await command('append ' + source + ' ' + line, prompt);
  await command('cc -o ' + program + ' ' + source, 'cc: wrote ' + program);
  await command(program, prompt);
  await command('echo $?', '\r\n0\r\n');
  const octal = ['a\\011b', 'a\\042b', 'a\\134b', 'a\\376b', 'plain'];
  const escaped = ['a\\tb', 'a\\"b', 'a\\\\b', 'a\\376b', 'plain'];
  const printable = ['a?b', 'a"b', 'a\\b', 'a?b', 'plain'];
  const raw = ['a\tb', 'a"b', 'a\\b', 'a\xfeb', 'plain'];
  const listing = names => '\r\n' + names.join('\r\n') + '\r\n';
  await command('ls -1 ' + directory, listing(printable));
  await command('ls -1 ' + directory + ' | cat', listing(raw));
  await command('ls -B1 ' + directory + ' | cat', listing(octal));
  await command('ls -Bq1 ' + directory, listing(printable));
  await command('ls -qb1 ' + directory, listing(escaped));
  await command('ls -Bw1 ' + directory, listing(raw));
  await command('ls -wq1 ' + directory, listing(printable));
  await command('ls -Bx ' + directory,
    '\r\n' + octal.slice(0, -1).map(name => name.padEnd(8)).join('') + 'plain\r\n');
  await command('ls -bm ' + directory, '\r\n' + escaped.join(', ') + '\r\n');
  await command('touch ' + directory + '/.hidden', prompt);
  await command('ls -Iq1 ' + directory, listing(printable));
  await command('ls -AIq1 ' + directory, listing(['.hidden', ...printable]));
  await command('ls -aAIq1 ' + directory, listing(['.', '..', '.hidden', ...printable]));
  await command('rm ' + directory + '/.hidden', prompt);
  await command(program + ' clean', prompt);
  await command('rm ' + source + ' ' + program, prompt);
  await command('rmdir ' + directory, prompt);
  console.log('Passed: ls escapes unusual filenames and measures their printed widths.');
}

async function checkLsHumanSizes(serial) {
  const clean = readFileSync(disk);
  const content = join(scratch, 'ls-size');
  const cases = [[1023, '1023'], [1024, '1.0K'], [1536, '1.5K'], [10235, '10K'], [32767, '32K']];
  for (const [size] of cases) {
    writeFileSync(content, Buffer.alloc(size));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'size-' + size, content]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    for (const [size, label] of cases) {
      const output = await command('ls -lh /spool/size-' + size, prompt);
      const listing = output.split('\r\n').find(line => /^-rw/.test(line));
      assert.equal(listing?.split(/\s+/)[1], label, output);
    }
    await command('ls -h1 /spool/size-1024', '\r\n/spool/size-1024\r\n');
    await command('ls -lhk /spool/size-1024', '1024 ');
    await command('ls -lkh /spool/size-1024', '1.0K ');
  });
  writeFileSync(disk, clean);
  console.log('Passed: ls -lh rounds CF sizes across byte and decimal boundaries.');
}

async function checkLsBlocks(serial) {
  const clean = readFileSync(disk);
  const content = join(scratch, 'ls-block-count');
  const directory = '/spool/blocks';
  const cases = [['a', 0, 0], ['b', 1, 1], ['c', 511, 1], ['d', 512, 1], ['e', 513, 2], ['f', 65535, 128]];
  const field = count => String(count).padStart(7) + ' ';
  const rows = cases.map(([name, , count]) => field(count) + name);
  const kibRows = cases.map(([name, , count]) => field(Math.ceil(count / 2)) + name);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('mkdir ' + directory, prompt);
      await command('echo $?', '\r\n0\r\n');
    });
    for (const [name, size] of cases) {
      writeFileSync(content, Buffer.alloc(size));
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'blocks/' + name, content]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('ls -s1 ' + directory, '\r\ntotal 133\r\n' + rows.join('\r\n') + '\r\n');
      await command('ls -sx ' + directory, '\r\ntotal 133\r\n' + rows.join('  ') + '\r\n');
      await command('ls -sm ' + directory, '\r\ntotal 133\r\n' + rows.join(', ') + '\r\n');
      await command('ls -sk1 ' + directory, '\r\ntotal 67\r\n' + kibRows.join('\r\n') + '\r\n');
      await command('ls -ksx ' + directory, '\r\ntotal 67\r\n' + kibRows.join('  ') + '\r\n');
      await command('ls -k1 ' + directory, '\r\n' + cases.map(([name]) => name).join('\r\n') + '\r\n');
      await command('ls -l ' + directory, '\r\ntotal 133\r\n');
      await command('ls -lk ' + directory, '\r\ntotal 67\r\n');
      const full = await command('ls -sl ' + directory, prompt);
      assert.match(full, /\r\n    128 -rw-r--r-- +65535 .* f\r\n/);
      const file = directory + '/e';
      const single = await command('ls -s1 ' + file, '\r\n' + field(2) + file + '\r\n');
      const direct = await command('ls -sd1 ' + directory, '\r\n' + field(0) + directory + '\r\n');
      assert.ok(!single.includes('total ') && !direct.includes('total '));
      await command('ls -sx ' + directory + ' ' + file + ' ' + directory + '/f',
        '\r\n' + field(2) + file + '  ' + field(128) + directory + '/f\r\n\r\n' +
        directory + ':\r\ntotal 133\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: ls -s and -sk report rounded 512-byte blocks or 1 KiB units and keep columns aligned.');
}

async function checkLsTimestampAge(serial) {
  const clean = readFileSync(disk);
  const timed = [...serial, '-rtc', 'base=2024-07-07T12:00:00,clock=vm'];
  const cases = [
    ['past', '202401071020', 'Jan  7  2024'],
    ['recent-past', '202401071320', 'Jan  7 13:20'],
    ['recent-future', '202501051020', 'Jan  5 10:20'],
    ['future', '202501051320', 'Jan  5  2025'],
    ['far-future', '210712312359.58', 'Dec 31  2107'],
  ];
  try {
    await withGuest(timed, async (_guest, expect, command) => {
      await expect(prompt);
      for (const [name, stamp, expected] of cases) {
        await command(`touch -t ${stamp} /spool/${name}`, prompt);
        await command(`ls -l /spool/${name}`, `${expected} /spool/${name}`);
      }
      await command('ls -lT /spool/past', 'Jan  7 10:20:00 2024 /spool/past');
      await command('date 8001010000.00', '1980-01-01 00:00:');
      await command('ls -l /spool/far-future', 'Dec 31  2107 /spool/far-future');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: ls shows the year outside its 182-day window and preserves full timestamps with -T.');
}

async function checkFindDepth(command) {
  const root = '/spool/find depth';
  await command(`mkdir -p "${root}/one/two"`, prompt);
  await command(`write "${root}/one/local" direct child of one`, prompt);
  await command(`write "${root}/one/two/leaf" depth three`, prompt);
  const find = async (args, expected) => {
    const output = await command('find ' + args, prompt);
    const paths = output.split('\r\n').slice(1, -1);
    assert.deepEqual(paths.sort(), expected.sort(), output);
  };
  await command('srcmount', 'Mounted read-only /usr/src overlay');
  await find('/ -maxdepth 0', ['/']);
  await find('/ -name local -path "/usr/find depth/*"', ['/usr/find depth/one/local']);
  await find('/ -xdev -name local -path "/usr/find depth/*"', []);
  await find('-x / /usr -name local -path "/usr/find depth/*"', ['/usr/find depth/one/local']);
  await find('/ -maxdepth 1 -xdev -name usr', ['/usr']);
  await find('/usr -path "*/ports/extra/zcat.c"', ['/usr/src/ports/extra/zcat.c']);
  await find('/usr -xdev -path "*/ports/extra/zcat.c"', []);
  await find('/usr/src/ports/extra -xdev -name zcat.c', ['/usr/src/ports/extra/zcat.c']);
  await find('/usr/src/ports/extra -name zcat.c -maxdepth 1', ['/usr/src/ports/extra/zcat.c']);
  await find('/usr/share/man/man1 -name ls.1', ['/usr/share/man/man1/ls.1']);
  await find('/etc -mindepth 1 -maxdepth 1 -name fstab', ['/etc/fstab']);
  await find('/etc/fstab -mindepth 1', []);
  const many = await command(
    `find /etc/fstab "${root}/one" /usr/src/ports/extra/zcat.c -maxdepth 0`, prompt);
  assert.deepEqual(many.split('\r\n').slice(1, -1),
    ['/etc/fstab', root + '/one', '/usr/src/ports/extra/zcat.c'], many);
  await command(`cd "${root}"`, prompt);
  await find('-mindepth 1 -maxdepth 1', [root + '/one']);
  await find('one one/two -type f -maxdepth 1', [root + '/one/local', root + '/one/two/leaf']);
  await command('cd /root', prompt);
  const partial = await command(
    'find /etc/fstab /spool/find-missing /etc/hosts -maxdepth 0', '\r\n/etc/hosts\r\n');
  assert.match(partial, /\r\n\/etc\/fstab\r\nfind: \/spool\/find-missing: No such file\r\n\/etc\/hosts\r\n/);
  await command('echo $?', '\r\n1\r\n');
  await command('find ' + '/ '.repeat(17) + '-maxdepth 0', 'usage: find');
  await command('echo $?', '\r\n1\r\n');
  await find(`"${root}" -maxdepth 0`, [root]);
  await find(`"${root}" -mindepth 1 -maxdepth 1`, [root + '/one']);
  await find(`"${root}" -mindepth 2 -maxdepth 2`, [root + '/one/local', root + '/one/two']);
  await find(`"${root}" -type f -path '*/one/*'`, [root + '/one/local', root + '/one/two/leaf']);
  await find(`"${root}" -name 'l*' -path '*/two/[a-z]*'`, [root + '/one/two/leaf']);
  await find('/etc -path "/etc/f?tab"', ['/etc/fstab']);
  await find('/etc -path "/etc/*/fstab"', []);
  await find('/etc -path "/etc/f*tab" -maxdepth 1', ['/etc/fstab']);
  await find('/etc -name "FSTAB"', []);
  await find('/etc -iname "FSTAB"', ['/etc/fstab']);
  await find('/etc -iname "F[S-U][[:upper:]][!P-Z]B"', ['/etc/fstab']);
  await find('/etc -iname "F[S-U][[:upper:]][!A-C]B"', []);
  await find('/etc -ipath "/ETC/F?TAB" -name fstab', ['/etc/fstab']);
  await find('/etc -ipath "/ETC/F?TAB" -name FSTAB', []);
  await find('/etc -iname "FSTAB" -path "/ETC/*"', []);
  await command('find /etc -name fstab -iname FSTAB', 'usage: find');
  await command('echo $?', '\r\n1\r\n');
  const fstabBytes = statSync('rootfs/etc/fstab').size;
  await find(`/etc/fstab -size ${fstabBytes}c`, ['/etc/fstab']);
  await find('/etc -name fstab -size 1', ['/etc/fstab']);
  await find('/usr/src/ports/extra -name zcat.c -size +1', ['/usr/src/ports/extra/zcat.c']);
  await find(`"${root}" -type f -size 1`, [root + '/one/local', root + '/one/two/leaf']);
  await find(`"${root}/one/local" -size 21c`, [root + '/one/local']);
  await find(`"${root}" -type f -size -15c`, [root + '/one/two/leaf']);
  await find(`"${root}" -size 0c`, [root, root + '/one', root + '/one/two']);
  await find(`"${root}" -size +4294967295c`, []);
  const older = root + '/one/local';
  const newer = root + '/one/two/leaf';
  await command(`touch -t 202401021001.04 "${older}"`, prompt);
  await command(`touch -t 202401021001.06 "${newer}"`, prompt);
  await find(`"${root}" -type f -newer "${older}"`, [newer]);
  await find(`"${root}" -type f -newer "${newer}"`, []);
  await command(`find "${root}" -newer /etc/fstab`, 'find: missing mtime');
  await command('echo $?', '\r\n1\r\n');
  const time = await command('date -u +%y%m%d%H%M.%S', prompt);
  const stamp = time.match(/\r\n(\d{10}\.\d{2})\r\n/)?.[1];
  assert.ok(stamp, time);
  try {
    await command('date 2403011200.00', prompt);
    await command(`touch -t 202402291100.00 "${older}"`, prompt);
    await command(`touch -t 202402291300.00 "${newer}"`, prompt);
    await find(`"${root}" -type f -mtime 1`, [newer]);
    await find(`"${root}" -type f -mtime +1`, [older]);
    await find(`"${root}" -type f -mtime -2`, [newer]);
    await find(`"${root}" -type f -mtime +65536`, []);
    await find('/etc/fstab -mtime 0', []);
    await command(`touch -t 202403021300.00 "${newer}"`, prompt);
    await find(`"${root}" -type f -mtime 0`, [newer]);
    await command(`touch -t 202403031300.00 "${newer}"`, prompt);
    await find(`"${root}" -type f -mtime -0`, [newer]);
    await command(`find "${root}" -mtime 1 -mtime 2`, 'usage: find');
    await command('echo $?', '\r\n1\r\n');
  } finally {
    await command('date ' + stamp, prompt);
  }
  for (const size of ['+', '1k', '4294967296c', '"1 2"', '1 -size 2']) {
    await command(`find "${root}" -size ${size}`, 'usage: find');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('write /tmp/find-size-ram abc', prompt);
  await find('/tmp -name find-size-ram -size 5c', ['/tmp/find-size-ram']);
  await find('/ -name find-size-ram', ['/tmp/find-size-ram']);
  await find('/ -xdev -name find-size-ram', []);
  await find('-x /tmp -name find-size-ram', ['/tmp/find-size-ram']);
  await command('rm /tmp/find-size-ram', prompt);
  await find(`"${root}" -mindepth 2 -maxdepth 1`, []);
  for (const depth of ['-1', '"1 2"', '65536']) {
    await command(`find "${root}" -maxdepth ${depth}`, 'usage: find');
    await command('echo $?', '\r\n1\r\n');
  }
  const list = 'find /usr/src/ports/extra /usr/src/ports/games -type f';
  const paths = (await command(list, prompt)).split('\r\n').slice(1, -1);
  for (const [options, end] of [['', '\r\n'], [' -print0', '\0']]) {
    const input = Buffer.from(paths.join(end) + end, 'latin1');
    assert.ok(input.length > 512);
    const sum = execFileSync('cksum', { input, encoding: 'utf8' }).trim();
    await command(`${list}${options} > /usr/find-output`, prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cksum /usr/find-output', `\r\n${sum} /usr/find-output\r\n`);
  }
  await command('rm /usr/find-output', prompt);
  await command(`rm "${root}/one/local"`, prompt);
  await command(`rm "${root}/one/two/leaf"`, prompt);
  for (const name of [root + '/one/two', root + '/one', root]) {
    await command(`rmdir "${name}"`, prompt);
  }
  console.log('Passed: find depth limits count from the starting path across root files and the CF spool.');
  console.log('Passed: find visits multiple roots in order, defaults to the working directory, and continues after a missing root.');
  console.log('Passed: find -path matches absolute paths and combines with basename and type filters.');
  console.log('Passed: find compares byte and block counts across root, source, RAM and spool files.');
  console.log('Passed: redirected find keeps pathname order and both terminator formats across buffered writes.');
}

async function checkRemoveOperands(command) {
  await command('mkdir -p "/spool/remove dir/child" /spool/remove-empty', prompt);
  await command('write "/spool/remove dir/keep me" first file', prompt);
  await command('write /spool/remove-other second file', prompt);
  await command('rm /spool/remove-other ""', 'usage: rm');
  await command('test -f /spool/remove-other', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm /spool/remove-missing /spool/remove-other', 'No such file');
  await command('echo $?', '\r\n1\r\n');
  await command('test -f /spool/remove-other', prompt);
  await command('echo $?', '\r\n1\r\n');
  const removed = await command('rm -fv /spool/remove-missing "/spool/remove dir/keep me"',
    '\r\n/spool/remove dir/keep me\r\n');
  assert.doesNotMatch(removed, /\r\n\/spool\/remove-missing\r\n/);
  await command('echo $?', '\r\n0\r\n');
  const readOnly = await command('rm -v /etc/fstab', 'Read-only, bad path, or full');
  assert.doesNotMatch(readOnly, /\r\n\/etc\/fstab\r\n/);
  await command('echo $?', '\r\n1\r\n');
  await command('rm -f "/spool/remove dir"', 'Read-only, bad path, or full');
  await command('echo $?', '\r\n1\r\n');
  await command('rmdir "/spool/remove dir" /spool/remove-empty', 'Read-only, bad path, or full');
  await command('echo $?', '\r\n1\r\n');
  await command('test -d /spool/remove-empty', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('rmdir "/spool/remove dir/child" "/spool/remove dir"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cd /spool', prompt);
  await command('mkdir -p "empty family/one/two" "other family/one"', prompt);
  await command('rmdir -p -- "empty family//one/two///" "other family/one"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('test ! -e "empty family" && test ! -e "other family"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('mkdir -p remove-parent/child/leaf', prompt);
  await command('write remove-parent/keep retain this file', prompt);
  await command('rmdir -p remove-parent/child/leaf', 'Read-only, bad path, or full');
  await command('echo $?', '\r\n1\r\n');
  await command('test ! -e remove-parent/child && test -f remove-parent/keep', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm remove-parent/keep', prompt);
  await command('rmdir remove-parent/.', 'Read-only, bad path, or full');
  await command('test -d remove-parent', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rmdir remove-parent', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('write -remove-now sample', prompt);
  await command('rm -f -- -remove-now', prompt);
  await command('test -e ./-remove-now', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('write -f source bytes', prompt);
  await command('write force-target original bytes', prompt);
  await command('cp -f -- -f force-copy', prompt);
  await command('mv -f force-copy force-target', prompt);
  await command('cat force-target', '\r\nsource bytes\r\n');
  await command('cat force-copy', 'No such file');
  await command('rm -- -f force-target', prompt);
  await command('write /spool/whole remove old spelling', prompt);
  await command('mv /spool/whole "/spool/whole name"', prompt);
  await command('rm /spool/whole name', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm -f', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cd /root', prompt);
  await command('mkdir -p "/spool/rm tree/one/two" /tmp/rm-tree/one', prompt);
  await command('write "/spool/rm tree/one/two/leaf" CF bytes', prompt);
  await command('write "/spool/rm tree/one/top file" second CF file', prompt);
  await command('write /tmp/rm-tree/one/leaf RAM bytes', prompt);
  await command('write /spool/rm-keep preserve this file', prompt);
  await command('rm -rf "/spool/rm tree/."', 'Read-only, bad path, or full');
  await command('rm -rf "/spool/rm tree/one/..//"', 'Read-only, bad path, or full');
  await command('rm -rf /spool', 'Read-only, bad path, or full');
  await command('cat "/spool/rm tree/one/two/leaf"', '\r\nCF bytes\r\n');
  const treePaths = await command('rm -Rfv /spool/rm-missing "/spool/rm tree" /tmp/rm-tree/',
    '\r\n/tmp/rm-tree/one/leaf\r\n/tmp/rm-tree/one\r\n/tmp/rm-tree\r\n');
  assert.match(treePaths, /\r\n\/spool\/rm tree\/one\/two\/leaf\r\n\/spool\/rm tree\/one\/two\r\n/);
  await command('echo $?', '\r\n0\r\n');
  await command('test -e "/spool/rm tree" -o -e /tmp/rm-tree', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('cat /spool/rm-keep', '\r\npreserve this file\r\n');
  await command('rm /spool/rm-keep', prompt);
  console.log('Passed: rm and rmdir handle several paths, preserve literal names, and keep errors for directories and read-only files.');
  console.log('Passed: rmdir -p removes empty ancestors, stops at a nonempty directory and handles repeated slashes.');
  await command('head -c 1 /spool/no-diagnostic-file > /spool/diagnostic-out', 'No such file');
  await command('echo $?', '\r\n1\r\n');
  await command('test ! -s /spool/diagnostic-out && echo clean', '\r\nclean\r\n');
  await command('exec 3> /spool/diagnostic-error', prompt);
  await command('rmdir /spool/no-diagnostic-dir 2>&3', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('exec 3>&-', prompt);
  await command('cat /spool/diagnostic-error', '\r\nRead-only, bad path, or full\r\n');
  await command('rm /spool/diagnostic-out /spool/diagnostic-error', prompt);
  console.log('Passed: file diagnostics follow stderr redirection and keep stdout clean.');
}

async function checkCompoundTest(command) {
  const cases = [
    ['test yes -o "" -a ""', 0],
    ['test \\( yes -o "" \\) -a ""', 1],
    ['[ -r /etc/fstab -a 8 -gt 7 ]', 0],
    ['[ -w /tmp -a -w /spool -a -w /root ]', 0],
    ['test -w /dev/null -a -w /dev/tty', 0],
    ['test -w /etc/fstab -o -w /home/guest', 1],
    ['test -w /spool/uncreated-test-file', 1],
    ['test -x / -a -x /etc -a -x /spool', 0],
    ['[ -x /usr/src -a ! -x /etc/fstab ]', 0],
    ['test -x /spool/uncreated-test-file', 1],
    ['test ! \\( yes -a "" \\) -a -n ok', 0],
    ['test ! yes -a "" -o -z ""', 0],
    ['test ! yes -a ! ""', 1],
    ['test ! = !', 0],
    ["test abc == abc -a '' '<' abc", 0],
    ["[ ab '<' abc -a z '>' aa ]", 0],
    ["test equal '<' equal", 1],
    ["test 'a b' '>' 'a c'", 1],
    ["test abc '<=' abc", 2],
    ['test -h /etc/fstab', 1],
    ['test ! -L /etc/fstab', 0],
    ['test -n -a', 0],
    ['test ! ")"', 1],
    ['test 65536 -gt 65535 -a 32768 -ge 32768', 0],
    ['[ -2147483648 -lt -2147483647 -a +2147483647 -gt 0 ]', 0],
    ['test -65536 -gt -65537', 0],
    ['test -00000 -eq +00000', 0],
    ['test 65535 -ge 65536 -o -65536 -le -65537', 1],
    ['test x -o 2147483648 -eq 0', 2],
    ['test 0 -lt -2147483649', 2],
    ['test 4294967296 -ne 0', 2],
    ["test '' -eq 0 -o 1 -eq 1", 2],
    ['test 10x -eq 10', 2],
    ['test yes -a', 2],
    ['test \\( yes -o ""', 2],
    ['test \\( \\)', 2],
    ['[ yes -a no', 2],
    ['echo input | test -t 0 -o 7 -eq 7', 0],
  ];
  for (const [line, status] of cases) {
    await command(line, status === 2 ? 'test: invalid expression' : prompt);
    await command('echo $?', '\r\n' + status + '\r\n');
  }
  console.log('Passed: test and brackets combine predicates with precedence, grouping, and syntax checks.');
}

async function checkLoadAverages(serial) {
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const averages = async (name) => {
      const output = await command(name, 'load averages:');
      const values = output.match(/(?:\d\d:\d\d )?up (?:\d+ days?, )?\d{1,2}:\d\d, 1 user, load averages: (\d+\.\d\d) (\d+\.\d\d) (\d+\.\d\d)/);
      assert.ok(values, output);
      return values.slice(1).map(Number);
    };
    assert.deepEqual(await averages('uptime'), [0, 0, 0]);
    const job = await command('spin', 'started PID ');
    const pid = job.match(/started PID (\d+)/)[1];
    let active;
    for (let sample = 0; sample < 16; sample++) {
      await pause(400);
      active = await averages('uptime');
      if (active[0]) break;
    }
    assert.deepEqual(active, [0.08, 0.02, 0.01]);
    assert.deepEqual(await averages('w'), active);
    assert.deepEqual(await averages('top -b'), active);
    await command('stop ' + pid, prompt);
    let stopped;
    for (let sample = 0; sample < 16; sample++) {
      await pause(400);
      stopped = await averages('uptime');
      if (stopped[0] < active[0]) break;
    }
    assert.deepEqual(stopped, [0.07, 0.02, 0.01]);
    await command('kill ' + pid, prompt);
  });
  console.log('Passed: uptime, w, and top format the elapsed time and display load that rises with a runnable worker and decays after stop.');
}

async function checkShellGetopts(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'getopts.sh');
  writeFileSync(source, ['OPTIND=1', 'while getopts a:b OPTION; do',
    'echo "$OPTION=${OPTARG-unset}"', 'done',
    'shift $((OPTIND - 1))', 'echo "rest=$1"', ''].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'getopts.sh', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const set = 'getopts ab: OPTION -ab "two words" file';
    await command('man 1 getopts | head -n 5', 'scan shell command options');
    await command(set, prompt);
    await command('echo "$OPTION:$OPTIND:${OPTARG-unset}"', '\r\na:1:unset\r\n');
    await command('OPTIND=1', prompt);
    await command(set, prompt);
    await command('echo "$OPTION:$OPTIND"', '\r\na:1\r\n');
    await command(set, prompt);
    await command('echo "$OPTION:$OPTIND:$OPTARG"', '\r\nb:3:two words\r\n');
    await command(set, prompt);
    await command('echo "$?:$OPTION:$OPTIND:${OPTARG-unset}"', '\r\n1:?:3:unset\r\n');
    await command('OPTIND=1', prompt);
    const quiet = await command('getopts :b: OPTION -x -b', prompt);
    assert.doesNotMatch(quiet, /illegal option/);
    await command('echo "$?:$OPTION:$OPTIND:$OPTARG"', '\r\n0:?:2:x\r\n');
    await command('getopts :b: OPTION -x -b', prompt);
    await command('echo "$?:$OPTION:$OPTIND:$OPTARG"', '\r\n0:::3:b\r\n');
    await command('OPTIND=1', prompt);
    await command('getopts b: OPTION -b "" -- -b', prompt);
    await command('echo "$OPTION:$OPTIND:${OPTARG-unset}"', '\r\nb:3:\r\n');
    await command('getopts b: OPTION -b "" -- -b', prompt);
    await command('echo "$?:$OPTIND"', '\r\n1:4\r\n');
    const script = await command('sh /spool/getopts.sh -ahello -b tail', prompt);
    assert.match(script, /\r\na=hello\r\nb=unset\r\nrest=tail\r\n/);
    await command('OPTIND=1', prompt);
    await command('getopts a OPTION -x', 'getopts: illegal option');
    await command('echo "$?:$OPTION:$OPTIND:${OPTARG-unset}"', '\r\n0:?:2:unset\r\n');
    await command('getopts a 2INVALID -a', 'usage: getopts');
    await command('echo "$?:$OPTION:$OPTIND"', '\r\n2:?:2\r\n');
    await command('unset OPTIND OPTARG OPTION USER LOGNAME SHELL', prompt);
    await command('OPTION=prev; OPTARG=old', prompt);
    await command('echo "$?:$OPTION:$OPTARG"', '\r\n0:prev:old\r\n');
    await fillShellVariables(command);
    await command('getopts a: OPTION -a word', 'sh: variable table is full');
    await command('echo "$?:$OPTION:$OPTARG:${OPTIND-unset}"', '\r\n1:prev:old:unset\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: getopts scans groups, positional and explicit arguments, and reports both quiet errors and the first operand.');
}

async function fillShellVariables(command) {
  const names = [];
  for (let index = 1; index <= 180; index++) {
    const name = 'FILL' + index;
    const assign = async length => {
      const output = await command(name + '=' + 'x'.repeat(length), prompt);
      if (output.includes('sh: variable table is full')) return false;
      await command('echo $?', '\r\n0\r\n');
      return true;
    };
    if (await assign(145)) {
      names.push(name);
      continue;
    }
    let fit = -1;
    let tooLong = 145;
    while (tooLong - fit > 1) {
      const length = (fit + tooLong) >> 1;
      if (await assign(length)) fit = length;
      else tooLong = length;
    }
    if (fit >= 0) names.push(name);
    return names;
  }
  assert.fail('The shell variable table did not fill');
}

async function checkShellArithmetic(serial) {
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('echo $((2+3*4))', '\r\n14\r\n');
    await command('unset COUNT', prompt);
    await command('COUNT=$(( COUNT + 7 ))', prompt);
    await command('COUNT="$(( $COUNT * (3 + 4) ))"', prompt);
    await command('echo "$COUNT $(($COUNT % 5))"', '\r\n49 4\r\n');
    await command('echo $((-32768)) $((-7 / 3)) $((-7 % 3))', '\r\n-32768 -2 -1\r\n');
    await command('echo $((-32768 % -1))', '\r\n0\r\n');
    await command('false', prompt);
    await command('echo $(( $? + 41 ))', '\r\n42\r\n');
    await command("echo '$((1+2))'", '\r\n$((1+2))\r\n');
    await command('COUNT=word', prompt);
    for (const expression of ['COUNT', '1/0', '-32768/-1', '32767+1', '200*200', '(1+2',
      '1+2z', '('.repeat(13) + '1' + ')'.repeat(13)]) {
      await command('COUNT=$((' + expression + '))', 'sh: invalid arithmetic expansion');
      await command('echo $?', '\r\n2\r\n');
    }
    await command('echo "$COUNT"', '\r\nword\r\n');
    await command('COUNT=$(echo preserved)', prompt);
    await command('echo "$COUNT"', '\r\npreserved\r\n');
  });
  console.log('Passed: shell arithmetic expands through assignments, quotes, and command arguments and rejects overflow, invalid variables, and malformed expressions.');
}

async function checkExpandedShellVars(serial) {
  const clean = readFileSync(disk);
  const script = join(scratch, 'expanded-vars.sh');
  const lines = Array.from({ length: 34 }, (_, index) => `V${index}=locallocallocal`);
  for (const letter of 'ABC') lines.push(`export EXP${letter}=${letter.repeat(103)}`);
  lines.push(`LOCAL=${'D'.repeat(51)}`, 'export LOCAL', 'echo export-status=$?',
    'V0=first V33="last value"', 'echo "first=$V0 last=$V33"',
    'V0=bad invalid', 'echo "rejected=$? unchanged=$V0"', './a.out', 'echo child-status=$?', '');
  writeFileSync(script, lines.join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'expanded-vars.sh', script]);
  const long = join(scratch, 'long-vars.sh');
  const row = '0123456789'.repeat(10);
  writeFileSync(long, [
    'BEFORE=preserved',
    'LARGE="' + Array(7).fill(row).join('\n') + '"',
    'echo "length=${#LARGE}:$BEFORE"',
    'echo "${LARGE#prefix}"', 'echo "trim-status=$?"',
    'export LARGE', 'echo "export-status=$?"',
    'MEDIUM="' + Array(3).fill(row.slice(0, 90)).join('\n') + '"',
    'export MEDIUM', 'sh -c \'echo "child-length=${#MEDIUM}"\'', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'long-vars.sh', long]);
  const wide = join(scratch, 'wide-vars.sh');
  const payload = '\n' + Array(16).fill('0123456789abcdefg'.repeat(9)).join('\n');
  const outputText = payload + payload + '\nend\n';
  writeFileSync(wide, [
    `PAYLOAD='${payload}'`,
    'echo "original=${#PAYLOAD}"',
    'COPY="${PAYLOAD}', 'end"',
    'echo "continued=${#COPY}"',
    'COPY="$PAYLOAD"', 'echo "single=${#COPY}"',
    'COPY="${PAYLOAD}${PAYLOAD}', 'end"', 'echo "combined=${#COPY}"',
    'cat > /spool/long-generated << OUTPUT', '${COPY}', 'OUTPUT',
    'COPY="${PAYLOAD}${PAYLOAD}${PAYLOAD}"', 'echo "overflow=$?:${#COPY}"',
    'OPTIND=$PAYLOAD', 'getopts a OPTION -a', 'echo "option-status=$?"',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'wide-vars.sh', wide]);
  const packed = join(scratch, 'packed-vars.sh');
  const record = Array(15).fill(row + row.slice(0, 10)).join('\n');
  const variables = Array.from({ length: 12 }, (_, index) => 'P' + index);
  writeFileSync(packed, [
    ...variables.map(name => `${name}='${record}'`),
    'getopts x: PICK -x wide', 'echo "full-option:$PICK:$OPTARG:$OPTIND"',
    'export PACKED=visible', `sh -c 'echo "child:$PACKED:\${P0-unset}"'`,
    '(P0=shadow; (echo entered) || echo pressure; echo "inner=$P0")',
    'echo "restored:${#P0}:${#P11}"',
    'unset ' + variables.slice(6).join(' '),
    '(P0=a; (P0=b; echo "second=$P0"); echo "first=$P0")',
    'echo "finish:${#P0}:${P11-unset}"', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'packed-vars.sh', packed]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('unset USER LOGNAME SHELL', prompt);
      await command('write /tmp/env.c int main(void){if(!getenv("EXPC")||getenv("LOCAL")||getenv("V33"))return 9;return 42;}', prompt);
      await command('cc /tmp/env.c', 'bytes of 80286 code');
      const output = await command('sh /spool/expanded-vars.sh', '\r\nchild-status=42\r\n');
      assert.match(output, /environment full\r\nexport-status=1\r\n/);
      assert.match(output, /\r\nfirst=first last=last value\r\n/);
      assert.match(output, /\r\nrejected=2 unchanged=first\r\n/);
      assert.doesNotMatch(output, /variable table is full/);
    });
    for (const ram of ['1M', '8M']) {
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        const multiline = await command('sh /spool/long-vars.sh', '\r\nchild-length=272\r\n');
        assert.match(multiline, /\r\nlength=706:preserved\r\n/);
        assert.match(multiline, /\r\ntrim-status=2\r\n/);
        assert.match(multiline, /\r\nexport-status=1\r\n/);
        if (ram === '8M') {
          await command('write /tmp/keep.c int main(void){return 42;}', prompt);
          await command('cc /tmp/keep.c', 'bytes of 80286 code');
          const output = await command('sh /spool/wide-vars.sh', prompt);
          assert.match(output, new RegExp(`original=${payload.length}\\r\\ncontinued=${payload.length + 4}\\r\\nsingle=${payload.length}\\r\\n`));
          assert.ok(output.includes(`\r\ncombined=${outputText.length - 1}\r\n`), output);
          assert.ok(output.includes(`\r\noverflow=2:${outputText.length - 1}\r\n`), output);
          assert.ok(output.includes('\r\noption-status=2\r\n'), output);
          const generated = await command('uuencode /spool/long-generated GENERATED.TXT', '\r\nend\r\n');
          assert.deepEqual(decodeUu(generated, 'GENERATED.TXT'), Buffer.from(outputText));
          await command('./a.out', prompt);
          await command('echo $?', '\r\n42\r\n');
          const packedOutput = await command('sh /spool/packed-vars.sh', prompt);
          for (const line of ['full-option:x:wide:3', 'child:visible:unset', 'sh: no room for shell state',
            'pressure', 'inner=shadow', `restored:${record.length}:${record.length}`, 'second=b',
            'first=a', `finish:${record.length}:unset`]) {
            assert.ok(packedOutput.includes(`\r\n${line}\r\n`), packedOutput);
          }
          assert.doesNotMatch(packedOutput, /\r\nentered\r\n|protection fault|variable table is full/);
        }
        const name = 'VALUE_' + 'X'.repeat(124);
        const value = 'a'.repeat(122);
        await command('write /tmp/env-line ' + value, prompt);
        await command('read ' + name + ' < /tmp/env-line', prompt);
        await command('echo "$?:${#' + name + '}"', '\r\n0:122\r\n');
        await command('AFTER=present', prompt);
        await command('export ' + name, prompt);
        await command('export', '\r\n' + name + '=' + value + '\r\n');
        await command('printenv ' + name, '\r\n' + value + '\r\n');
        await command('sh -c \'echo ${#' + name + '}\'', '\r\n122\r\n');
        await command('write /tmp/envlen.c int main(int argc,char **argv){char *v=getenv(argv[1]);return v&&strlen(v)==122?47:9;}', prompt);
        await command('cc -o /tmp/envlen /tmp/envlen.c', 'cc: wrote /tmp/envlen');
        await command('/tmp/envlen ' + name, prompt);
        await command('echo $?', '\r\n47\r\n');
        await command('unset ' + name, prompt);
        await command('echo "${#' + name + '}:$AFTER"', '\r\n0:present\r\n');
        if (ram === '8M') {
          await command('unset USER LOGNAME SHELL AFTER', prompt);
          for (let n = 0; n < 27; n++) {
            await command('V' + String(n).padStart(2, '0') + '=' + 'x'.repeat(140), prompt);
          }
          await command('OPTION=prev OPTARG=prior', prompt);
          await fillShellVariables(command);
          await command('getopts a: OPTION -a ' + 'y'.repeat(130), 'sh: variable table is full');
          await command('echo "$?:$OPTION:$OPTARG:${#V26}"', '\r\n1:prev:prior:140\r\n');
        }
      }, 10000, ram);
    }
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: scripts keep a larger local variable table, assign several names, and enforce the original export budget.');
  console.log('Passed: the shell expands 4.8 KiB variables without disturbing a compiled executable.');
  console.log('Passed: near-full extended variable tables survive getopts, child shells, and failed nested snapshots.');
  console.log('Passed: a 256-byte variable record survives export, nested shells, and native getenv in both variable tables.');
}

async function checkBrowseRename(guest, expect, command) {
  await command('mkdir /spool/rename-dir', prompt);
  await command('write /spool/rename-dir/original original contents', prompt);
  await command('write /spool/rename-dir/keep keeper contents', prompt);
  await command('browse /spool/rename-dir', '> original', false);
  guest.stdin.write('nkeep\r');
  await expect('Cannot rename: check the name and destination', false);
  guest.stdin.write('nnew file\r');
  await expect('Renamed', false);
  await expect('> new file', false);
  guest.stdin.write('mnew directory\r');
  await expect('Created directory', false);
  await expect('new directory/', false);
  guest.stdin.write('q');
  await expect(prompt);
  await command('cat /spool/rename-dir/keep', '\r\nkeeper contents\r\n');
  await command('cat /spool/rename-dir/new file', '\r\noriginal contents\r\n');
  await command('cat /spool/rename-dir/original', 'No such file');
  await command('rm "/spool/rename-dir/new file" ""', 'usage: rm');
  await command('cat /spool/rename-dir/new file', '\r\noriginal contents\r\n');
  await command('rm "/spool/rename-dir/new file"', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm /spool/rename-dir/keep', prompt);
  await command("rmdir '/spool/rename-dir/new directory'", prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rmdir /spool/rename-dir', prompt);
  console.log('Passed: the CF browser creates directories and renames files with spaces, and rm and rmdir accept quoted paths.');
}

async function checkCrossGroupMove(serial) {
  const clean = readFileSync(disk);
  const from = '/spool/move-source';
  const to = directories ? '/spool/dest/move-target' : '/spool/move-target';
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command(`write ${from} source-content`, prompt);
    if (directories) await command('mkdir /spool/dest', prompt);
    await command(`write ${to} target-content`, prompt);
  });
  const previous = readFileSync(disk);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const program = [
      'int main(void){char b[1];',
      `int src=open("${from}",0),dst=open("${to}",0);`,
      `if(src<0 || dst<0 || rename("${from}","${to}")) return 1;`,
      "if(read(src,b,1)!=1 || b[0]!='s' || read(dst,b,1)!=1 || b[0]!='t') return 2;",
      `if(open("${from}",0)!=-1) return 3;`,
      `src=open("${to}",0); if(src<0 || read(src,b,1)!=1 || b[0]!='s') return 4;`,
      'return 0;}',
    ];
    for (const [index, line] of program.entries()) {
      await command((index ? 'append' : 'write') + ' /root/move.c ' + line, prompt);
    }
    await command('cc /root/move.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(`cat ${to}`, '\r\nsource-content\r\n');
  });

  const completed = readFileSync(disk);
  const partitionStart = completed.readUInt32LE(454);
  const offset = (lba) => (partitionStart + lba) * sectorBytes;
  const sector = (image, lba) => image.subarray(offset(lba), offset(lba + 1));
  const committedBanks = [0, 1].map((group) => {
    const base = spoolLba + group * groupSectors;
    const changed = [base, base + 1].filter((lba) =>
      !sector(completed, lba).equals(sector(previous, lba)));
    assert.equal(changed.length, 1);
    return changed[0];
  });
  const intent = Buffer.alloc(sectorBytes);
  moveMagic.copy(intent);
  for (const [index, bank] of committedBanks.entries()) {
    const prepared = sector(completed, moveLba + 1 + index);
    assert.deepEqual(prepared, sector(completed, bank));
    intent.writeUInt16LE(bank, 18 + index * 2);
    intent.writeUInt16LE(checksumWords(prepared), 22 + index * 2);
  }
  intent.writeUInt16LE(checksumWords(intent), moveChecksumOffset);
  assert.ok(sector(completed, moveLba).every((byte) => byte === 0));

  const torn = Buffer.from(intent);
  torn[moveChecksumOffset] ^= 1;
  for (const [header, applied] of [[torn, 0], [intent, 0], [intent, 1], [intent, 2]]) {
    const image = Buffer.from(previous);
    header.copy(image, offset(moveLba));
    for (const [index, bank] of committedBanks.entries()) {
      const prepared = sector(completed, moveLba + 1 + index);
      prepared.copy(image, offset(moveLba + 1 + index));
      if (index < applied) prepared.copy(image, offset(bank));
    }
    writeFileSync(disk, image);
    const pending = header === intent;
    if (pending) {
      const offline = spawnSync(process.execPath, ['tools/cfspool.mjs', 'ls', disk]);
      assert.equal(offline.status, 1);
      assert.match(offline.stderr.toString(), /recover a pending spool rename/);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command(`cat ${from}`, pending ? 'No such file' : '\r\nsource-content\r\n');
      await command(`cat ${to}`, pending ? '\r\nsource-content\r\n' : '\r\ntarget-content\r\n');
    });
    if (pending) {
      const recovered = readFileSync(disk);
      assert.ok(sector(recovered, moveLba).every((byte) => byte === 0));
      for (const bank of committedBanks) {
        assert.deepEqual(sector(recovered, bank), sector(completed, bank));
      }
    }
  }

  const damaged = Buffer.from(previous);
  intent.copy(damaged, offset(moveLba));
  sector(completed, moveLba + 1).copy(damaged, offset(moveLba + 1));
  sector(completed, moveLba + 2).copy(damaged, offset(moveLba + 2));
  damaged[offset(moveLba + 2) + 60] ^= 1;
  writeFileSync(disk, damaged);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('dmesg', 'CF spool move recovery failed');
    await command(`cat ${from}`, 'No such file');
  });
  const rejected = readFileSync(disk);
  for (const bank of committedBanks) {
    assert.deepEqual(sector(rejected, bank), sector(previous, bank));
  }
  writeFileSync(disk, clean);
  console.log('Passed: cross-group rename preserved open files and recovered both names after interrupted bank writes.');
}

async function checkRamRename(command) {
  const source = '/spool/rename.c';
  const lines = [
    'int main(void){char b[1]; int old,newfd;',
    'if(chdir("/tmp")) return 1;',
    'old=open("before",0); newfd=open("after",0);',
    'if(old<0 || newfd<0 || rename("before","after")) return 2;',
    "if(read(old,b,1)!=1 || b[0]!='B' || read(newfd,b,1)!=1 || b[0]!='A') return 3;",
    'if(open("before",0)!=-1 || rename("after","./after")) return 4;',
    'if(rename("after/","new")!=-1 || rename("after","missing/new")!=-1) return 5;',
    'if(rename("after","/root/new")!=-1 || rename("after","/etc/passwd")!=-1) return 6;',
    'if(rename("after","new") || open("after",0)!=-1) return 7;',
    'old=open("new",0); if(old<0 || read(old,b,1)!=1 || b[0]!=66) return 8;',
    'return unlink("new");}',
  ];
  await command('write /tmp/before Before', prompt);
  await command('write /tmp/after After', prompt);
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('test -f /tmp/new', prompt);
  await command('echo $?', '\r\n1\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native RAM rename preserves both open files and rejects bad destinations.');
}

async function checkExecl(command) {
  const sources = [
    ['/spool/exec-child.c', [
      'int main(int argc,char **argv){char b[1]; int f;',
      'if(argc!=3 || strcmp(argv[0],"replaced") || strcmp(argv[1],"payload") || argv[2][0]) return 50;',
      'if(read(3,b,1)!=1 || b[0]!=99 || read(0,b,1)!=1 || b[0]!=89) return 51;',
      'f=open("exec-data",0); if(f!=4 || read(f,b,1)!=1 || b[0]!=97) return 52;',
      'puts("execl replaced process"); return 42;}',
    ]],
    ['/spool/exec-parent.c', [
      'int main(int argc,char **argv){char b[1]; int f;',
      'if(argc!=2 || chdir("/tmp")) return 30;',
      'f=open("exec-data",0); if(f!=3 || read(f,b,1)!=1 || b[0]!=97) return 31;',
      'if(read(0,b,1)!=1 || b[0]!=88) return 32;',
      'if(execl("missing","bad",0)!=-1 || execl("exec-data","bad",0)!=-1) return 33;',
      'if(read(f,b,1)!=1 || b[0]!=98) return 34;',
      'return execl(argv[1],"replaced","payload","",0);}',
    ]],
  ];
  for (const [file, lines] of sources) {
    for (const [index, line] of lines.entries()) {
      await command((index ? 'append ' : 'write ') + file + ' ' + line, prompt);
    }
  }
  await command('write /tmp/exec-data abcdef', prompt);
  await command('write /spool/exec-input XYZ', prompt);
  await command('cc -o /spool/exec-parent /spool/exec-parent.c', 'cc: wrote /spool/exec-parent');
  for (const path of ['/spool/exec-child', '/tmp/exec-child']) {
    await command(`cc -o ${path} /spool/exec-child.c`, 'cc: wrote ' + path);
  }
  await command('/spool/exec-parent /spool/exec-child < /spool/exec-input', '\r\nexecl replaced process\r\n');
  await command('echo $?', '\r\n42\r\n');
  await command('echo XYZ | /spool/exec-parent exec-child', '\r\nexecl replaced process\r\n');
  await command('echo $?', '\r\n42\r\n');
  await command('man 3 execl | cat', 'execl - replace a running native program');
  for (const file of [...sources.map(([path]) => path), '/tmp/exec-data', '/tmp/exec-child',
    '/spool/exec-input', '/spool/exec-parent', '/spool/exec-child']) {
    await command('rm ' + file, prompt);
  }
  console.log('Passed: execl replaces a process from RAM or CF and preserves descriptors, input and cwd.');
}

async function checkExecArgumentBounds(command) {
  const source = '/spool/exec-bounds.c';
  const child = '/spool/exec-bounds-child';
  await command('write ' + child + '.c int main(int argc,char **argv){', prompt);
  await command('append ' + child + '.c if(argc!=1 || strlen(argv[0])!=319 || argv[0][318]!=90) return 11;', prompt);
  await command('append ' + child + '.c return 49;}', prompt);
  await command('cc -o ' + child + ' ' + child + '.c', 'cc: wrote ' + child);
  const lines = [
    'int main(void){char data[321]; char *args[2];',
    'memset(data,65,320); data[320]=0; args[0]=data; args[1]=0;',
    'if(execv("' + child + '",args)!=-1) return 12;',
    'data[318]=90; data[319]=0; return execv("' + child + '",args);}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n49\r\n');
  await command('rm ' + source + ' ' + child + '.c ' + child, prompt);
  console.log('Passed: execv accepts exactly 320 argument bytes and preserves the caller after an oversized attempt.');
}

async function checkExecv(command) {
  const parent = '/spool/exec-vector';
  const child = '/spool/exec-vector-child';
  const custom = '/spool/exec-vector-custom';
  const search = '/spool/exec-search';
  for (const [path, lines] of [
    [parent, [
      'int main(int count,char **args){int zero[1]; int cut=count-3;',
      'zero[0]=0; if(execv(args[1],zero)!=-1 || execv("missing",args)!=-1) return 31;',
      'if(getchar()!=88 || chdir("/tmp")) return 32;',
      'if(count==4) return execv(args[1],args+cut); return execv(args[1],args);}',
    ]],
    [child, [
      'int main(int argc,char **argv){int fd;',
      'if((argc!=3 && argc!=5) || strcmp(argv[argc-2],"payload") || argv[argc-1][0]) return 51;',
      'fd=open("vector-data",0); if(fd<0 || getchar()!=89) return 52;',
      'puts("execv replaced process"); return 43;}',
    ]],
    [custom, [
      'int launch(char *file){char *argv[18]; char data[8]; int i=1;',
      'if(sizeof(argv)!=36) return 33;',
      'for(i=0;i<17;i++) argv[i]="too many"; argv[17]=0;',
      'if(execv(file,argv)!=-1) return 34;',
      'memcpy(data,"payload",8); i=1; argv[0]="manual"; argv[i]=data;',
      'argv[2]=""; argv[3]=0; if(strcmp(argv[i],"payload") || *argv[0]!=109) return 35;',
      'return execv(file,argv);}',
      'int main(int argc,char **argv){if(getchar()!=88 || chdir("/tmp")) return 32;',
      'return launch(argv[1]);}',
    ]],
    [search, [
      '#include <unistd.h>',
      'int main(count,args) int count; char **args; {',
      'if(execvp("",args)!=-1 || execvp("missing",args)!=-1) return 31;',
      'if(getchar()!=88 || chdir("/tmp")) return 32;',
      'if(execvp(args[1],args+1)==-1) return 35; return 36;}',
    ]],
  ]) {
    for (const [index, line] of lines.entries()) {
      await command((index ? 'append ' : 'write ') + path + '.c ' + line, prompt);
    }
    await command(`cc -o ${path} ${path}.c`, 'cc: wrote ' + path);
  }
  await command('write /tmp/vector-data test', prompt);
  for (const extra of ['', 'preserve ']) {
    await command(`echo XYZ | ${parent} ${child} ${extra}payload ''`, '\r\nexecv replaced process\r\n');
    await command('echo $?', '\r\n43\r\n');
  }
  await command(`echo XYZ | ${custom} ${child}`, '\r\nexecv replaced process\r\n');
  await command('echo $?', '\r\n43\r\n');
  const local = '/tmp/exec-vector-child';
  await command(`write ${local} invalid executable`, prompt);
  await command(`export PATH=/tmp:/spool/${'x'.repeat(55)}:/spool/`, prompt);
  await command(`echo XYZ | ${search} exec-vector-child payload ''`, '\r\nexecv replaced process\r\n');
  await command('echo $?', '\r\n43\r\n');
  await command(`rm ${local}`, prompt);
  await command(`cc -o ${local} ${child}.c`, 'cc: wrote ' + local);
  await command("export PATH=''", prompt);
  for (const name of ['exec-vector-child', './exec-vector-child', child]) {
    await command(`echo XYZ | ${search} ${name} payload ''`, '\r\nexecv replaced process\r\n');
    await command('echo $?', '\r\n43\r\n');
  }
  await command(`echo XYZ | ${search} ./missing payload ''`, prompt);
  await command('echo $?', '\r\n35\r\n');
  await command('unset PATH', prompt);
  await command('man 3 execv | cat', 'execv - replace a process from an argument vector');
  for (const path of [parent, child, custom, search, parent + '.c', child + '.c', custom + '.c', search + '.c', local, '/tmp/vector-data']) {
    await command('rm ' + path, prompt);
  }
  console.log('Passed: execv preserves argv, cwd and stdin. execvp searches PATH, skips invalid files and accepts explicit paths.');
}

async function checkShellSearchPath(command) {
  await command('mkdir -p "/spool/path-lab/tools dir"', prompt);
  await command('write /spool/path-lab/probe.c int main(void){return 57;}', prompt);
  await command('cc -o "/spool/path-lab/tools dir/probe" /spool/path-lab/probe.c', 'cc: wrote /spool/path-lab/tools dir/probe');
  await command('cd /spool/path-lab', prompt);
  await command('export PATH="missing::tools dir"', prompt);
  await command('which probe', '\r\ntools dir/probe\r\n');
  await command('which echo "tools dir/probe"', '\r\n/bin/echo\r\ntools dir/probe\r\n');
  await command('command -V jobs probe', '\r\njobs: shell built-in\r\nprobe is tools dir/probe\r\n');
  await command('type jobs probe type',
    '\r\njobs: shell built-in\r\nprobe is tools dir/probe\r\ntype: shell built-in\r\n');
  await command('type absent "tools dir/probe" /bin/echo',
    '\r\nabsent: not found\r\ntools dir/probe is tools dir/probe\r\n/bin/echo: shell built-in\r\n');
  await command('echo $?', '\r\n1\r\n');
  await command('type', prompt);
  await command('echo $?', '\r\n0\r\n');
  const missing = await command('command -v absent /bin/echo', '\r\n/bin/echo\r\n');
  assert.doesNotMatch(missing, /\r\n(?:absent|Command not found)\r\n/);
  await command('echo $?', '\r\n1\r\n');
  await command('command -pv -- cc /bin/echo', '\r\n/usr/bin/cc\r\n/bin/echo\r\n');
  await command('command -Vp jobs', '\r\njobs: shell built-in\r\n');
  const standardMiss = await command('command -v -p probe', prompt);
  assert.doesNotMatch(standardMiss, /tools dir|Command not found/);
  await command('echo $?', '\r\n1\r\n');
  await command('command -p probe', 'sh: command not found');
  await command('echo $?', '\r\n127\r\n');
  await command('command -p "tools dir/probe"', prompt);
  await command('echo $?', '\r\n57\r\n');
  await command('command -p "echo" standard tool | cat', '\r\nstandard tool\r\n');
  await command('which /spool/path-lab/probe.c probe', '\r\nCommand not found\r\ntools dir/probe\r\n');
  await command('echo $?', '\r\n1\r\n');
  await command('probe', prompt);
  await command('echo $?', '\r\n57\r\n');
  await command('write probe.c int main(void){return 58;}', prompt);
  await command('cc -o probe probe.c', 'cc: wrote probe');
  await command('command -v ./probe', '\r\n./probe\r\n');
  await command('PATH="tools dir:missing:"', prompt);
  await command('which -a probe', '\r\ntools dir/probe\r\nprobe\r\n');
  await command('which -a ./probe', '\r\n./probe\r\n');
  const quietHit = await command('which -as absent probe', prompt);
  assert.doesNotMatch(quietHit, /tools dir|Command not found/);
  await command('echo $?', '\r\n0\r\n');
  const quiet = await command('which -s missing /missing', prompt);
  assert.doesNotMatch(quiet, /Command not found/);
  await command('echo $?', '\r\n1\r\n');
  await command('which -s jobs', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('chmod -x "tools dir/probe"', prompt);
  const executableOnly = await command('which -a probe', '\r\nprobe\r\n');
  assert.doesNotMatch(executableOnly, /tools dir/);
  await command('chmod +x "tools dir/probe"', prompt);
  await command('man 1 which | grep -F "WHICH(1)"', 'WHICH(1)');
  for (const path of ['', ':tools dir', 'missing:']) {
    await command(`PATH="${path}"`, prompt);
    await command('which probe', '\r\nprobe\r\n');
    await command('probe', prompt);
    await command('echo $?', '\r\n58\r\n');
  }
  await command('PATH="tools dir:"', prompt);
  await command('probe', prompt);
  await command('echo $?', '\r\n57\r\n');
  await command('PATH=' + 'x'.repeat(64), 'usage: export PATH=');
  await command('probe', prompt);
  await command('echo $?', '\r\n57\r\n');
  await command('unset PATH', prompt);
  await command('probe', 'sh: command not found');
  await command('rm "tools dir/probe" probe probe.c', prompt);
  await command('rmdir "tools dir"', prompt);
  await command('cd /root', prompt);
  await command('rmdir /spool/path-lab', prompt);
  console.log('Passed: which and command query explicit and searched programs, handle several operands, and preserve lookup status.');
}

async function checkConfigureProbe(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'configure');
  const site = join(scratch, 'config.site');
  writeFileSync(site, 'CC=cc\nPATH=/missing\n');
  writeFileSync(source, [
    '#!/bin/sh',
    '. /spool/config.site || exit 5',
    'if command -p -v "$CC" > compiler; then',
    "cat >conftest.c <<'EOF'",
    'int main(void) { return 0; }',
    'EOF',
    'command -p "$CC" -o conftest conftest.c || exit 1',
    './conftest || exit 2',
    'command -p echo HAVE_CC=1 > config.mk',
    'else',
    'exit 3',
    'fi',
    'test "$PATH" = /missing',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'config.site', site]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'configure', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    const configured = await command('./configure', 'cc: wrote conftest');
    assert.doesNotMatch(configured, /sh:/);
    await command('echo $?', '\r\n0\r\n');
    await command('cat compiler', '\r\n/usr/bin/cc\r\n');
    await command('cat config.mk', '\r\nHAVE_CC=1\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: a configure script reads config.site and runs the standard compiler with a restricted PATH.');
}

async function checkDotCommand(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'settings');
  writeFileSync(source, [
    'set -- argument',
    'false',
    'if test "$1" = argument; then',
    'CONFIG=loaded',
    'else',
    'return 4',
    'fi',
    'cd /spool',
    'set -u',
    'return 7',
    'echo unreachable',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'settings conf', source]);
  for (const [name, lines] of [
    ['dot-parent', [
      'set -- original more',
      '. /spool/dot-child "new word" ""',
      'echo "parent:$?:$0:$#:$1:$MESSAGE"',
      '. /spool/dot-leaf 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15',
      'echo "restored:$?:$#:$1"',
      '. /spool/dot-child 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16',
      'echo "invalid:$?:$#:$1"',
    ]],
    ['dot-child', [
      'echo "child:$0:$#:[$1]:[$2]"',
      '. /spool/dot-leaf nested',
      'echo "after:$?:$#:[$1]:[$2]"',
      'shift',
      'set -- changed',
      'MESSAGE=shared',
      'return 17',
    ]],
    ['dot-leaf', ['echo "leaf:$0:$#:$1"', 'if test "$#" = 15; then echo "${10}:${15}"; fi', 'return 5']],
  ]) {
    const fixture = join(scratch, name);
    writeFileSync(fixture, lines.join('\n') + '\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, fixture]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('set -e', prompt);
    await command('PATH=/spool', prompt);
    const result = await command('. "settings conf" || echo "source=$?"', '\r\nsource=7\r\n');
    assert.doesNotMatch(result, /unreachable/);
    await command('echo "$CONFIG $1 $PWD"', '\r\nloaded argument /spool\r\n');
    await command('echo "$-"', '\r\neu\r\n');
    await command('set +eu', prompt);
    await command('write /tmp/settings LOCAL=ram', prompt);
    await command('cd /tmp', prompt);
    await command('PATH=/missing', prompt);
    await command('. settings ; echo "$LOCAL"', '\r\nram\r\n');
    await command('. ./settings', prompt);
    await command('return', 'return: outside a script');
    await command('echo $?', '\r\n1\r\n');
    await command('sh /spool/dot-parent',
      '\r\nchild:/spool/dot-parent:2:[new word]:[]\r\nleaf:/spool/dot-parent:1:nested\r\n' +
      'after:5:2:[new word]:[]\r\nparent:17:/spool/dot-parent:2:original:shared\r\n' +
      'leaf:/spool/dot-parent:15:1\r\n10:15\r\nrestored:5:2:original\r\n' +
      'sh: bad argument list\r\ninvalid:2:2:original\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: dot reads scripts from PATH and RAM, shares shell variables, scopes explicit arguments, and returns the requested status.');
}

async function checkPathScripts(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['path-tool', ['#!/bin/sh',
      ...Array.from({ length: 120 }, () => '# Padding beyond the small executable buffer.'),
      'echo "tool $0 [$1] [$2] export=$PUBLIC local=$PRIVATE"',
      'PUBLIC=changed', 'exit 19', '']],
    ['path-parent', ['export PUBLIC=parent', 'PRIVATE=kept',
      'tool "from parent" "" || echo "child=$?"',
      '/spool/path-bin/tool explicit same || echo "explicit=$?"',
      'echo "parent export=$PUBLIC local=$PRIVATE"', '']],
  ];
  try {
    for (const [name, lines] of sources) {
      const source = join(scratch, name);
      writeFileSync(source, lines.join('\n'));
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('mkdir /spool/path-first', prompt);
      await command('mkdir /spool/path-bin', prompt);
      await command('write /spool/path-first/tool ordinary text', prompt);
      await command('cp /spool/path-tool /spool/path-bin/tool', prompt);
      await command('chmod +x /spool/path-first/tool /spool/path-bin/tool', prompt);
      await command('export PATH=/spool/path-first:/spool/path-bin:/bin:/usr/bin', prompt);
      await command('which tool', '\r\n/spool/path-bin/tool\r\n');
      await command('command -v tool', '\r\n/spool/path-bin/tool\r\n');
      await command('type tool', '\r\ntool is /spool/path-bin/tool\r\n');
      await command('command tool "top level" "" > /spool/path-result', prompt);
      await command('echo $?', '\r\n19\r\n');
      await command('cat /spool/path-result', '\r\ntool /spool/path-bin/tool [top level] [] export= local=\r\n');
      await command('sh /spool/path-parent',
        '\r\ntool /spool/path-bin/tool [from parent] [] export=parent local=\r\nchild=19\r\n' +
        'tool /spool/path-bin/tool [explicit] [same] export=parent local=\r\nexplicit=19\r\n' +
        'parent export=parent local=kept\r\n');
      await command('chmod -x /spool/path-bin/tool', prompt);
      await command('tool denied', '\r\nsh: command not found\r\n');
      await command('echo $?', '\r\n127\r\n');
      await command('command -v tool', prompt);
      await command('echo $?', '\r\n1\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: PATH discovers shell scripts, preserves argument words and parent state, and skips scripts with execution disabled.');
}

async function checkNestedScripts(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'source-frame');
  for (const [name, lines] of [
    ['outer.sh', [
      'set -- parent',
      'for value in one two; do',
      'if true; then',
      'case "$value" in',
      '*) . /spool/middle.sh || echo "ret=$? value=$value arg=$1" ;;',
      'esac',
      'else',
      'echo unreachable',
      'fi',
      'done',
      ...Array.from({length: 12}, () => '# padding crosses a source block'),
      'echo "outside=$NESTED"',
    ]],
    ['middle.sh', [
      'LOCAL=middle',
      '. /spool/leaf.sh',
      'return 23',
      'echo unreachable',
    ]],
    ['leaf.sh', [
      'NESTED=$LOCAL',
      'echo leaf | cat',
    ]],
    ['stop.sh', ['. /spool/stop-inner.sh', 'echo unreachable']],
    ['stop-inner.sh', ['. /spool/stop-leaf.sh', 'echo unreachable']],
    ['stop-leaf.sh', ['exit 9']],
    ['fault-outer.sh', ['. /spool/fault-leaf.sh']],
    ['fault-leaf.sh', ['fault']],
    ['self.sh', ['echo level', '. /spool/self.sh']],
    ['parent.sh', [
      'set -- parent',
      'export SHARED=outer',
      'LOCAL=private',
      'cd /spool',
      "trap 'echo parent-exit' EXIT",
      'for run in one two; do',
      'sh /spool/child.sh "$run" || echo "child=$? arg=$1 dir=$PWD env=$SHARED local=$LOCAL"',
      'done',
      'echo via-pipe | sh -c cat',
      'cat /spool/stdin.sh | sh -s child',
      'echo "arg after stdin=$1"',
      "sh -ec 'false; echo unreachable' || echo \"errexit=$?\"",
    ]],
    ['child.sh', [
      'echo "arg=$1 env=$SHARED local=${LOCAL:-unset}"',
      'export SHARED=inner',
      'cd /',
      "trap 'echo child-exit' EXIT",
      "sh -c 'exit 23'",
      'exit "$?"',
    ]],
    ['stdin.sh', [
      'echo "source=$0 arg=$1"',
      ...Array.from({length: 20}, () => '# padding crosses a source block'),
      'for word in one two; do',
      'echo "word=$word"',
      'done',
    ]],
  ]) {
    writeFileSync(source, lines.join('\r\n') + '\r\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const work = await command('sh /spool/outer.sh', '\r\noutside=middle\r\n');
    assert.match(work, /\r\nleaf\r\nret=23 value=one arg=parent\r\nleaf\r\nret=23 value=two arg=parent\r\n/);
    assert.doesNotMatch(work, /unreachable/);
    const halted = await command('sh /spool/stop.sh', prompt);
    assert.doesNotMatch(halted, /unreachable/);
    await command('echo $?', '\r\n9\r\n');
    await command('write /tmp/outer . /spool/leaf.sh ; echo resumed', prompt);
    await command('sh /tmp/outer', '\r\nleaf\r\nresumed\r\n');
    await command('sh /spool/fault-outer.sh', 'kernel: user task faulted, restarting shell');
    for (let index = 0; index < 2; index++) {
      const recursive = await command('. /spool/self.sh', 'sh: no space for another sourced file');
      assert.equal(recursive.match(/\r\nlevel(?=\r\n)/g)?.length, 7, recursive);
      await command('echo $?', '\r\n1\r\n');
    }
    const nested = await command('sh /spool/parent.sh', '\r\nparent-exit\r\n');
    for (const arg of ['one', 'two']) {
      assert.ok(nested.includes(`\r\narg=${arg} env=outer local=unset\r\nchild-exit\r\n` +
        'child=23 arg=parent dir=/spool env=outer local=private\r\n'), nested);
    }
    assert.match(nested, /\r\nvia-pipe\r\nsource=sh arg=child\r\nword=one\r\nword=two\r\narg after stdin=parent\r\nerrexit=1\r\nparent-exit\r\n/);
    assert.doesNotMatch(nested, /unreachable|kernel: user task faulted/);
    await command('sh -s direct < /spool/stdin.sh', '\r\nsource=sh arg=direct\r\nword=one\r\nword=two\r\n');
    await command('exec 3< /spool/stdin.sh', prompt);
    await command('read -u 3 HEADER', prompt);
    const tail = await command('sh -s <&3', '\r\nword=one\r\nword=two\r\n');
    assert.doesNotMatch(tail, /source=sh/);
    await command('exec 3<&-', prompt);
    await command('cat /spool/stdin.sh | (sh -s grouped) > /spool/stdin.log', prompt);
    await command('cat /spool/stdin.log', '\r\nsource=sh arg=grouped\r\nword=one\r\nword=two\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: nested dot resumes the caller, unwinds exit, and releases frames on faults or exhaustion.');
  console.log('Passed: nested sh preserves the caller and inherits only exported variables.');
  console.log('Passed: sh -s reads redirected scripts and pipelines, preserving arguments across nesting and file offsets.');
}

async function checkShellGlobs(command) {
  const directory = '/spool/glob-lab';
  await command(`mkdir ${directory}`, prompt);
  await command(`cd ${directory}`, prompt);
  for (const [name, text] of [['b.c', 'beta'], ['a.c', 'alpha'], ['a b.c', 'with space'], ['.hidden.c', 'hidden']]) {
    await command(`write "${name}" ${text}`, prompt);
  }
  await command('echo *.c', '\r\na b.c a.c b.c\r\n');
  await command('echo [ba].c', '\r\na.c b.c\r\n');
  await command('echo .*.c', '\r\n.hidden.c\r\n');
  await command('echo ' + directory + '/?.c', '\r\n' + directory + '/a.c ' + directory + '/b.c\r\n');
  await command('cat a*b.c', '\r\nwith space\r\n');
  await command("echo '*.c' \\*.c no-match*", '\r\n*.c *.c no-match*\r\n');
  await command("sh -fc 'echo *.c ; echo modes=$-'", '\r\n*.c\r\nmodes=f\r\n');
  await command("sh -c 'set -o noglob ; echo *.c ; set +f ; echo [ba].c'", '\r\n*.c\r\na.c b.c\r\n');
  await command('write 1.c digit', prompt);
  await command('echo [[:digit:]].c [![:digit:]].c', '\r\n1.c a.c b.c\r\n');
  await command("sh -c 'case A9 in [[:upper:]][[:digit:]]) echo class-ok;; esac'", '\r\nclass-ok\r\n');
  await command('rm 1.c', prompt);
  await command('mkdir "tool dir"', prompt);
  await command('write "tool dir/note.c" prefix', prompt);
  await command('echo "tool dir"/*.c', '\r\ntool dir/note.c\r\n');
  await command('echo "tool dir/"*.c', '\r\ntool dir/note.c\r\n');
  await command('write "star*.c" literal', prompt);
  await command('echo "star*"*.c', '\r\nstar*.c\r\n');
  await command('write "bracket].c" literal', prompt);
  await command('echo bracket[\\]].c', '\r\nbracket].c\r\n');
  await command('write raw body *.c [ab]', prompt);
  await command('cat raw', '\r\nbody *.c [ab]\r\n');
  await command('write zero-probe.c int main(void){return 61;}', prompt);
  await command('cc -o program zero-*.c', 'cc: wrote program');
  await command('./program', prompt);
  await command('echo $?', '\r\n61\r\n');
  const names = ['a', 'b', 'c', 'd'].map(letter => 'long-' + letter.repeat(38));
  for (const name of names) await command(`write ${name} long`, prompt);
  await command('echo long-*', 'sh: pathname expansion too long');
  await command('echo $?', '\r\n2\r\n');
  for (const name of [...names, 'a b.c', 'a.c', 'b.c', '.hidden.c', 'raw', 'star*.c', 'bracket].c',
    'zero-probe.c', 'program', 'tool dir/note.c']) {
    await command(`rm "${name}"`, prompt);
  }
  await command('rmdir "tool dir"', prompt);
  await command('cd /root', prompt);
  await command(`rmdir ${directory}`, prompt);
  console.log('Passed: native shell pathname expansion sorts matches, preserves literal arguments, and reports oversized expansions.');
}

async function checkCatOperands(command) {
  const first = '/spool/cat-one';
  const second = '/spool/cat two';
  const output = '/spool/cat-out';
  await command(`write ${first} first`, prompt);
  await command(`write "${second}" second`, prompt);
  await command(`cat ${first} "${second}"`, '\r\nfirst\r\nsecond\r\n');
  await command(`cat ${second}`, '\r\nsecond\r\n');
  await command(`cat -u ${first}`, '\r\nfirst\r\n');
  await command(`cat -e ${first} > ${output}`, prompt);
  const visible = await command(`uuencode ${output} VISIBLE`, '\r\nend\r\n');
  assert.deepEqual(decodeUu(visible, 'VISIBLE'), Buffer.from('first^M$\n'));
  await command(`rm ${output}`, prompt);
  await command(`cat -n ${first} "${second}"`, '\r\n     1\tfirst\r\n     2\tsecond\r\n');
  await command(`echo inside | cat ${first} - - "${second}"`, '\r\nfirst\r\ninside\r\nsecond\r\n');
  await command('cat /spool/cat*', '\r\nsecond\r\nfirst\r\n');
  await command(`cat /spool/absent-cat ${first} > ${output}`, '\r\nNo such file\r\n');
  await command('echo $?', '\r\n1\r\n');
  await command(`cat ${output}`, '\r\nfirst\r\n');
  await command(`rm ${first} "${second}" ${output}`, prompt);
  console.log('Passed: cat concatenates paths and stdin in order, keeps numbering across files, and continues after a missing operand.');
}

async function checkNativeAbiVersions(serial) {
  const clean = readFileSync(disk);
  const { values } = shellBinary(readFileSync(shell));
  const source = join(scratch, 'legacy.s');
  const program = join(scratch, 'legacy');
  const currentLiterals = values.get('worker_literals');
  const current = values.get('native_exec_abi');
  const versions = [[5, 3072, 3584], [6, 3584, 4096], ...[7, 8, 9, current]
    .map(version => [version, currentLiterals - 512, currentLiterals])];
  for (const [version, libc, literals] of versions) {
    writeFileSync(source, [
      'bits 16', 'cpu 286', 'org ' + (values.get('worker_text') - 8),
      'dw 0x286c, text_end - entry, data_end - text_end, ' +
        (values.get('EXEC_TAG') ^ values.get('native_exec_abi') ^ version),
      'entry:', 'call ' + (values.get('worker_getchar_operand') - 1),
      'cmp ax, 75', 'jne fail', 'mov si, ' + literals, 'mov di, ' + literals,
      'call ' + libc, 'test ax, ax', 'jnz fail',
      `cmp byte [${literals} + data_end - text_end], 0`, 'jne fail',
      'mov ax, 66', 'mov bx, 1', 'mov dx, ' + literals, 'mov cx, data_end - text_end - 1',
      'int 0x80', 'mov ax, 43', 'ret', 'fail:', 'mov ax, 1', 'ret',
      'text_end:', `db "v${version} libc and literals", 13, 10, 0`, 'data_end:', '',
    ].join('\n'));
    execFileSync('nasm', ['-f', 'bin', '-o', program, source]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'v' + version, program]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('write /tmp/launch.c int main(int argc,char **argv){return execv(argv[1],argv+1)<0?96:98;}', prompt);
    await command('cc /tmp/launch.c', 'bytes of 80286 code');
    for (const [version] of versions) {
      if (version !== current) {
        await command(`file -b /spool/v${version}`, '\r\nbinary data\r\n');
        await command(`size /spool/v${version}`, 'No such file');
        await command(`echo K | /spool/v${version}`, prompt);
        await command('echo $?', '\r\n1\r\n');
        await command(`echo K | ./a.out /spool/v${version}`, prompt);
        await command('echo $?', '\r\n96\r\n');
        continue;
      }
      await command(`file -b /spool/v${version}`, '\r\n286BSD native i286 executable\r\n');
      await command(`size /spool/v${version}`, '\r\ntext data bss file\r\n');
      for (const launch of ['', './a.out ']) {
        await command(`echo K | ${launch}/spool/v${version}`, `\r\nv${version} libc and literals\r\n`);
        await command('echo $?', '\r\n43\r\n');
      }
    }
  });
  writeFileSync(disk, clean);
  console.log('Passed: file, size, direct launch and execv agree on the supported native executable ABIs.');
}

async function checkExtendedNativeText(serial) {
  const clean = readFileSync(disk);
  const { values } = shellBinary(readFileSync(shell));
  const source = join(scratch, 'extended.s');
  const program = join(scratch, 'extended');
  const size = values.get('native_exec_heap_image_bytes');
  const origin = values.get('native_exec_heap_origin');
  const data = values.get('worker_literals');
  writeFileSync(source, [
    'bits 16', 'cpu 286', `org ${origin} - 8`,
    `dw 0x286c, literals - entry, 512, ${values.get('native_exec_heap_tag')}`,
    'entry:', 'jmp near verify',
    `times ${size} - 512 - 8 - 64 - ($ - entry) db 0x90`,
    'verify:', `cmp word [${data + 510}], 286`, 'jne fail',
    'mov ax, 118', 'mov bx, -2', 'int 0x80', 'cmp ax, -1', 'jne fail',
    'mov ax, 118', 'mov bx, 2', 'int 0x80',
    `cmp ax, ${origin + size - 512 - 8}`, 'jne fail',
    'mov si, ax', 'cmp word [si], 0', 'jne fail', 'mov ax, 42', 'ret',
    'fail:', 'mov ax, 99', 'ret',
    `times ${size} - 512 - 8 - ($ - entry) db 0x90`,
    'literals:', 'times 510 db 0', 'dw 286', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', program, source]);
  const executable = readFileSync(program);
  assert.equal(executable.length, size);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'extended', program]);
  executable.writeUInt16LE(513, 4);
  writeFileSync(program, executable);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'ext-invalid', program]);
  try {
    for (const ram of ['1M', '2096K']) {
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('/spool/extended', 'no free process slot');
        await command('echo $?', '\r\n1\r\n');
      }, 10000, ram);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('/spool/extended', prompt);
      await command('echo $?', '\r\n42\r\n');
      await command('cd /spool', prompt);
      await command('./extended < ../etc/motd', prompt);
      await command('echo $?', '\r\n42\r\n');
      await command('export PATH=.:/bin:/usr/bin', prompt);
      await command('extended', prompt);
      await command('echo $?', '\r\n42\r\n');
      await command('write /tmp/replace.c int main(int argc,char **argv){return execv(argv[1],argv+1);}', prompt);
      await command('cc /tmp/replace.c', 'bytes of 80286 code');
      await command('./a.out /spool/extended', prompt);
      await command('echo $?', '\r\n42\r\n');
      await command('/spool/ext-invalid', prompt);
      await command('echo $?', '\r\n1\r\n');
    }, 10000, '4M');
  } finally {
    writeFileSync(disk, clean);
  }
  console.log(`Passed: ${size / 1024} KiB executables launch by pathname and execv, protect their text from sbrk, and require full worker arenas.`);
}

async function checkExtendedBinaryTools(serial) {
  const clean = readFileSync(disk);
  const { values } = shellBinary(readFileSync(shell));
  const source = join(scratch, 'disassemble.s');
  const program = join(scratch, 'disassemble');
  const origin = values.get('native_exec_heap_origin');
  writeFileSync(source, [
    'bits 16', 'cpu 286', `org ${origin} - 8`,
    `dw 0x286c, data - entry, 2, ${values.get('native_exec_heap_tag')}`,
    'entry:', 'times 503 db 0x90', 'mov ax, 42', 'ret',
    'times 1024 db 0xc8, 0, 0, 0', 'data:', 'dw 1234', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', program, source]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'disasm', program]);
  const shortHeader = readFileSync(program);
  shortHeader.writeUInt16LE(504, 2);
  shortHeader.writeUInt16LE(0, 4);
  writeFileSync(program, shortHeader);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'short-header', program]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('size /spool/disasm', '\r\n4603 2 0  /spool/disasm\r\n');
      await command('nm /spool/disasm', '\r\n' + origin.toString(16) + ' T _start\r\n');
      const address = (origin + 503).toString(16);
      await command('objdump -d /spool/disasm | grep -F ' + address,
        '\r\n' + address + ' mov ax, 0x002a\r\n');
      await command('echo $?', '\r\n0\r\n');
      await command('size /spool/short-header', prompt);
      await command('echo $?', '\r\n1\r\n');
    }, 30000);
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: size and nm report extended native headers, and objdump decodes an instruction across a sector boundary.');
}

async function checkLargerNativeCode(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'larger.c');
  const { values } = shellBinary(readFileSync(shell));
  const textStart = values.get('worker_text');
  const textLimit = values.get('native_exec_text_bytes');
  const dataStart = values.get('worker_literals');
  const boundarySource = join(scratch, 'boundary.s');
  const boundary = join(scratch, 'boundary');
  const body = (count) => [
    'int bump(int n) { return n + 1; }',
    'int main(void) {', '    int n = 0;',
    ...Array(count).fill('    n = bump(n);'),
    '    puts("large text passed");', '    return n - 300;', '}', '',
  ].join('\n');
  writeFileSync(source, body(315));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'larger.c', source]);
  writeFileSync(source, body(335));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'too-long.c', source]);
  try {
    writeFileSync(boundarySource, [
      'bits 16', 'cpu 286', `org ${textStart - 8}`,
      `dw 0x286c, ${textLimit}, 512, ${values.get('EXEC_TAG')}`,
      `cmp byte [${textStart + textLimit - 1}], 0x5a`, 'jne fail',
      `cmp byte [${dataStart + 511}], 0xa5`, 'jne fail',
      'mov ax, 42', 'ret', 'fail:', 'mov ax, 99', 'ret',
      `times 8 + ${textLimit} - 1 - ($-$$) db 0x90`, 'db 0x5a',
      'times 511 db 0', 'db 0xa5', '',
    ].join('\n'));
    execFileSync('nasm', ['-f', 'bin', '-o', boundary, boundarySource]);
    const image = readFileSync(boundary);
    assert.equal(image.length, 8 + values.get('native_exec_text_bytes') + 512);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'boundary', boundary]);
    image.writeUInt16LE(textLimit + 1, 2);
    image.writeUInt16LE(511, 4);
    writeFileSync(boundary, image);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'too-long', boundary]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cc -o /spool/larger /spool/larger.c', 'cc: wrote /spool/larger');
      await command('cc -o /spool/larger /spool/too-long.c', 'cc: code too large');
      await command('/spool/larger', '\r\nlarge text passed\r\n');
      await command('echo $?', '\r\n15\r\n');
      await command('write /tmp/launch.c int main(int argc,char **argv){return execv(argv[1],argv+1);}', prompt);
      await command('cc /tmp/launch.c', 'bytes of 80286 code');
      for (const launch of ['', './a.out ']) {
        await command(`${launch}/spool/boundary`, prompt);
        await command('echo $?', '\r\n42\r\n');
      }
      await command('./a.out /spool/too-long', prompt);
      await command('echo $?', '\r\n255\r\n');
    });
    const program = join(scratch, 'larger');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'larger', program]);
    const textBytes = readFileSync(program).readUInt16LE(2);
    assert.ok(textBytes > 3072 && textBytes <= 3328, String(textBytes));
    console.log(`Passed: the guest compiled and ran a native program with ${textBytes} code bytes.`);
    console.log('Passed: a 4 KiB external executable runs directly and via execv, and excess text is rejected.');
  } finally {
    writeFileSync(disk, clean);
  }
}

async function checkDup(command) {
  const source = '/spool/dup-test.c';
  const lines = [
    'int main(int argc,char **argv){char b[1]; int fd,other,newfd;',
    'fd=open(argv[1],O_RDONLY); if(fd!=3 || dup(-1)!=-1 || dup2(fd,10)!=-1) return 30;',
    'if(dup2(fd,9)!=9 || close(9)) return 38;',
    'other=dup(fd); if(other!=4 || dup2(other,other)!=other) return 31;',
    'if(read(fd,b,1)!=1 || b[0]!=97 || read(other,b,1)!=1 || b[0]!=98) return 32;',
    'if(lseek(other,3,SEEK_SET)!=3 || read(fd,b,1)!=1 || b[0]!=100) return 33;',
    'if(close(fd)) return 34;',
    'newfd=open("/dev/null",0); if(newfd!=fd || dup2(other,newfd)!=newfd) return 35;',
    'if(unlink(argv[1]) || read(newfd,b,1)!=1 || b[0]!=101) return 36;',
    'if(close(other) || read(newfd,b,1)!=1 || b[0]!=102) return 37;',
    'return close(newfd);}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  for (const root of ['/tmp', '/spool']) {
    await command(`write ${root}/dup-test abcdef`, prompt);
    await command(`./a.out ${root}/dup-test`, prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(`cat ${root}/dup-test`, 'No such file');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: dup and dup2 share seek offsets, reuse closed descriptor numbers and retain unlinked files.');
}

async function checkFork(guest, expect, command) {
  const sources = [
    ['/spool/fork-child.c', [
      'int main(int argc,char **argv){char b[1];',
      'if(argc!=1 || strcmp(argv[0],"fork-exec") || read(3,b,1)!=1 || b[0]!=99) return 29;',
      'puts("fork child replaced"); return 42;}',
    ]],
    ['/spool/fork-parent.c', [
      'int main(void){char b[1]; int st[1]; int fd,pid,other,parent;',
      'fd=open("/tmp/fork-data",0); if(fd!=3 || read(fd,b,1)!=1 || b[0]!=97) return 30;',
      'parent=getpid();',
      'pid=fork(); if(pid<0) return 31;',
      'if(!pid){if(getppid()!=parent || read(fd,b,1)!=1 || b[0]!=98) return 32; sleep(2);',
      'return execl("/spool/fork-child","fork-exec",0);}',
      'if(waitpid(pid,st,WNOHANG)) return 33;',
      'other=fork(); if(other<0) return 36; if(!other) return 17;',
      'if(waitpid(-1,st,0)!=other || st[0]!=(17<<8)) return 37;',
      'if(waitpid(-1,st,0)!=pid || st[0]!=(42<<8) || b[0]!=97) return 34;',
      'if(waitpid(pid,0,0)!=-1 || read(fd,b,1)!=1 || b[0]!=100) return 35;',
      'return close(fd);}',
    ]],
    ['/spool/kill-child.c', [
      '#include <signal.h>',
      '#include <sys/wait.h>',
      '#include <unistd.h>',
      'int main(void){int p,q,st[1];',
      'p=fork(); if(p<0) return 50; if(!p){sleep(30); return 51;}',
      'q=fork(); if(q<0) return 52; if(!q) return kill(p,SIGTERM)!=-1;',
      'if(waitpid(q,st,0)!=q || st[0] || waitpid(p,st,WNOHANG)) return 53;',
      'if(kill(p,0) || kill(0,SIGTERM)!=-1 || kill(-1,SIGTERM)!=-1 || kill(p,99)!=-1) return 54;',
      'if(kill(p,SIGSTOP) || waitpid(p,st,WNOHANG) || kill(p,SIGCONT)) return 55;',
      'if(kill(p,SIGTERM) || waitpid(p,st,0)!=p || st[0]!=SIGTERM) return 56;',
      'if(kill(p,0)!=-1) return 57;',
      'puts("native child signal ok"); return 0;}',
    ]],
  ];
  for (const [file, lines] of sources) {
    for (const [index, line] of lines.entries()) {
      await command((index ? 'append ' : 'write ') + file + ' ' + line, prompt);
    }
  }
  await command('write /tmp/fork-data abcd', prompt);
  await command('cc -o /spool/fork-child /spool/fork-child.c', 'cc: wrote /spool/fork-child');
  await command('cc /spool/fork-parent.c', 'bytes of 80286 code');
  await command('./a.out', '\r\nfork child replaced\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command('cc -o /spool/kill-child /spool/kill-child.c', 'cc: wrote /spool/kill-child');
  await command('/spool/kill-child', '\r\nnative child signal ok\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command('write /root/fork-in.c int main(void){int p,s[1]; p=fork(); if(p<0) return 32;', prompt);
  await command('append /root/fork-in.c if(!p){sleep(1); puts("child reads tty"); return getchar();}', prompt);
  await command('append /root/fork-in.c if(waitpid(p,s,0)!=p) return 33; return s[0]>>8;}', prompt);
  await command('cc /root/fork-in.c', 'bytes of 80286 code');
  await command('./a.out', 'child reads tty\r\n', false);
  guest.stdin.write('Z');
  await expect(prompt);
  await command('echo $?', '\r\n90\r\n');
  await command('write /root/fork-in.c int main(void){int p,s[1]; p=fork(); if(p<0) return 32;', prompt);
  await command('append /root/fork-in.c if(!p){printf("child PID %d\\n",getpid());', prompt);
  await command('append /root/fork-in.c puts("child waits for signal"); sleep(30); return 9;}', prompt);
  await command('append /root/fork-in.c if(waitpid(p,s,0)!=p) return 33; return s[0];}', prompt);
  await command('cc /root/fork-in.c', 'bytes of 80286 code');
  for (const [option, signal] of [['', 15], ['-s INT ', 2], ['-9 ', 9]]) {
    const output = await command('./a.out &', 'child waits for signal\r\n', false);
    const child = output.match(/child PID ([1-9][0-9]*)/)[1];
    await command('kill ' + option + child, prompt);
    await command('wait $!', prompt);
    await command('echo $?', '\r\n' + signal + '\r\n');
  }
  await command('write /root/fork-in.c int main(void){int p=fork(); if(p<0) return 32;', prompt);
  await command('append /root/fork-in.c if(p) return 22; sleep(2); return 34;}', prompt);
  await command('cc /root/fork-in.c', 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n22\r\n');
  await command('wait', prompt);
  await command('echo $?', '\r\n0\r\n');
  // The shell does not wait for an orphaned worker. Let it exit on its own.
  await command('sleep 3', prompt);
  assert.doesNotMatch(await command('jobs', prompt), /\r\n\d+ ttyv0 /);
  for (const file of [...sources.map(([path]) => path), '/tmp/fork-data', '/spool/fork-child',
    '/spool/kill-child', '/root/fork-in.c']) {
    await command('rm ' + file, prompt);
  }
  console.log('Passed: fork and waitpid preserve parent IDs and shared offsets, reap multiple children, support execl and tty input, report signals and reparent children.');
  console.log('Passed: native kill checks, stops, resumes, and signals a child without reaching its siblings.');
}

async function checkWorkerEnvironment(command) {
  const source = '/spool/env-check.c';
  const program = '/spool/env-check';
  const lines = [
    'int main(int argc,char **argv){char *value; int pid; int status[1];',
    'if(argc==2){sleep(1); pid=fork(); if(pid<0) return 41;',
    `if(!pid) return execl("${program}","env-check",argv[1],"child",0);`,
    'if(waitpid(pid,status,0)!=pid) return 42; return status[0]>>8;}',
    'value=getenv("COLOR"); if(!value || strcmp(value,argv[1])) return 43;',
    'if(getenv("HIDDEN") || !getenv("EMPTY") || *getenv("EMPTY")) return 44;',
    'if(strcmp(getenv("HOME"),"/root") || strcmp(getenv("TERM"),"cons25")) return 45;',
    'if(strcmp(getenv("USER"),"root") || strcmp(getenv("LOGNAME"),"root") || strcmp(getenv("SHELL"),"/bin/sh")) return 49;',
    'value=getenv("PATH"); if(!value) return 46;',
    'if(!strcmp(argv[2],"defaults")){if(strcmp(value,"/bin:/sbin:/usr/bin:/usr/sbin:/root/bin")) return 47;}',
    'else if(strcmp(value,"/spool/bin:/bin")) return 48;',
    'return 87;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o ' + program + ' ' + source, 'cc: wrote ' + program);
  await command('HIDDEN=private', prompt);
  await command('export EMPTY=""', prompt);
  await command('export PATH=/spool/bin:/bin', prompt);
  await command('export COLOR=amber', prompt);
  const running = await command(program + ' amber &', 'started PID ');
  const pid = running.match(/started PID (\d+)/)[1];
  await command('export COLOR=green', prompt);
  await command('wait ' + pid, prompt);
  await command('echo $?', '\r\n87\r\n');
  await command(program + ' green child', prompt);
  await command('echo $?', '\r\n87\r\n');
  await command('unset PATH', prompt);
  await command(program + ' green defaults', prompt);
  await command('echo $?', '\r\n87\r\n');
  for (const name of ['HIDDEN', 'EMPTY', 'COLOR']) await command('unset ' + name, prompt);
  await command('rm ' + source, prompt);
  await command('rm ' + program, prompt);
  console.log('Passed: native getenv reads defaults and exports, and fork and execl keep the original environment.');
}

async function checkNativePipe(guest, expect, command) {
  const source = '/spool/pipe-test.c';
  const lines = [
    '#include <poll.h>',
    'int main(void){int fd[2]; int st[3]; int events[6]; char b[600]; int pid,at,n,i;',
    'if(pipe(fd) || fstat(fd[0],st) || st[0]!=S_IFIFO) return 30;',
    'events[0]=fd[0]; events[1]=POLLIN; events[3]=fd[1]; events[4]=POLLOUT;',
    'if(poll(events,2,0)!=1 || events[2] || events[5]!=POLLOUT) return 41;',
    'if(read(fd[1],b,1)!=-1 || write(fd[0],"x",1)!=-1 || lseek(fd[0],0,0)!=-1) return 31;',
    'pid=fork(); if(pid<0) return 32; at=0;',
    'if(!pid){if(close(fd[1])) return 33; while(1){',
    'n=read(fd[0],b,150); if(n<0) return 34; if(!n) break;',
    'for(i=0;i<n;i++){if(b[i]!=(at+i)%251) return 35;} at=at+n;}',
    'if(at!=1537) return 36; return close(fd[0]);}',
    'if(close(fd[0])) return 37;',
    'while(at<1537){n=1537-at; if(n>600) n=600;',
    'for(i=0;i<n;i++) b[i]=(at+i)%251;',
    'n=write(fd[1],b,n); if(n<1) return 38; at=at+n;}',
    'if(close(fd[1]) || waitpid(pid,st,0)!=pid || st[0]) return 39;',
    'if(poll(events,2,0)!=2 || events[2]!=POLLNVAL || events[5]!=POLLNVAL) return 42;',
    'if(pipe(fd) || close(fd[0]) || write(fd[1],"",0)) return 40;',
    'pid=fork(); if(pid<0) return 43;',
    'if(!pid){ write(fd[1],"x",1); return 44; }',
    'if(close(fd[1]) || waitpid(pid,st,0)!=pid || st[0]!=13) return 45;',
    'return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native pipe transfers 1,537 bytes across fork, and poll reports readiness and closed descriptors.');
  console.log('Passed: a native writer receives SIGPIPE after the last reader closes.');

  const producer = '/spool/stream-writer';
  const consumer = '/spool/stream-reader';
  const programs = [
    [producer, [
      'int main(int argc, char **argv){char b[256]; int block,i,mode=argc>1?argv[1][0]:0;',
      'int small=mode==115 || mode==116;',
      'if(mode==119){puts("writer output"); return 0;}',
      'if(mode==116) write(2,"first stage ready\\r\\n",19);',
      'if(small && (read(0,b,1)!=1 || b[0]!=81)) return 71;',
      'for(block=0;block<400;block++){',
      'if(!small && mode!=103 && read(0,b,256)!=256) return 72;',
      'for(i=0;i<256;i++) b[i]=i;',
      'if(write(1,b,256)!=256) return 73;}',
      'return mode==49 ? 17 : 0;}',
    ]],
    [consumer, [
      'int main(int argc, char **argv){char b[173]; int at=0,blocks=0,i,n;',
      'if(argc>1) return 23;',
      'while((n=read(0,b,173))>0){for(i=0;i<n;i++){',
      'if((b[i]&255)!=at++) return 74; if(at==256){at=0;blocks++;}}}',
      'if(n<0 || at || blocks!=400) return 75;',
      'puts("102400 pipe bytes verified"); return 0;}',
    ]],
  ];
  for (const [name, body] of programs) {
    for (const [index, line] of body.entries()) {
      await command((index ? 'append ' : 'write ') + name + '.c ' + line, prompt);
    }
    await command('cc -o ' + name + ' ' + name + '.c', 'cc: wrote ' + name);
  }
  await command(producer + ' 17 </dev/zero | ' + consumer, '\r\n102400 pipe bytes verified\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command(producer + ' generate | ' + consumer, '\r\n102400 pipe bytes verified\r\n');
  await Promise.all([
    command(producer + ' tty | ' + consumer, '\r\n102400 pipe bytes verified\r\n'),
    (async () => {
      await expect('\r\nfirst stage ready\r\n', false);
      guest.stdin.write('Q');
    })(),
  ]);
  await Promise.all([
    command(producer + ' tty | ' + consumer, prompt),
    (async () => {
      await expect('\r\nfirst stage ready\r\n', false);
      guest.stdin.write('\x03');
    })(),
  ]);
  await command('echo $?', '\r\n130\r\n');
  const jobs = await command('ps -a', prompt);
  assert.doesNotMatch(jobs, /stream-writer|stream-reader/);
  await command('PIPE_TEST_PATH=$PATH; export PATH=/spool:$PATH', prompt);
  await command('stream-writer </dev/zero | stream-reader', '\r\n102400 pipe bytes verified\r\n');
  await command('export PATH=$PIPE_TEST_PATH; unset PIPE_TEST_PATH', prompt);
  await command('(cd /spool; ./stream-writer </dev/zero | ./stream-reader)', '\r\n102400 pipe bytes verified\r\n');
  await command('echo Q > /spool/stream-input', prompt);
  await command(producer + ' small </spool/stream-input | ' + consumer, '\r\n102400 pipe bytes verified\r\n');
  await command('echo $?', '\r\n0\r\n');
  await command('exec 3</spool/stream-input', prompt);
  await command(producer + ' small <&3 | ' + consumer, '\r\n102400 pipe bytes verified\r\n');
  await command('exec 3<&-', prompt);
  await command(producer + ' </dev/zero | ' + consumer + ' > /spool/stream-log', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command(producer + ' </dev/zero | ' + consumer + ' >> /spool/stream-log', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('wc -l /spool/stream-log', '\r\n2 /spool/stream-log\r\n');
  await command('set -o pipefail', prompt);
  await command(producer + ' 17 </dev/zero | ' + consumer, '\r\n102400 pipe bytes verified\r\n');
  await command('echo $?', '\r\n17\r\n');
  await command(producer + ' </dev/zero | ' + consumer + ' stop', prompt);
  await command('echo $?', '\r\n23\r\n');
  await command('set +o pipefail', prompt);
  await command(producer + ' </dev/zero | head -c 17 | wc -c', '\r\n17\r\n');
  await command('rm /spool/stream-input /spool/stream-log', prompt);
  await command('mkdir /spool/stream-shadow', prompt);
  await command('write /spool/stream-shadow/stream-reader #!/bin/sh', prompt);
  await command('append /spool/stream-shadow/stream-reader echo script reader', prompt);
  await command('append /spool/stream-shadow/stream-reader cat', prompt);
  await command('chmod +x /spool/stream-shadow/stream-reader', prompt);
  await command('PIPE_TEST_PATH=$PATH; export PATH=/spool/stream-shadow:/spool:$PATH', prompt);
  await command(producer + ' word | stream-reader', '\r\nscript reader\r\nwriter output\r\n');
  await command('export PATH=$PIPE_TEST_PATH; unset PIPE_TEST_PATH', prompt);
  await command('rm -r /spool/stream-shadow', prompt);
  await command('rm ' + producer + ' ' + producer + '.c ' + consumer + ' ' + consumer + '.c', prompt);
  console.log('Passed: the shell streams 102,400 bytes between native programs and closes the writer when the reader exits.');
}

async function checkStdioRedirect(command) {
  const sources = [
    ['/spool/stdio-child.c', [
      '#include <stdio.h>',
      'int main(void){char b[1]; int fd;',
      'if(isatty(0) || isatty(1) || isatty(2)) return 30;',
      'if(getchar()!=81 || read(0,b,1)!=1 || b[0]!=82 || getchar()!=-1) return 31;',
      'if(close(0) || read(0,b,1)!=-1) return 32;',
      'if(puts("OK")<0 || write(2,"!",1)!=1) return 33; putchar(90); putchar(10);',
      'if(fputs("F\\n",stdout) || printf("P\\n")!=2) return 37;',
      'if(close(2) || write(2,"bad",3)!=-1) return 34;',
      'fd=open("/etc/passwd",O_RDONLY); if(fd<0 || dup2(fd,1)!=1) return 35;',
      'if(puts("invisible")!=-1 || puts("")!=-1) return 36; return 73;}',
    ]],
    ['/spool/stdio-parent.c', [
      'int main(void){int in[2]; int out[2]; int st[1]; char b[32]; int p,n,at;',
      'if(pipe(in) || pipe(out)) return 40;',
      'p=fork(); if(p<0) return 41;',
      'if(!p){if(close(in[1]) || close(out[0])) return 42;',
      'if(dup2(in[0],0)!=0 || dup2(out[1],1)!=1 || dup2(1,2)!=2) return 43;',
      'if(close(in[0]) || close(out[1])) return 44;',
      'return execl("/spool/stdio-child","stdio",0);}',
      'if(close(in[0]) || close(out[1]) || write(in[1],"QR",2)!=2 || close(in[1])) return 45;',
      'at=0; while(at<32){n=read(out[0],&b[at],32-at); if(n<0) return 46;',
      'if(!n) break; at=at+n;}',
      'if(waitpid(p,st,0)!=p || st[0]!=(73<<8) || at!=10) return 47;',
      'if(strncmp(b,"OK\\n!Z\\nF\\nP\\n",10)) return 48; return close(out[0]);}',
    ]],
  ];
  for (const [file, lines] of sources) {
    for (const [index, line] of lines.entries()) {
      await command((index ? 'append ' : 'write ') + file + ' ' + line, prompt);
    }
  }
  await command('cc -o /spool/stdio-child /spool/stdio-child.c', 'cc: wrote /spool/stdio-child');
  await command('cc /spool/stdio-parent.c', 'bytes of 80286 code');
  const output = await command('./a.out', prompt);
  assert.equal(output, './a.out\r\n' + prompt);
  await command('echo $?', '\r\n0\r\n');
  for (const file of [...sources.map(([path]) => path), '/spool/stdio-child']) {
    await command('rm ' + file, prompt);
  }
  console.log('Passed: dup2 redirects all three standard descriptors through fork and execl. Native puts returns a status on successful and failed writes.');
}

async function checkHeadTailFiles(serial) {
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('echo first > /spool/line-one', prompt);
    await command('echo last >> /spool/line-one', prompt);
    await command('echo second > "/tmp/line two"', prompt);
    await command('echo end >> "/tmp/line two"', prompt);
    const paths = '/spool/line-one "/tmp/line two"';
    const first = '\r\n==> /spool/line-one <==\r\n';
    const second = '\r\n==> /tmp/line two <==\r\n';
    await command('head -n 1 ' + paths, first + 'first\r\n' + second + 'second\r\n');
    await command('head -1 ' + paths, first + 'first\r\n' + second + 'second\r\n');
    await command('head -c 2 ' + paths, first + 'fi' + second + 'se' + prompt);
    await command('tail -n +2 ' + paths, first + 'last\r\n' + second + 'end\r\n');
    await command('tail -1 ' + paths, first + 'last\r\n' + second + 'end\r\n');
    await command('tail -c 5 ' + paths, first + 'last\r\n' + second + '\r\nend\r\n');
    await command('head -1 -q ' + paths, '\r\nfirst\r\nsecond\r\n' + prompt);
    await command('head -v -1 /spool/line-one', first + 'first\r\n' + prompt);
    await command('tail -qv -n +2 "/tmp/line two"', second + 'end\r\n' + prompt);
    await command('tail -n +2 -vq ' + paths, '\r\nlast\r\nend\r\n' + prompt);
    await command('tail -F -v -n 1 /spool/line-one', first + 'last\r\n', false);
    guest.stdin.write('q');
    await expect(prompt);
    await command('head -n 1 /spool/absent /spool/line-one', 'No such file' + first + 'first\r\n');
    await command('echo $?', '\r\n1\r\n');
    await command('echo stdin | head -n 1 - /spool/line-one', '==> - <==\r\nstdin\r\n' + first + 'first\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/line-yes /usr/src/freebsd-2.2.8/usr.bin/yes/yes.c', 'cc: wrote /spool/line-yes');
    await command('/spool/line-yes repeat | head -n 2 /spool/line-one "-"',
      first + 'first\r\nlast\r\n\r\n==> - <==\r\nrepeat\r\nrepeat\r\n' + prompt);
    await command('/spool/line-yes repeat | head -2', '\r\nrepeat\r\nrepeat\r\n' + prompt);
    await command('head -n 1 /tmp/line two', '\r\nsecond\r\n');
    const zeros = await command('head -c 33 < /dev/zero | wc -c', prompt);
    assert.match(zeros, /\r\n\s*33\r\n/);
    await command('head -c 65536 /dev/zero > /dev/null', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('head -c 68000 /dev/zero > /spool/line-zero', 'Read-only, bad path, or full');
    await command('echo $?', '\r\n1\r\n');
    await command('rm /spool/line-zero', prompt);
    await command('rm /spool/line-one /spool/line-yes "/tmp/line two"', prompt);
  });
  console.log('Passed: head and tail apply counts separately to files, preserve spaces, and continue after errors.');
}

async function checkCksumModes(serial) {
  const clean = readFileSync(disk);
  const path = join(scratch, 'cksum-input');
  const input = Buffer.from(Array.from({ length: 1025 }, (_, i) => (i * 71 + (i >> 3)) & 255));
  writeFileSync(path, input);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'checksum input', path]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const source = '"/spool/checksum input"';
    await command('echo -n abc | cksum', '\r\n1219131554 3\r\n');
    await command('echo -n abc | cksum -o 3', '\r\n891568578 3\r\n');
    await command('cksum -o1 ' + source, '\r\n7838 2 /spool/checksum input\r\n');
    await command('cksum -o2 ' + source, '\r\n65153 3 /spool/checksum input\r\n');
    await command('sum < ' + source, '\r\n7838 2\r\n');
    await command('cksum -o4 ' + source, 'usage: cksum');
    await command('echo $?', '\r\n1\r\n');
    await command('man sum | head -n 1', '\r\nCKSUM(1)');
  });
  writeFileSync(disk, clean);
  console.log('Passed: cksum and sum handle BSD algorithms and block counts with files and redirected input.');
}

async function checkIostat(serial) {
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    const counters = await command('vmstat -s', 'ATA transfer errors');
    const before = Number(counters.match(/\r\n(\d+) ATA sectors read/)[1]);
    const totals = await command('iostat -Id -c2 -w1 wd0', 'Device      read     write    errors');
    const samples = [...totals.matchAll(/^wd0 +(\d+) +(\d+) +(\d+)\r?$/gm)];
    assert.equal(samples.length, 2, totals);
    assert.ok(Number(samples[0][1]) >= before, totals);
    await command('iostat -c1', 'Device    read/s   write/s    errors');
    await command('iostat -w 301', 'usage: iostat');
    await command('echo $?', '\r\n2\r\n');
    await command('man 8 iostat | head -n 1', '\r\nIOSTAT(8)');
    await command('iostat -w 5', '\r\nwd0 ', false);
    guest.stdin.write('\x03');
    await expect(prompt);
    await command('echo $?', '\r\n130\r\n');
  });
  console.log('Passed: iostat reports disk counters, repeats samples, and follows foreground interrupt handling.');
}

async function checkVmstatActivity(serial) {
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    const activity = await command('vmstat 1 2', 'freeK     in     sy     cs  us  sy  id');
    const rows = [...activity.matchAll(/^ +(\d+) +(\d+) +(\d+) +(\d+) +(\d+) +(\d+) +(\d+)\r?$/gm)];
    assert.equal(rows.length, 2, activity);
    const [, free, interrupts, calls, switches, user, system, idle] = rows[1].map(Number);
    assert.ok(free > 0 && interrupts === 100 && calls > 0 && switches > 0, activity);
    assert.equal(user + system + idle, 100, activity);
    await command('vmstat -w 1 -c 1 | wc -l', '\r\n2\r\n');
    await command('vmstat -w 301', 'usage: vmstat');
    await command('echo $?', '\r\n1\r\n');
    await command('vmstat -w 5', '   100', false);
    guest.stdin.write('\x03');
    await expect(prompt);
    await command('echo $?', '\r\n130\r\n');
  });
  console.log('Passed: vmstat reports interval rates, free worker memory, and CPU shares, and handles Ctrl-C.');
}

async function checkMd5(serial, fixture) {
  const clean = readFileSync(disk);
  const hash = (bytes) => createHash('md5').update(bytes).digest('hex');
  const input = join(scratch, 'md5-input');
  const lengths = [0, 1, 55, 56, 63, 64, 65, 512];
  for (const length of lengths) {
    writeFileSync(input, fixture.subarray(0, length));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'md5 ' + length, input]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('which md5', '\r\n/usr/bin/md5\r\n');
    await command('which /usr/bin/md5', '\r\n/usr/bin/md5\r\n');
    await command('which jobs', '\r\njobs: shell built-in\r\n');
    for (const length of lengths) {
      const digest = hash(fixture.subarray(0, length));
      await command(`md5 -q "/spool/md5 ${length}"`, '\r\n' + digest + '\r\n');
    }
    const binary = hash(fixture);
    await command('md5 /spool/host.bin', `\r\nMD5 (/spool/host.bin) = ${binary}\r\n`);
    await command('md5 -r /spool/host.bin', `\r\n${binary} /spool/host.bin\r\n`);
    await command('md5 < /spool/host.bin', `\r\n${binary}\r\n`);
    await command('echo abc | md5', '\r\n' + hash('abc\n') + '\r\n');
    const empty = hash('');
    const last = hash(fixture.subarray(0, 65));
    await command('md5 -q "/spool/md5 0" "/spool/md5 65" /spool/host.bin',
      `\r\n${empty}\r\n${last}\r\n${binary}\r\n`);
    const missing = await command('md5 -q "/spool/md5 0" /spool/no-md5 "/spool/md5 65"', prompt);
    assert.match(missing, new RegExp(`\\r\\n${empty}\\r\\n[^\\n]*No such file[^\\n]*\\r\\n${last}\\r\\n`));
    await command('echo $?', '\r\n1\r\n');
    await command('echo abc | md5 -q "/spool/md5 0" - -', `\r\n${empty}\r\n${hash('abc\n')}\r\n${empty}\r\n`);
    await command('echo abc | md5 -p', `\r\nabc\r\n${hash('abc\n')}\r\n`);
    const sample = fixture.subarray(0, 32767);
    await command('head -c ' + sample.length + ' /spool/host.bin > /spool/md5-copy', prompt);
    await command('md5 -p < /spool/md5-copy > /spool/md5-echo', prompt);
    await command('echo $?', '\r\n0\r\n');
    const echoed = Buffer.concat([sample, Buffer.from(hash(sample) + '\r\n')]);
    await command('md5 -q /spool/md5-echo', `\r\n${hash(echoed)}\r\n`);
    await command('rm /spool/md5-copy /spool/md5-echo', prompt);
    const literal = 'word '.repeat(14) + 'ok';
    await command(`md5 -r -s '${literal}'`, `\r\n${hash(literal)} "${literal}"\r\n`);
    await command("md5 -q -s ''", `\r\n${hash('')}\r\n`);
    await command("md5 -q -s 'one' -s 'two' -- /spool/host.bin", `\r\n${hash('one')}\r\n${hash('two')}\r\n${binary}\r\n`);
    const answer = ['','abc','1234567890'.repeat(8)]
      .map(value => `MD5 ("${value}") = ${hash(value)}`);
    await command('md5 -x', '\r\nMD5 test suite\r\n' + answer.join('\r\n') + '\r\n');
    await command('echo $?', '\r\n0\r\n');
    const trial = Buffer.from(Array.from({ length: 65536 }, (_, index) => index % 64));
    const timing = await command('time md5 -t', '\r\nMD5 time trial: 64 KiB\r\n' + hash(trial) + '\r\n');
    assert.match(timing, /\r\nreal \d+\.\d\d\r\n/);
    await command('md5 -t extra', 'usage: md5');
    await command('echo $?', '\r\n1\r\n');
    await command('cat /spool/host.bin' + ' | cat'.repeat(6) + ' | md5', '\r\n' + binary + '\r\n');
    await command('touch /spool/pipe-limit' + ' | cat'.repeat(8), 'up to eight pipeline commands');
    await command('echo $?', '\r\n2\r\n');
    await command('test -e /spool/pipe-limit', prompt);
    await command('echo $?', '\r\n1\r\n');
    console.log('Passed: eight-stage pipelines carry spilled binary input and reject a ninth stage before execution.');
    await command('md5 /spool/absent', 'No such file');
    await command('echo $?', '\r\n1\r\n');
    await command('man 1 md5 | head -n 5', 'calculate an MD5 message digest');
    const rootNotes = '/root/README';
    const notes = readFileSync('rootfs' + rootNotes, 'utf8');
    assert.ok(notes.length > 2560);
    const notesDigest = '\r\n' + hash(notes) + '\r\n';
    const lastLine = notes.trimEnd().split('\n').at(-1);
    await command('LASTLINE=$(cat /root/README | tail -n 1) && echo "$LASTLINE"', '\r\n' + lastLine + '\r\n');
    await command('unset LASTLINE', prompt);
    await command('head -n 1 ' + rootNotes, '\r\n286BSD console home\r\n');
    const lastLines = notes.trimEnd().split('\n').slice(-5).join('\r\n');
    await command('tail -n 5 ' + rootNotes, '\r\n' + lastLines + '\r\n');
    await command('md5 -q ' + rootNotes, notesDigest);
    await command('cat ' + rootNotes + ' | md5', notesDigest);
    await command('cp ' + rootNotes + ' /spool/root-notes', prompt);
    await command('md5 -q /spool/root-notes', notesDigest);
    await command('cc -o /spool/read-root /usr/src/usr.bin/fdcat/fdcat.c', 'cc: wrote /spool/read-root');
    await command('/spool/read-root ' + rootNotes + ' | md5', notesDigest);
    console.log('Passed: oversized stock notes stream through shell, CF copy, pipelines and native descriptors.');
    const services = '/etc/services';
    const serviceText = readFileSync('rootfs' + services);
    const serviceDigest = '\r\n' + hash(serviceText) + '\r\n';
    await command('cat ' + services + ' | md5', serviceDigest);
    await command('md5 -q ' + services, serviceDigest);
    await command('/spool/read-root ' + services + ' | md5', serviceDigest);
    console.log('Passed: the whole-file, streamed, and native paths agree on packed stock files.');
    const extraBank = execFileSync(process.execPath, ['tools/rootfs.mjs', '--disk-extra']);
    let extraPath, extraBytes;
    for (const entry of readdirSync('rootfs', { recursive: true, withFileTypes: true })) {
      if (!entry.isFile()) continue;
      const local = join(entry.parentPath, entry.name);
      const bytes = readFileSync(local);
      if (bytes.length <= sectorBytes || !extraBank.includes(bytes)) continue;
      extraPath = local.slice('rootfs'.length);
      extraBytes = bytes;
      break;
    }
    assert.ok(extraPath, 'Expected a multi-sector stock file in the extra root extent');
    const extraDigest = '\r\n' + hash(extraBytes) + '\r\n';
    await command('cat ' + extraPath + ' | md5', extraDigest);
    await command('md5 -q ' + extraPath, extraDigest);
    await command('/spool/read-root ' + extraPath + ' | md5', extraDigest);
    await command('man cat | head -n 5', 'cat [-benstuv] [--] [FILE ...]');
    await command('whatis cat', 'cat(1) - copy, number or squeeze lines from a file');
    console.log('Passed: shell and native reads agree on the extra root extent, and man finds the new cat page.');
    for (const name of ['awk', 'cron', 'fetch', 'jot']) {
      const path = '/usr/share/man/man1/' + name + '.1';
      await command('md5 -q ' + path, '\r\n' + hash(readFileSync('rootfs' + path)) + '\r\n');
      await command('man ' + name + ' | head -n 1', '\r\n' + name.toUpperCase() + '(1)');
    }
    await command('ls -1 /usr/share/man/man1 | grep -Fx jot.1 | wc -l', '\r\n1\r\n');
    console.log('Passed: source-index manuals retain their bytes, headers, and unique directory entries.');
  });
  writeFileSync(disk, clean);
  console.log('Passed: md5 agrees with the host for padding boundaries, piped text, and a 32,767-byte CF file.');
}

async function checkSourceExtents(command) {
  for (const [source, guest] of [
    ['src/as-preprocess.inc', '/usr/src/sys/kern/as-preprocess.inc'],
    ['ports/extra/Makefile.cf', '/usr/src/ports/extra/Makefile.cf'],
    ['ports/extra/paste.c', '/usr/src/ports/extra/paste.c'],
  ]) {
    const sum = execFileSync('cksum', [source], { encoding: 'utf8' }).trim().split(/\s+/, 2).join(' ');
    await command('cksum ' + guest, '\r\n' + sum + ' ' + guest + '\r\n');
  }
  console.log('Passed: mounted kernel sources and port Makefiles preserve the exact checkout bytes.');
  const image = readFileSync(disk);
  const partitionStart = image.readUInt32LE(454);
  const partitionSectors = image.readUInt32LE(458);
  const header = (partitionStart + sourceLba) * sectorBytes;
  const packed = image[header + 14] === 0x32;
  const rootSectors = execFileSync(process.execPath, ['tools/rootfs.mjs', '--disk']).length / sectorBytes;
  const rootExtraSectors = execFileSync(process.execPath, ['tools/rootfs.mjs', '--disk-extra']).length / sectorBytes;
  const afterRoot = Math.max(rootSourceLba, rootLba + rootSectors);
  const bootstrapLength = image.readUInt16LE((partitionStart + 1024) * sectorBytes + 16);
  const afterBootstrap = 1024 + Math.ceil(bootstrapLength / sectorBytes);
  const kernelEnd = bootLba + 1 + image.readUInt16LE((partitionStart + bootLba) * sectorBytes + 16);
  const firstTail = spoolLba + (wide ? wideGroupCount : groupCount) * groupSectors;
  const count = image.readUInt16LE(header + 20);
  const overlays = shell ? shellBinary(readFileSync(shell)).overlays : [];
  const targets = [];
  if (image[header + 26] & 4) {
    targets.push({
      name: 'source files past the spool groups',
      matches: ({ lba, size }) => lba >= firstTail && size > sectorBytes,
    });
    if (!wide && partitionSectors > volumeSectors) {
      const previousLimit = partitionSectors > legacySourceVolumeSectors ? legacySourceVolumeSectors : volumeSectors;
      targets.push({
        name: 'source files in the additional narrow partition space',
        optional: true,
        matches: ({ lba, position, size }) => lba * sectorBytes + position + size > previousLimit * sectorBytes,
      });
    }
    if (wide && partitionSectors > wideVolumeSectors) {
      targets.push({
        name: 'source files beyond the original wide partition limit',
        optional: true,
        matches: ({ lba, position, size }) => lba * sectorBytes + position + size > wideVolumeSectors * sectorBytes,
      });
    }
  }
  if (image[header + 26] & 16) {
    targets.push({
      name: 'source files between root assets and bootstrap records',
      matches: ({ lba }) => lba >= afterRoot && lba < 1024,
    });
  }
  if (packed) {
    if (image[header + 26] & 64) {
      targets.push({
        name: 'source files in unused sectors after the boot kernel',
        matches: ({ lba }) => lba >= kernelEnd && lba < bootLba + 1 + bootMax,
      });
    }
    if (image[header + 26] & 32) {
      assert.ok(!shell, 'A disk-loaded shell must keep the shell template region');
      targets.push({
        name: 'source files in the unused shell template region',
        matches: ({ lba }) => lba >= shellLba && lba < shellEnd,
      });
    }
    if ((image[header + 26] & 2) && afterBootstrap < 1152) {
      targets.push({
        name: 'source files in unused sectors after the bootstrap records',
        matches: ({ lba }) => lba >= afterBootstrap && lba < 1152,
      });
    }
    targets.push({
      name: 'unaligned source files spanning sectors',
      matches: ({ position, size }) => position !== 0 && size > sectorBytes,
    });
  }
  if (!targets.length) return;
  const entries = [];
  for (let index = 0; index < count; index++) {
    const record = header + sectorBytes + index * 64;
    const address = image.readUInt16LE(record + 62);
    const lba = packed ? address & 0x7fff : address;
    const position = packed ? (address >>> 15) * 256 + image[record + 59] : 0;
    const size = image.readUInt16LE(record + 60);
    if (!size) continue;
    const end = lba + Math.ceil((position + size) / sectorBytes);
    assert.ok(end <= bootLba || lba >= kernelEnd, 'Source record overlaps the boot kernel');
    assert.ok(end <= rootLba || lba >= afterRoot, 'Source record overlaps CF root data');
    assert.ok(end <= spoolLba - rootExtraSectors || lba >= spoolLba, 'Source record overlaps extra CF root data');
    assert.ok(end <= 1024 || lba >= afterBootstrap, 'Source record overlaps bootstrap data');
    for (const overlay of overlays) {
      assert.ok(end <= overlay.lba || lba >= overlay.lba + overlay.count,
        'Source record overlaps ' + overlay.label);
    }
    if (size > 32767) continue;
    const name = image.toString('ascii', record + 1, image.indexOf(0, record + 1));
    const start = (partitionStart + lba) * sectorBytes + position;
    entries.push({ lba, position, size, name, start });
  }
  if (shell) await command('cc -o /spool/read-source /usr/src/usr.bin/fdcat/fdcat.c',
    'cc: wrote /spool/read-source');
  for (const target of targets) {
    const matching = entries.filter(target.matches);
    // On split images, a stock root file shadows a source volume manual.
    const entry = matching.find(({ name }) => !shell || !existsSync(join('rootfs', name.slice(1))));
    if (!entry && matching.length) continue;
    if (!entry && target.optional) continue;
    assert.ok(entry, 'Missing fixture for ' + target.name);
    const { start, size, name } = entry;
    const output = join(scratch, 'source-extent');
    writeFileSync(output, image.subarray(start, start + size));
    const sum = execFileSync('cksum', [output], { encoding: 'utf8' }).trim().split(/\s+/, 2).join(' ');
    await command('cksum ' + name, '\r\n' + sum + ' ' + name + '\r\n');
    if (shell) {
      const native = await command('/spool/read-source ' + name + ' | cksum', '\r\n' + sum);
      assert.ok(native.split('\r\n').some(line => line.trimEnd() === sum), native);
    }
    console.log('Passed: ' + target.name + ' stream through shell and native file reads.');
  }
  if (shell) await command('rm /spool/read-source', prompt);
}

async function checkCEscapes(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'escapes.c');
  const files = [
    ['escapes.c', String.raw`#define JOINED "CF" " string"
int main(void) {
if ('\377'!=255 || '\x2A'!='*' || '\12'!='\n' || '\?'!='?') return 1;
if (sizeof("\0\01\376\x0042G\f\a\v\x0a")!=10) return 2;
if (write(1,"\0\01\376" /* join decoded bytes */
            "\x0042G\f\a\v\x0a",9)!=9) return 3;
if (sizeof("" "A\0" "B")!=4) return 4;
printf("\045" "d %" "\x63\012",42,'\x21');
puts(JOINED);
return 0;
}
`],
    ...['\\x', '\\x100', '\\400', '\\q'].map((escape, index) =>
      ['bad-escape' + index + '.c', 'int main(void) { return \'' + escape + '\'; }\n']),
  ];
  for (const [name, text] of files) {
    writeFileSync(source, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  for (const [name, text] of [
    ['splice.h', '#define FROM_HEADER 1\\\r\n3\r\n'],
    ['splice.c', [
      '#include "splice.h"', '#define FROM_SOURCE 2\\', '9',
      'int main(void) {', 'puts("line\\', 'splice");',
      '// This comment continues.\\', 'This is still a comment.',
      'return FROM_HEADER + FROM_SOURCE;', '}', '',
    ].join('\n')],
  ]) {
    writeFileSync(source, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/escapes /spool/escapes.c', 'cc: wrote /spool/escapes');
    for (const [name] of files.slice(1)) {
      await command('cc -o /spool/escapes /spool/' + name, 'cc: source line ');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('/spool/escapes > /spool/decoded', prompt);
    await command('echo $?', '\r\n0\r\n');
    const encoded = await command('uuencode /spool/decoded ESCAPES', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'ESCAPES'),
      Buffer.concat([Buffer.from([0, 1, 254, 66, 71, 12, 7, 11, 10]), Buffer.from('42 !\nCF string\n')]));
    await command('cc -o /spool/splice /spool/splice.c', 'cc: wrote /spool/splice');
    await command('/spool/splice', '\r\nlinesplice\r\n');
    await command('echo $?', '\r\n42\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native C decodes named, octal and hexadecimal escapes, including printf directives and sizeof.');
  console.log('Passed: native C joins LF and CRLF continuations in source, headers, strings, and line comments.');
}

async function checkViYank(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'yank-text');
  const large = Buffer.from('a'.repeat(100) + '\n' + 'B' + 'x'.repeat(5772) + '\n');
  for (const [name, text] of [
    ['yank-lf', 'alpha\nbeta'],
    ['yank-large', large],
  ]) {
    writeFileSync(source, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('write /spool/yank-crlf first', prompt);
    await command('append /spool/yank-crlf second', prompt);
    await command('append /spool/yank-crlf third', prompt);
    await command('vi /spool/yank-crlf', 'Normal  i Insert', false);
    guest.stdin.write('yypu:wq\r');
    await expect(prompt);
    await command('cat /spool/yank-crlf', '\r\nfirst\r\nsecond\r\nthird\r\n');
    await command('vi /spool/yank-crlf', 'Normal  i Insert', false);
    guest.stdin.write('yyPjjddp:wq\r');
    await expect(prompt);
    await command('cat /spool/yank-crlf', '\r\nfirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('vi /spool/yank-lf', 'Normal  i Insert', false);
    guest.stdin.write('Gyyp:wq\r');
    await expect(prompt);
    const lf = await command('uuencode /spool/yank-lf YANK', '\r\nend\r\n');
    assert.deepEqual(decodeUu(lf, 'YANK'), Buffer.from('alpha\nbeta\nbeta\n'));
    await command('vi /spool/yank-large', 'Normal  i Insert', false);
    guest.stdin.write('yyjxp');
    await expect('Buffer full', false);
    guest.stdin.write('u:wq\r');
    await expect(prompt);
    const restored = await command('uuencode /spool/yank-large LARGE', '\r\nend\r\n');
    assert.deepEqual(decodeUu(restored, 'LARGE'), large);
    await command('vi /spool/yank-crlf', 'Normal  i Insert', false);
    guest.stdin.write('rF:w /spool/edit copy\r');
    await expect('Wrote copy', false);
    guest.stdin.write(':q\r');
    await expect('Unsaved changes', false);
    guest.stdin.write(':wq /spool/edit copy\r');
    await expect('Cannot save file', false);
    guest.stdin.write('rZ:wq /spool/exit copy\r');
    await expect(prompt);
    await command('cat /spool/edit copy', '\r\nFirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('cat /spool/exit copy', '\r\nZirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('mkdir /spool/vi-destination', prompt);
    await command('vi /spool/yank-crlf', 'Normal  i Insert', false);
    guest.stdin.write('rB:w! "/spool/edit copy"\r');
    await expect('Wrote copy', false);
    guest.stdin.write(':q\r');
    await expect('Unsaved changes', false);
    guest.stdin.write(':wq! /spool/vi-destination\r');
    await expect('Cannot save file', false);
    guest.stdin.write(':wq! "/spool/exit copy"\r');
    await expect(prompt);
    await command('cat /spool/edit copy', '\r\nBirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('cat /spool/exit copy', '\r\nBirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('test -d /spool/vi-destination && echo directory-preserved', '\r\ndirectory-preserved\r\n');
    await command('cat /spool/yank-crlf', '\r\nfirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('vi /spool/yank-crlf', 'Normal  i Insert', false);
    guest.stdin.write('rR:w! /spool/yank-crlf\r:q\r');
    await expect(prompt);
    await command('cat /spool/yank-crlf', '\r\nRirst\r\nfirst\r\nthird\r\nsecond\r\n');
    await command('vi /spool/yank-large', 'Normal  i Insert', false);
    guest.stdin.write(':wq! "/spool/exit copy"\r');
    await expect(prompt);
    const digest = createHash('md5').update(large).digest('hex');
    await command('md5 -q "/spool/exit copy"', '\r\n' + digest + '\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: vi yanks and puts lines, puts deleted text, and preserves undo after a full-buffer failure.');
  console.log('Passed: vi writes named copies, requires force to replace them, and quits only after a successful write.');
}

async function checkViFind(serial) {
  const clean = readFileSync(disk);
  try {
    await withGuest(serial, async (guest, expect, command) => {
      await expect(prompt);
      await command('write /spool/find-byte one x two x three x end', prompt);
      await command('append /spool/find-byte Z next line', prompt);
      await command('vi /spool/find-byte', 'Normal  i Insert', false);
      guest.stdin.write('2fxrB;rC,rAfZrP$FBrQf\x1brR:wq\r');
      await expect(prompt);
      await command('cat /spool/find-byte', '\r\none P two R three C end\r\nZ next line\r\n');
      await command('vi /spool/find-byte', 'Normal  i Insert', false);
      guest.stdin.write('G0;rW:wq\r');
      await expect(prompt);
      await command('cat /spool/find-byte', '\r\none P two R three C end\r\nW next line\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: vi finds counted characters on the current line, reverses repeats, and resets the motion when reopened.');
}

async function checkCompactArgs(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'compact-args.c');
  writeFileSync(source, [
    'int check(int a, int b, int c, int d, char *p) {',
    '    if (a != 127 || b != 128 || c != -128 || d != -129) return 1;',
    '    return *p;',
    '}',
    'int main(void) {',
    '    char *p = "*";',
    '    if (check(127,128,0xff80,0xff7f,"*") != 42) return 2;',
    '    return check(127,128,0xff80,0xff7f,p);',
    '}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'compact.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/compact /spool/compact.c', 'cc: wrote /spool/compact');
    await command('/spool/compact', prompt);
    await command('echo $?', '\r\n42\r\n');
    const encoded = await command('uuencode /spool/compact ARGS', '\r\nend\r\n');
    const program = decodeUu(encoded, 'ARGS');
    const pushes = Buffer.from([0x6a, 127, 0x68, 128, 0, 0x6a, 128, 0x68, 127, 255]);
    for (const [pointer, description] of [
      [Buffer.from([0x68]), 'literal address'],
      [Buffer.from([0xff, 0x76]), 'local pointer'],
    ]) {
      const position = program.indexOf(Buffer.concat([pushes, pointer]), 8);
      assert.ok(position >= 8, `Expected immediate pushes followed by a direct ${description} push`);
      assert.equal(program[position + pushes.length + 3], 0xe8, 'Expected the helper call immediately after the arguments');
    }
  });
  writeFileSync(disk, clean);
  console.log('Passed: native C pushes signed byte and word arguments, literal addresses and local pointers directly.');
}

async function checkViRead(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'read-text');
  const undo = Buffer.from('alpha\nbeta\ngamma\n');
  for (const [name, text] of [
    ['read-base', 'first\r\nlast'],
    ['insert text', 'insert LF\nend'],
    ['read-undo', undo],
    ['read-empty', ''],
    ['read-large', 'x'.repeat(1025)],
  ]) {
    writeFileSync(source, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('vi /spool/read-base', 'Normal  i Insert', false);
    guest.stdin.write('yy:read "/spool/insert text"\r');
    await expect('insert LF', false);
    guest.stdin.write('upG:r "/spool/insert text"\r:wq\r');
    await expect(prompt);
    const saved = await command('uuencode /spool/read-base INSERT', '\r\nend\r\n');
    assert.deepEqual(decodeUu(saved, 'INSERT'), Buffer.from('first\r\nfirst\r\nlast\r\ninsert LF\nend\r\n'));
    await command('vi /spool/read-undo', 'Normal  i Insert', false);
    guest.stdin.write('dd:r /spool/missing\r');
    await expect('Cannot read file', false);
    guest.stdin.write(':r /spool/read-empty\r');
    await expect('Empty file', false);
    guest.stdin.write(':r /spool/read-large\r');
    await expect('Buffer full', false);
    guest.stdin.write('u:wq\r');
    await expect(prompt);
    const restored = await command('uuencode /spool/read-undo RESTORED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(restored, 'RESTORED'), undo);
  });
  writeFileSync(disk, clean);
  console.log('Passed: vi reads a named file after the current line and preserves yank and undo state across rejected reads.');
}

async function checkViNumbers(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'numbered-text');
  const original = 'head\n' + '0123456789'.repeat(12) + '\nlast\n';
  writeFileSync(source, original);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'numbered-text', source]);
  const counted = Array.from({ length: 12 }, (_, i) => (i === 9 ? '  ' : '') + 'line ' + (i + 1));
  writeFileSync(source, counted.join('\n') + '\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'counted-text', source]);
  writeFileSync(source, 'abcdefghi\r\nxyz\r\n\r\nlast\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'counted-bytes', source]);
  writeFileSync(source, 'other\tname\t1\n'.repeat(39) + 'xx\n' +
    'line-ten\tcounted-text\t10\r\n' + 'invalid\tcounted-text\t:q!\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'tags', source]);
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('vi /spool/numbered-text', 'Normal  i Insert', false);
    guest.stdin.write(':set number\r');
    await expect('     3  last', false);
    guest.stdin.write('j');
    await expect('\x1b[2;9H', false);
    guest.stdin.write('$');
    await expect('\x1b[2;79H', false);
    guest.stdin.write(':set nonu\r0');
    await expect('\x1b[2;1H', false);
    guest.stdin.write(':q\r');
    await expect(prompt);
    await command('vi /spool/numbered-text', 'Normal  i Insert', false);
    guest.stdin.write(':q\r');
    await expect(prompt);
    const saved = await command('uuencode /spool/numbered-text NUMBERS', '\r\nend\r\n');
    assert.deepEqual(decodeUu(saved, 'NUMBERS'), Buffer.from(original));
    await command('vi /spool/counted-text', 'Normal  i Insert', false);
    guest.stdin.write('2jrX2krY10GrZ2k0rW99999GrQ:wq\r');
    await expect(prompt);
    const moved = await command('uuencode /spool/counted-text COUNTED', '\r\nend\r\n');
    counted[0] = 'Yine 1';
    counted[2] = 'Xine 3';
    counted[7] = 'Wine 8';
    counted[9] = '  Zine 10';
    counted[11] = 'Qine 12';
    assert.deepEqual(decodeUu(moved, 'COUNTED'), Buffer.from(counted.join('\n') + '\n'));
    await command('vi +10 /spool/counted-text', 'Normal  i Insert', false);
    guest.stdin.write('rV:wq\r');
    await expect(prompt);
    await command('vi + /spool/counted-text', 'Normal  i Insert', false);
    guest.stdin.write('rL:wq\r');
    await expect(prompt);
    await command('vi +bogus /spool/counted-text', 'usage: vi');
    await command('cd /spool', prompt);
    await command('vi -t invalid', 'vi: no matching numeric tag');
    await command('vi -t line-ten', 'Normal  i Insert', false);
    guest.stdin.write('rT:wq\r');
    await expect(prompt);
    await command('write +notes plus filename', prompt);
    await command('vi ./+notes', 'Normal  i Insert', false);
    guest.stdin.write('rP:wq\r');
    await expect(prompt);
    await command('cat ./+notes', '\r\nPlus filename\r\n');
    const opened = await command('uuencode counted-text COUNTED', '\r\nend\r\n');
    counted[9] = '  Tine 10';
    counted[11] = 'Line 12';
    assert.deepEqual(decodeUu(opened, 'COUNTED'), Buffer.from(counted.join('\n') + '\n'));
    await command('vi /spool/counted-bytes', 'Normal  i Insert', false);
    guest.stdin.write('4l2h3xuu9999lrQj9999h9999xj2xG2l2x:wq\r');
    await expect(prompt);
    const deleted = await command('uuencode /spool/counted-bytes BYTES', '\r\nend\r\n');
    assert.deepEqual(decodeUu(deleted, 'BYTES'), Buffer.from('abfghQ\r\n\r\n\r\nla\n'));
  });
  writeFileSync(disk, clean);
  console.log('Passed: vi handles counted motions and deletions, toggles line numbers, and keeps the cursor aligned.');
}

async function checkViSubstitute(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'substitute-text');
  const original = Buffer.from('old old\r\nold /raw/\nlast old old');
  const large = Buffer.from('old\n' + 'x'.repeat(509));
  const grow = large.subarray(0, 512);
  const joinOriginal = Buffer.from('first\r\n \t second\nthird');
  const joinLong = Buffer.from('first\n' + ' '.repeat(512) + 'second');
  for (const [name, content] of [['substitute', original], ['sub-undo', original], ['sub-limit', large],
    ['sub-grow', grow], ['join-lines', joinOriginal], ['join-limit', joinLong],
    ['open-above', Buffer.from('alpha\r\nbeta\nlast')]]) {
    writeFileSync(source, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('vi /spool/substitute', 'Normal  i Insert', false);
    guest.stdin.write(':s/old/new/\r:%s/old/wider/g\r:2\r');
    guest.stdin.write(String.raw`:s/\/raw\//\//` + '\r:3\r:s/wider/narrow/\r:wq\r');
    await expect(prompt);
    const edited = await command('uuencode /spool/substitute EDITED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(edited, 'EDITED'), Buffer.from('new wider\r\nwider /\nlast narrow wider'));

    await command('vi /spool/sub-undo', 'Normal  i Insert', false);
    guest.stdin.write(':%s/old/x/\r:w\r:%s/missing/no/g\r');
    await expect('Pattern not found', false);
    guest.stdin.write('uu:w /spool/sub-redo\ru:wq\r');
    await expect(prompt);
    const undone = await command('uuencode /spool/sub-undo UNDONE', '\r\nend\r\n');
    assert.deepEqual(decodeUu(undone, 'UNDONE'), original);
    const redone = await command('uuencode /spool/sub-redo REDONE', '\r\nend\r\n');
    assert.deepEqual(decodeUu(redone, 'REDONE'), Buffer.from('x old\r\nx /raw/\nlast x old'));

    await command('vi /spool/join-lines', 'Normal  i Insert', false);
    guest.stdin.write('J:w /spool/joined\ru:wq\r');
    await expect(prompt);
    const joined = await command('uuencode /spool/joined JOINED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(joined, 'JOINED'), Buffer.from('first second\nthird'));
    const restored = await command('uuencode /spool/join-lines RESTORED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(restored, 'RESTORED'), joinOriginal);
    await command('vi /spool/join-limit', 'Normal  i Insert', false);
    guest.stdin.write('J');
    await expect('Join exceeds the 512-byte undo buffer', false);
    guest.stdin.write(':q\r');
    await expect(prompt);
    const unchanged = await command('uuencode /spool/join-limit UNCHANGED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(unchanged, 'UNCHANGED'), joinLong);

    await command('vi /spool/open-above', 'Normal  i Insert', false);
    guest.stdin.write('O\x1buOabove\x1bj02lD:w /spool/cut-line\ru:wq\r');
    await expect(prompt);
    const cut = await command('uuencode /spool/cut-line CUT', '\r\nend\r\n');
    assert.deepEqual(decodeUu(cut, 'CUT'), Buffer.from('above\r\nal\r\nbeta\nlast'));
    const opened = await command('uuencode /spool/open-above OPENED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(opened, 'OPENED'), Buffer.from('above\r\nalpha\r\nbeta\nlast'));

    for (const [name, content] of [['sub-limit', large], ['sub-grow', grow]]) {
      await command('vi /spool/' + name, 'Normal  i Insert', false);
      guest.stdin.write(':%s/old/wide/g\r');
      await expect('Substitution range exceeds 512 bytes', false);
      guest.stdin.write(':q\r');
      await expect(prompt);
      const preserved = await command('uuencode /spool/' + name + ' PRESERVED', '\r\nend\r\n');
      assert.deepEqual(decodeUu(preserved, 'PRESERVED'), content);
    }
  });
  writeFileSync(disk, clean);
  console.log('Passed: vi substitutes literal text in a line or the buffer, preserves mixed endings, and undoes changes after a rejected search.');
  console.log('Passed: vi joins adjacent lines, restores mixed line endings on undo, and preserves oversized joins.');
  console.log('Passed: vi opens a line above and deletes through end of line while preserving line endings on undo.');
}

async function checkIdentity(serial) {
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('id', '\r\nuid=0(root) gid=0(wheel) groups=0(wheel)\r\n');
    await command('id 2', '\r\nuid=2(operator) gid=5(operator) groups=5(operator)\r\n');
    await command('id -G games', '\r\n13\r\n');
    await command('id -g -n 1000', '\r\nguest\r\n');
    await command('id -ru', '\r\n0\r\n');
    await command('id -un -- operator', '\r\noperator\r\n');
    await command('groups', '\r\nwheel\r\n');
    await command('groups guest', '\r\nguest\r\n');
    await command('id -ug', 'usage: id');
    await command('echo $?', '\r\n1\r\n');
    await command('id absent', 'id: unknown user');
    await command('echo $?', '\r\n1\r\n');
  });
  console.log('Passed: id and groups report the current or a named account with its correct group.');
}

async function checkSedAddresses(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'sed-lines');
  const longLine = 'x'.repeat(730) + '\n';
  writeFileSync(source, 'first\r\n' + longLine + 'third\r\nlast\r\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'sed-lines', source]);
  const numbered = Array.from({ length: 200 }, (_, index) => `line ${index + 1}\r\n`);
  writeFileSync(source, numbered.join(''));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'sed-numbered', source]);
  const patternLines = ['(root)', 'rootroot', 'usr/share', 'side', 'path+file'];
  writeFileSync(source, patternLines.join('\r\n') + '\r\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'sed pattern', source]);
  const regexpLines = 'aaa\r\naaab\r\nbbb\r\nabz\r\nabx\r\n7 123\r\nlast';
  writeFileSync(source, regexpLines);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'sed-regexp', source]);
  writeFileSync(source, 'x'.repeat(6383) + '\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'sed-long', source]);
  const denseStage = 's/' + Array.from({ length: 12 }, (_, i) =>
    '[' + String.fromCharCode(65 + i) + ']').join('') + 'a'.repeat(50) + '/b/\n';
  const configSed = String.raw`s/%@/@@/; s/@%/@@/; s/%g$/@g/; /@g$/s/[\\&%]/\\&/g;` +
    '\n s/@@/%@/; s/@@/@%/; s/@g$/%g/';
  const configInput = 's%@VAR@%A&B%g\ns%@NAME@%literal%g\n';
  const configured = Array.from({ length: 90 }, (_, index) => `value${index}`);
  for (const [name, script] of [
    ['sed script', '# Selection\r\n\r\n  s/^th(i|e)rd$/third row/p  \r\n# End'],
    ['sed-empty-script', '# Pass through\n'],
    ['sed-two-script', 'p\nd\n'],
    ['sed-program', '# Ordered substitutions\r\n  s/^th(i|e)rd$/third row/  \n\ns/row/line/p\r\n'],
    ['sed-stage-a', 's/third/change/'],
    ['sed-stage-b', 's/last/changed/'],
    ['sed-too-many', 'p\n'.repeat(97)],
    ['sed-wide-script', ('# ' + 'x'.repeat(89) + '\n').repeat(20) + 's/first/FIRST/\n'],
    ['sed-over-workspace', ('# ' + 'x'.repeat(89) + '\n').repeat(48)],
    ['sed-dense-four', denseStage.repeat(4)],
    ['sed-dense-eight', denseStage.repeat(8)],
    ['sed-long-script', 's/a/' + 'x'.repeat(159) + '/'],
    ['sed-config.sh', `sed '${configSed}' <<'EOF'\n${configInput}EOF\n`],
    ['sed-config-set', configured.map((value, index) => `s%@var${index}@%${value}%g\n`).join('')],
    ['sed-config-template', configured.map((_, index) => `@var${index}@`).join(' ') + '\n'],
    ['sed-insert', ['# Header', '1i\\', '# Added before first;  ', '3i\\',
      'first part\\', 'second part  ', 's/last/LAST/', ''].join('\r\n')],
    ['sed-insert.sh', ['sed -n \'/^first$/i\\', 'chosen; as text  \' /spool/sed-lines', ''].join('\n')],
    ['sed-append', ['/^first$/a\\', 'queued first  ', '1i\\', 'inserted',
      '1a\\', 'queued\\', 'second', 's/^first$/FIRST/', ''].join('\r\n')],
    ['sed-append-stop', ['1a\\', 'after delete', '1d', '3a\\', 'after quit',
      '3q', '3a\\', 'unreachable', ''].join('\n')],
    ['sed-append-all', 'a\\\ntail\n'.repeat(96)],
    ['sed-change', '2,3c\\\nchanged  \\\nsecond line\ns/last/LAST/\n'],
    ['sed-change-eof', 'a\\\nafter\n2,9c\\\nchanged\na\\\nlast stage\n'],
    ['sed-change-stop', '4q\n2,9c\\\nchanged\n'],
    ['sed-change.sh', "sed '/^third$/c\\\nchanged' /spool/sed-lines\n"],
    ['sed-recipe.mk', 'all:\n\t@echo xx | sed -e "s/x/$$PART/g; s/no/$$PART/; s/none/$$PART/"; echo recipe-intact\n'],
  ]) {
    writeFileSync(source, script);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command("echo 'a test' | sed 's/a test/a result/'", '\r\na result\r\n');
    const replacement = 'q'.repeat(82);
    await command(`PART=${replacement}`, prompt);
    await command('echo xx | sed -e "s/x/$PART/g; s/no/$PART/" | (eval "sed s/q/Z/")',
      '\r\nZ' + 'q'.repeat(163) + '\r\n');
    await command('echo xx | sed -e "s/x/$PART/g; s/no/$PART/; s/none/$PART/"',
      '\r\n' + replacement.repeat(2) + '\r\n');
    await command('echo xx | sed -e "s/x/$PART/g; s/a/$PART/; s/b/$PART/; s/c/$PART/; s/d/$PART/"',
      'sh: invalid or long parameter expansion');
    const recipe = await command('make -f /spool/sed-recipe.mk', '\r\nrecipe-intact\r\n');
    assert.match(recipe, /sh: invalid or long parameter expansion/);
    await command('unset PART', prompt);
    await command("echo 'one/one' | sed 's|one|<&>|g'", '\r\n<one>/<one>\r\n');
    await command(String.raw`echo 'a/b a/b' | sed 's/a\/b/\&-&/'`, '\r\n&-a/b a/b\r\n');
    await command(String.raw`echo 'before\after' | sed 's|\\|/|'`, '\r\nbefore/after\r\n');
    await command(String.raw`echo 'a|b' | sed 's|a\|b|\||'`, '\r\n|\r\n');
    await command("echo ac_cv_cc=cc | sed -n 's/^\\(.*\\)=\\(.*\\)/\\1=${\\1=\\2}/p'",
      '\r\nac_cv_cc=${ac_cv_cc=cc}\r\n');
    await command(String.raw`echo abab ab | sed -E -e 's/(a(b)){2,3}/[\1:\2]/' -e 's/ (a)(b)$/ \2\1/'`,
      '\r\n[ab:b] ba\r\n');
    await command(String.raw`echo abab | sed -E 's/(a(b)){2,3}/[\1:\2]/'`, '\r\n[ab:b]\r\n');
    await command(String.raw`echo abb | sed -E 's/((a)?b)*/[\1:\2]/'`, '\r\n[b:]\r\n');
    await command(String.raw`echo a | sed -E 's/(b)?(a)/<\1\2> \\1 \& &/'`, '\r\n<a> \\1 & a\r\n');
    await command(String.raw`echo a | sed 's/a/\1/'`, 'sed: invalid regular expression');
    await command('echo $?', '\r\n1\r\n');
    await command(String.raw`sed 's|foo|dangling\' /spool/sed-lines`, 'usage: sed');
    await command('echo $?', '\r\n1\r\n');
    await command("sed '1,90d;2,3q' /spool/sed-lines > /spool/sed-stderr", 'usage: sed');
    await command('echo $?', '\r\n1\r\n');
    await command('wc -c /spool/sed-stderr', '0 /spool/sed-stderr');
    await command('rm /spool/sed-stderr', prompt);
    await command('sed q /spool/sed-lines', '\r\nfirst\r\nat286% ');
    await command('sed -e 3q /spool/sed-lines', '\nthird\r\nat286% ');
    const quiet = 'sed -e 3q -n -- /spool/sed-lines';
    assert.equal(await command(quiet, prompt), quiet + '\r\n' + prompt);
    await command("echo one | sed -e's|one|two|'", '\r\ntwo\r\n');
    await command("echo one | sed ''", '\r\none\r\n');
    await command("echo one | sed -e '' -e 's/one/two/'", '\r\ntwo\r\n');
    await command("sed -e '/^third$/q' /spool/sed-lines", '\nthird\r\nat286% ');
    await command('sed 1,2q /spool/sed-lines', 'usage: sed');
    await command('sed -e q -e q /spool/sed-lines', '\r\nfirst\r\nat286% ');
    await command('sed -e 3q -e q /spool/sed-lines', '\r\nfirst\r\nat286% ');
    await command("echo one | sed 's;one;a;; s/a/A/'", '\r\nA\r\n');
    await command("echo one | sed 's/one/a;b/; s/b/B/'", '\r\na;B\r\n');
    const configOutput = execFileSync('sed', [configSed], { input: configInput, encoding: 'ascii' })
      .replaceAll('\n', '\r\n');
    await command('sh /spool/sed-config.sh', '\r\n' + configOutput + prompt);
    await command('sh /spool/sed-insert.sh', '\r\nchosen; as text  \r\nat286% ');
    await command('sh /spool/sed-change.sh', '\r\nchanged\r\nlast\r\nat286% ');
    await command("echo third | sed -nEf '/spool/sed script'", '\r\nthird row\r\n');
    await command('sed -nE -f "/spool/sed script" /spool/sed-lines', '\r\nthird row\r\n');
    await command('echo first | sed -n -e p -f /spool/sed-empty-script', '\r\nfirst\r\nat286% ');
    await command("echo third | sed -f /spool/sed-stage-a -e 's/change/last/' -f /spool/sed-stage-b -e 's/changed/end/'",
      '\r\nend\r\nat286% ');
    for (const name of ['sed-too-many', 'sed-long-script']) {
      await command('sed -f /spool/' + name + ' /spool/sed-lines', 'sed: limit of 96 commands');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('sed -f /spool/sed-over-workspace /spool/sed-lines', 'sed: script exceeds workspace');
    await command('echo $?', '\r\n1\r\n');
    await command('sed -f /spool/sed-dense-four /spool/sed-lines', '\r\nfirst\r\n');
    await command('sed -f /spool/sed-dense-eight /spool/sed-lines', 'sed: script exceeds workspace');
    await command('echo $?', '\r\n1\r\n');
    await command("echo a | sed -e 's/a/b/' -e 's/b/c/' -e 's/c/d/' -e 's/d/e/' " +
      "-e 's/e/f/' -e 's/f/g/' -e 's/g/h/' -e 's/h/i/'", '\r\ni\r\n');
    await command("echo aa aa | sed -n -e 's/a*/X/gp' -e 's/X/XY/p'", '\r\nX X\r\nXY X\r\n');
    await command("sed -e 's/first/first/p' -e 's/[a-/Z/' /spool/sed-lines", 'sed: invalid regular expression');
    await command('echo $?', '\r\n1\r\n');
    await command("sed -e 's/x/xxxx/g' -e 's/x/y/' /spool/sed-lines", 'sed: pattern space exceeds 1024 bytes');
    await command('echo $?', '\r\n2\r\n');
    await command("sed -e 's/x/x/' -e 's/x/y/' /spool/sed-long", 'sed: input line too long');
    await command('echo $?', '\r\n2\r\n');
    for (const [args, expected] of [
      ["'2,3p' /spool/sed-lines", 'first\r\n' + longLine.repeat(2) + 'third\r\nthird\r\nlast\r\n'],
      ["-n '2,3p' < /spool/sed-lines", longLine + 'third\r\n'],
      ["'2,3d' /spool/sed-lines", 'first\r\nlast\r\n'],
      ["'1,90d;180q' /spool/sed-numbered", numbered.slice(90, 180).join('')],
      ["-n -e 1d -e 3,2p -e q /spool/sed-lines", ''],
      ["-n -e 1d -e 3,2p -e 3q /spool/sed-lines", 'third\r\n'],
      ["'3s/third/THIRD/' /spool/sed-lines", 'first\r\n' + longLine + 'THIRD\r\nlast\r\n'],
      ["-n 's/third/THIRD/; /^THIRD$/p' /spool/sed-lines", 'THIRD\r\n'],
      ["'/^xx*$/d; 3s/third/THIRD/' /spool/sed-lines", 'first\r\nTHIRD\r\nlast\r\n'],
      ["'/^third$/s/third/[&]/; 4p' /spool/sed-lines", 'first\r\n' + longLine + '[third]\r\nlast\r\nlast\r\n'],
      ['-f /spool/sed-config-set /spool/sed-config-template', configured.join(' ') + '\n'],
      ['-f /spool/sed-insert /spool/sed-lines',
        '# Added before first;  \nfirst\r\n' + longLine + 'first part\nsecond part  \nthird\r\nLAST\r\n'],
      ['-f /spool/sed-append /spool/sed-lines',
        'inserted\nFIRST\r\nqueued first  \nqueued\nsecond\n' + longLine + 'third\r\nlast\r\n'],
      ['-n -f /spool/sed-append-stop /spool/sed-lines', 'after delete\nafter quit\n'],
      ['-f /spool/sed-append-stop /spool/sed-lines', 'after delete\n' + longLine + 'third\r\nafter quit\n'],
      ['-n -f /spool/sed-append-all /dev/null', ''],
      ['-n -f /spool/sed-append-all /spool/sed-lines', 'tail\n'.repeat(96 * 4)],
      ['-f /spool/sed-wide-script /spool/sed-lines', 'FIRST\r\n' + longLine + 'third\r\nlast\r\n'],
      ['-f /spool/sed-change /spool/sed-lines', 'first\r\nchanged  \nsecond line\nLAST\r\n'],
      ['-n -f /spool/sed-change /spool/sed-lines', 'changed  \nsecond line\n'],
      ['-f /spool/sed-change-eof /spool/sed-lines', 'first\r\nafter\nlast stage\nafter\nafter\nchanged\nafter\n'],
      ['-f /spool/sed-change-eof /dev/null', ''],
      ['-f /spool/sed-change-stop /spool/sed-lines', 'first\r\nlast\r\n'],
      [String.raw`'/^usr\/share$/s|usr|etc|' "/spool/sed pattern"`,
        '(root)\r\nrootroot\r\netc/share\r\nside\r\npath+file\r\n'],
      ["-n '2,3d' /spool/sed-lines", ''],
      ["-n '3,2p' /spool/sed-lines", 'third\r\n'],
      ["'3,2d' /spool/sed-lines", 'first\r\n' + longLine + 'last\r\n'],
      ['-n p /spool/sed-lines', 'first\r\n' + longLine + 'third\r\nlast\r\n'],
      ['p /spool/sed-lines', 'first\r\nfirst\r\n' + longLine.repeat(2) + 'third\r\nthird\r\nlast\r\nlast\r\n'],
      ['d /spool/sed-lines', ''],
      ["'y/xi/XI/' /spool/sed-lines", 'fIrst\r\n' + longLine.toUpperCase() + 'thIrd\r\nlast\r\n'],
      ["-n -e 'y/a/A/' \"/spool/sed pattern\"", ''],
      ['-f /spool/sed-empty-script /spool/sed-lines', 'first\r\n' + longLine + 'third\r\nlast\r\n'],
      ['-n -f /spool/sed-empty-script /spool/sed-lines', ''],
      ['-f /spool/sed-two-script /spool/sed-lines', 'first\r\n' + longLine + 'third\r\nlast\r\n'],
      ["-n -e 's/first/FIRST/' -e p -e q /spool/sed-lines", 'FIRST\r\n'],
      ['-nE -f /spool/sed-program /spool/sed-lines', 'third line\r\n'],
      ["-E -e 's/a+/X/g' -e 's/^X/X!/' /spool/sed-regexp", 'X!\r\nX!b\r\nbbb\r\nX!bz\r\nX!bx\r\n7 123\r\nlXst'],
      [String.raw`'y/\nx/n\n/' /spool/sed-lines`, 'first\r\n' + '\n'.repeat(731) + 'third\r\nlast\r\n'],
      ["-n 's/x/Z/gp' /spool/sed-lines", 'Z'.repeat(730) + '\n'],
      ["'s/third/third-row/p' /spool/sed-lines", 'first\r\n' + longLine + 'third-row\r\nthird-row\r\nlast\r\n'],
      ["-n -e 's/x/Z/pg' /spool/sed-lines", 'Z'.repeat(730) + '\n'],
      ["-n 's/third/third-row/' /spool/sed-lines", ''],
      ["-n 's/absent/present/p' /spool/sed-lines", ''],
      ["-E 's/(a|aa)/<&>/g' /spool/sed-regexp", '<aa><a>\r\n<aa><a>b\r\nbbb\r\n<a>bz\r\n<a>bx\r\n7 123\r\nl<a>st'],
      ["-E 's/(a.*z|b)/<&>/' /spool/sed-regexp", 'aaa\r\naaa<b>\r\n<b>bb\r\n<abz>\r\na<b>x\r\n7 123\r\nlast'],
      ["'s/a*/X/g' /spool/sed-regexp", 'X\r\nXbX\r\nXbXbXbX\r\nXbXzX\r\nXbXxX\r\nX7X X1X2X3X\r\nXlXsXtX'],
      ["-nE 's/[0-9]+/[&]/gp' /spool/sed-regexp", '[7] [123]\r\n'],
      ["-nE 's/[[:digit:]]{1,3}/[&]/gp' /spool/sed-regexp", '[7] [123]\r\n'],
      ["-n '/^[[:digit:]][[:space:]]/p' /spool/sed-regexp", '7 123\r\n'],
      [String.raw`-n 's/^a\{2,3\}b$/<&>/p' /spool/sed-regexp`, '<aaab>\r\n'],
      ["-n 's/^[a-z]*$/<&>/p' /spool/sed-regexp", '<aaa>\r\n<aaab>\r\n<bbb>\r\n<abz>\r\n<abx>\r\n<last>'],
      ["-n 's/$/!/gp' /spool/sed-regexp", 'aaa!\r\naaab!\r\nbbb!\r\nabz!\r\nabx!\r\n7 123!\r\nlast!'],
      ["-n 's/x*Y/no match/gp' /spool/sed-long", ''],
      ["-nE 's/^x+$/long line/p' /spool/sed-long", 'long line\n'],
      [String.raw`-nE 's/^(x+)(x)$/\2<\1>/p' /spool/sed-lines`, 'x<' + 'x'.repeat(729) + '>\n'],
      ["-n '$p' /spool/sed-lines", 'last\r\n'],
      ["-n '/^xx*$/p' < /spool/sed-lines", longLine],
      ["-n '/^(root)$/p' \"/spool/sed pattern\"", '(root)\r\n'],
      [String.raw`-n '/^\(root\)*$/p' "/spool/sed pattern"`, 'rootroot\r\n'],
      [String.raw`'/^usr\/share$/d' "/spool/sed pattern"`,
        '(root)\r\nrootroot\r\nside\r\npath+file\r\n'],
      ["-nE '/^(rootroot|side)$/p' \"/spool/sed pattern\"", 'rootroot\r\nside\r\n'],
      ["'/^side$/p' \"/spool/sed pattern\"",
        '(root)\r\nrootroot\r\nusr/share\r\nside\r\nside\r\npath+file\r\n'],
    ]) {
      await command(`sed ${args} > /spool/sed-out`, prompt);
      await command('echo $?', '\r\n0\r\n');
      const encoded = await command('uuencode /spool/sed-out SED', '\r\nend\r\n');
      assert.deepEqual(decodeUu(encoded, 'SED'), Buffer.from(expected));
    }
    await command("sed -n '0p' /spool/sed-lines", 'usage: sed');
    await command('echo $?', '\r\n1\r\n');
    await command("sed '5,0d' /spool/sed-lines", 'usage: sed');
    await command('echo $?', '\r\n1\r\n');
    await command("sed -n '/[/p' /spool/sed-lines", 'sed: invalid regular expression');
    await command('echo $?', '\r\n1\r\n');
    await command("sed 's/[a-/X/' /spool/sed-lines", 'sed: invalid regular expression');
    await command('echo $?', '\r\n1\r\n');
    await command(String.raw`echo 'a.b' | sed 's.\..X.'`, '\r\naXb\r\n');
    await command(String.raw`echo 'a|b' | sed 'y|a\|b|ABX|'`, '\r\nABX\r\n');
    await command("echo a | sed 'y/aa/bc/'", '\r\nc\r\n');
    await command("echo a | sed 'y///'", '\r\na\r\n');
    for (const script of ['y/ab/c/', 'y/a/bc/', 'y/a/b/g', String.raw`y/a/\x/`]) {
      await command(`echo a | sed '${script}'`, 'usage: sed');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('man 1 sed | head -n 1', 'SED(1)');
  });
  writeFileSync(disk, clean);
  console.log('Passed: sed prints or deletes addressed CF lines across sectors, handles backward numeric ranges and unaddressed p and d, and accepts quoted substitutions.');
  console.log('Passed: sed regular expression addresses select or delete lines across sectors, with quoted paths and basic or extended matching.');
  console.log('Passed: sed y transliterates literal bytes across CF sectors, preserves line terminators, and rejects malformed sets.');
  console.log('Passed: sed s accepts the p flag and combines it with -n and g, preserving line endings.');
  console.log('Passed: sed -f reads large script files, runs 96 commands, and checks its script and workspace limits.');
  console.log('Passed: sed runs numeric and regular expression addresses in command lists and handles the Autoconf escape script.');
  console.log('Passed: sed inserts, appends and changes text, including when EOF ends a change range.');
  console.log('Passed: sed substitution uses the earliest start and longest match, with anchors, ranges, zero-width matches and long CF lines.');
}

async function checkStringMacros(serial) {
  const clean = readFileSync(disk);
  const sample = join(scratch, 'string-macros');
  const files = [
    ['identity.h', [
      '#define TITLE "AT \\x32"',
      '#define BYTES "AB\\000C"',
      '#define COUNT 7',
      '#define MODE "temporary"',
      '#define MODE 9', '',
    ].join('\n')],
    ['identity.c', [
      '#include "identity.h"',
      '#if defined(TITLE)',
      'int main(void) { char *title=TITLE;',
      'if(strcmp(title,"AT 2")) return 30;',
      'if(write(1,BYTES,4)!=4) return 31;',
      'puts(TITLE); return COUNT+MODE; }',
      '#endif', '',
    ].join('\n')],
    ['invalid.c', '#define TITLE "\\x"\nint main(void) { return 0; }\n'],
    ['wrong-type.c', '#define TITLE "text"\nint main(void) { return TITLE; }\n'],
  ];
  for (const [name, text] of files) {
    writeFileSync(sample, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, sample]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/identity /spool/identity.c', 'cc: wrote /spool/identity');
    for (const [name] of files.slice(2)) {
      await command('cc -o /spool/identity /spool/' + name, 'cc: source line ');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('/spool/identity > /spool/identity-out', prompt);
    await command('echo $?', '\r\n16\r\n');
    const encoded = await command('uuencode /spool/identity-out ID', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'ID'), Buffer.from('AB\0CAT 2\n'));
  });
  writeFileSync(disk, clean);
  console.log('Passed: native C reads string constants from a config header, including escaped binary bytes.');
}

async function checkStringRoutines(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'string-routines.c');
  writeFileSync(source, [
    '#include <string.h>',
    '#include <strings.h>',
    'static int index_value(void) { int index = 0; index = 42; return index; }',
    'int main(void) {',
    'char row[6];',
    'char *hit = strstr("aaab","aab");',
    'if (!hit || strcmp(hit,"aab")) return 1;',
    'if (strcmp(strstr("word",""),"word") || strstr("abc","bcx")) return 2;',
    'memcpy(row,"a\\000bc\\377x",6);',
    'hit = memchr(row,0,6); if (!hit || hit[1]!=98) return 3;',
    'hit = memchr(row,511,5); if (!hit || hit[1]!=120) return 4;',
    'if (memchr(row,97,0) || memchr(row,120,5)) return 5;',
    'if (memcmp("A\\000B","A\\000C",3)>=0) return 6;',
    'if (memcmp("\\377","\\001",1)<=0 || memcmp("a","b",0)) return 7;',
    'if (memcmp(row,"a\\000bc\\377x",6)) return 8;',
    'memset(row,88,sizeof row);',
    'if (strlcpy(row,"abcd",3)!=4 || strcmp(row,"ab") || row[3]!=88) return 9;',
    'if (strlcpy(row,"abc",sizeof row)!=3 || strcmp(row,"abc") || row[4]!=88) return 10;',
    'if (strlcpy(row,"d",1)!=1 || row[0]!=0 || row[1]!=98) return 11;',
    'if (strlcpy(0,"abcd",0)!=4 || strlcpy(row,"",sizeof row) || row[1]!=98) return 12;',
    'memcpy(row,"abcd\\000x",6);',
    'if (strnlen(row,6)!=4 || strnlen(row,3)!=3 || strnlen(row+3,2)!=1) return 13;',
    'if (strnlen(row,0) || strnlen("",5) || strnlen(row,65535)!=4) return 14;',
    'bcopy(row,row+1,4); if (bcmp(row,"aabcdx",6)) return 15;',
    'bcopy(row+1,row,4); if (bcmp(row,"abcddx",6)) return 16;',
    'bcopy(row,row+1,0); bzero(row,0); if (bcmp(row,"abcddx",6)) return 17;',
    'bzero(row+1,2); if (bcmp(row,"a\\000\\000ddx",6)) return 18;',
    'if (!bcmp(row,"a\\000\\000c",4) || bcmp("a","b",0)) return 19;',
    'hit = index ("abca",98); if (!hit || strcmp(hit,"bca")) return 20;',
    'hit = rindex("abca",97); if (!hit || hit[1] || rindex("abca",100)) return 21;',
    'if (index(row,0)!=row+1 || rindex(row,0)!=row+1) return 22;',
    'puts(strstr("xxfound suffix","found"));',
    'return index_value();',
    '}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'string-routines.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc /spool/string-routines.c', 'bytes of 80286 code');
    await command('./a.out', '\r\nfound suffix\r\n');
    await command('echo $?', '\r\n42\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native string and BSD memory routines handle overlaps, binary bytes, and zero-length operations.');
}

async function checkSortUnique(serial) {
  const clean = readFileSync(disk);
  const path = join(scratch, 'sort-input');
  const row = ['banana'.repeat(20), '', 'pear'.repeat(25), 'apple'.repeat(22)];
  const word = 'one repeated line';
  const numbers = [
    '10 ten', '2 first', '02.000 duplicate', '2.001 fraction', 'non-number',
    '-0.000 zero', '-.5 negative fraction', '-900719925474099312345 negative',
    '.125 first', '  .1250 duplicate', '900719925474099312346 high',
    '900719925474099312345 low', '-2.10 first', '-2.1 duplicate',
    '2.0000000000000000001 precise',
  ];
  const ordered = Array.from({ length: 6000 }, (_, i) => String(i).padStart(5, '0')).join('\n') + '\n';
  const cases = [
    ['sort-ordered', ordered],
    ['sort-disorder', ordered + '00000\n'],
    ['sort input', row.join('\n').concat('\n').repeat(10)],
    ['sort-repeat', (word + '\r\n').repeat(70)],
    ['sort-numbers', numbers.join('\r\n')],
    ['sort-folded', ['Zoo', 'alpha', 'Alpha', '[bracket', '  alpha', '', 'BETA', 'beta', '\tbeta', '!', '\t'].join('\n')],
    ['sort-fields', ['a x 13', 'b  x 7', 'c x 9', 'd y 1', 'e'].join('\n')],
    ['sort-colons', ['a: 3:9', 'b:2:0', 'c:03', 'd::77', 'e'].join('\n')],
    ['uniq folded', Array.from({ length: 70 }, (_, index) => index & 1 ? 'alpha' : 'Alpha')
      .concat('', '', 'beta', 'BETA', 'Alpha', 'alpha', 'Z').join('\n')],
    ['uniq-keys', ['0  ALPHA', '10  alpha', '2 beta', '\t3 beta', '4 gamma', 'last', '',
      'A same', 'B same', ''].join('\n')],
  ];
  for (const [name, text] of cases) {
    writeFileSync(path, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const sorted = row.slice().sort();
    const numericOrder = [7, 13, 12, 6, 5, 4, 9, 8, 2, 1, 14, 3, 0, 11, 10];
    const distinctNumbers = [10, 11, 0, 3, 14, 1, 8, 4, 6, 12, 7];
    for (const [line, expected] of [
      ['sort -u -- "/spool/sort input"', sorted],
      ['cat < "/spool/sort input" | sort -ru', sorted.slice().reverse()],
      ['sort -n /spool/sort-numbers', numericOrder.map(index => numbers[index])],
      ['cat /spool/sort-numbers | sort -nru', distinctNumbers.map(index => numbers[index])],
      ['sort -f /spool/sort-folded', ['', '\t', '\tbeta', '  alpha', '!', 'Alpha', 'alpha', 'BETA', 'beta', 'Zoo', '[bracket']],
      ['sort -bf /spool/sort-folded', ['', '\t', '!', '  alpha', 'Alpha', 'alpha', '\tbeta', 'BETA', 'beta', 'Zoo', '[bracket']],
      ['sort -rbfu /spool/sort-folded', ['[bracket', 'Zoo', 'BETA', 'alpha', '!', '']],
      ['sort -k2,2 /spool/sort-fields', ['e', 'b  x 7', 'a x 13', 'c x 9', 'd y 1']],
      ['sort -bk2,2 /spool/sort-fields', ['e', 'a x 13', 'b  x 7', 'c x 9', 'd y 1']],
      ['sort -b -k 2 /spool/sort-fields', ['e', 'a x 13', 'b  x 7', 'c x 9', 'd y 1']],
      ["sort -n -t ':' -k 2,2 /spool/sort-colons", ['d::77', 'e', 'b:2:0', 'a: 3:9', 'c:03']],
      ["sort -nu -t: -k2,2 /spool/sort-colons", ['d::77', 'b:2:0', 'a: 3:9']],
    ]) {
      await command(line + ' > /spool/sort-out', prompt);
      await command('echo $?', '\r\n0\r\n');
      const encoded = await command('uuencode /spool/sort-out SORT', '\r\nend\r\n');
      assert.deepEqual(decodeUu(encoded, 'SORT'), Buffer.from(expected.join('\r\n') + '\r\n'));
    }
    for (const [flags, expected] of [
      ['-i', ['Alpha', '', 'beta', 'Alpha', 'Z']],
      ['-ci', ['  70 Alpha', '   2 ', '   2 beta', '   2 Alpha', '   1 Z']],
      ['-id', ['Alpha', '', 'beta', 'Alpha']],
      ['-iu', ['Z']],
    ]) {
      await command(`cat "/spool/uniq folded" | uniq ${flags} > /spool/sort-out`, prompt);
      await command('echo $?', '\r\n0\r\n');
      const encoded = await command('uuencode /spool/sort-out UNIQ', '\r\nend\r\n');
      assert.deepEqual(decodeUu(encoded, 'UNIQ'), Buffer.from(expected.join('\r\n') + '\r\n'));
    }
    for (const [flags, expected] of [
      ['-cif1', ['   2 0  ALPHA', '   2 2 beta', '   1 4 gamma', '   2 last', '   2 A same']],
      ['-i -d -f 1 -s 2', ['0  ALPHA', '2 beta', 'last', 'A same']],
      ['-ds1', ['A same']],
      ['-c -s 65536', ['   9 0  ALPHA']],
      ['-c -f4294967295', ['   9 0  ALPHA']],
    ]) {
      await command(`uniq ${flags} /spool/uniq-keys > /spool/sort-out`, prompt);
      await command('echo $?', '\r\n0\r\n');
      const encoded = await command('uuencode /spool/sort-out UNIQ', '\r\nend\r\n');
      assert.deepEqual(decodeUu(encoded, 'UNIQ'), Buffer.from(expected.join('\r\n') + '\r\n'));
    }
    for (const flags of ['-f', '-s -1', '-f1x', '-s4294967296']) {
      await command(`uniq ${flags} /spool/uniq-keys`, 'usage: uniq');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('WORD=$(sort -u /spool/sort-repeat)', prompt);
    await command('echo "$? $WORD"', '\r\n0 ' + word + '\r\n');
    await command('sort -z /spool/sort-repeat', 'usage: sort');
    await command('echo $?', '\r\n1\r\n');
    for (const args of ['-k0', '-k2,0', '-k2,', '-k70000', '-k1 -k2', "-t ''", '-t ::']) {
      await command('sort ' + args + ' /spool/sort-fields', 'usage: sort');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('sort -c /spool/sort-ordered', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cat /spool/sort-ordered | sort -c', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('sort -c /spool/sort-disorder', 'sort: input is out of order');
    await command('echo $?', '\r\n1\r\n');
    await command('sort -cu /spool/sort-repeat', 'sort: input is out of order');
    await command('echo $?', '\r\n1\r\n');
    await command('man 1 sort | head -n 1', 'SORT(1)');
  });
  writeFileSync(disk, clean);
  console.log('Passed: sort -ru deduplicates spilled input and keeps quoted filenames and assignment substitution intact.');
  console.log('Passed: sort -n compares signed decimals and wide values exactly and deduplicates equal numeric keys.');
  console.log('Passed: sort -bf folds ASCII letters, ignores leading blanks, and applies raw ties or keeps the first unique key.');
  console.log('Passed: sort -k and -t select whole fields, compare numbers and blanks, and reject invalid field ranges.');
  console.log('Passed: sort -c checks 6,000 lines from CF or a spilled pipeline and rejects late disorder.');
  console.log('Passed: uniq compares field and byte suffixes and retains the first full line.');
}

async function checkUnsignedBytes(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'byte-types.c');
  writeFileSync(source, [
    '#include <string.h>',
    'unsigned char *select_byte(unsigned char *p, int i);',
    'unsigned char *select_byte(unsigned char *p, int i) { return &p[i]; }',
    'int main(void) { unsigned char b[6]; char text[12];',
    'unsigned char *p; char *s;',
    'if (sizeof(unsigned char)!=1 || sizeof(unsigned char *)!=2 || sizeof b!=6) return 1;',
    'memcpy(b,"\\377\\376aXYZ",6);',
    'p=select_byte(b,1); if (p[0]!=254 || b[0]!=255) return 2;',
    'p=memmove(&b[1],b,5);',
    'if (p[0]!=255 || memcmp(b,"\\377\\377\\376aXY",6)) return 3;',
    'memmove(b,&b[1],5);',
    'if (memcmp(b,"\\377\\376aXYY",6)) return 4;',
    'p=memmove(&b[3],b,0); if (p[0]!=88 || b[0]!=255) return 5;',
    'p=memset(b,254,6); if (p[0]!=254 || b[5]!=254) return 6;',
    'p=memcpy(&b[1],"hi",3); if (p[0]!=104 || b[3]!=0) return 7;',
    's=strcpy(text,"ab"); s[0]=\'A\'; if (strcmp(text,"Ab")) return 8;',
    's=strcat(text,"c"); s[1]=\'Z\'; if (strcmp(text,"AZc")) return 9;',
    's=strncat(text,"uvwxyz",2); if (strcmp(s,"AZcuv")) return 10;',
    'strncat(text,"more",0); if (strcmp(text,"AZcuv")) return 11;',
    'text[5]=77; s=strncpy(text,"p",5);',
    'if (s[0]!=112 || s[1] || s[4] || text[5]!=77) return 12;',
    'text[2]=87; s=strncpy(text,"zulu",2);',
    'if (s[0]!=122 || s[1]!=117 || s[2]!=87) return 13;',
    'strncpy(text,"",0); if (text[0]!=122) return 14;',
    'puts(strcpy(text,"286 strings"));',
    'return 42; }', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'byte-types.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc /spool/byte-types.c', 'bytes of 80286 code');
    await command('./a.out', '\r\n286 strings\r\n');
    await command('echo $?', '\r\n42\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native unsigned char arrays and pointers keep byte values, and memmove handles both overlap directions.');
  console.log('Passed: string copy and append return the destination, honor byte bounds, and pad strncpy with NULs.');
}

async function checkPreprocessor(serial) {
  const clean = readFileSync(disk);
  const sample = join(scratch, 'preprocess.c');
  const files = [
    ['pp.c', [
      '#if 1', '#include "pp-config.h"', '#endif', '#if 0',
      '#define CONFIG_VALUE 22', '#if unsupported here', 'invalid code', '#endif',
      '#elif !defined FEATURE_ENABLED', 'invalid code',
      '#elif defined(FEATURE_ENABLED)', '#include <stdio.h>',
      '#else', 'invalid code', '#endif',
      '#ifndef lint', 'invalid historic release tag', '#endif',
      '#ifndef OTHER', '#if CONFIG_VALUE',
      'int main(void) { puts("literal #endif"); return CONFIG_VALUE + FEATURE_ENABLED - 1; }',
      '#endif', '#endif',
    ].join('\r\n')],
    ['pp-config.h', [
      ...Array.from({ length: 24 }, () => '/* Generated configuration. */'),
      '#ifndef CONFIG_GUARD', '#define CONFIG_GUARD', '#define FEATURE_ENABLED',
      '#define CONFIG_VALUE 53', '#endif', '',
    ].join('\n')],
    ['pp-open.c', '#if 1\nint main(void) { return 8; }\n'],
    ['pp-else.c', '#ifdef MISSING\n#else\n#else\n#endif\nint main(void) { return 8; }\n'],
    ['pp-elif.c', '#if 0\n#else\n#elif 1\n#endif\nint main(void) { return 8; }\n'],
    ['pp-options.c', '#if FEATURE_MAX\n#ifdef VERBOSE\nint main(void) { return FEATURE_MAX + VERBOSE; }\n#endif\n#endif\n'],
    ['pp-target.c', [
      '#if defined(__i286__) && __i286__ == 1',
      'int main(void) { return 40 + __286BSD__ + __i286__; }',
      '#else',
      'int main(void) { return __286BSD__; }',
      '#endif', '',
    ].join('\n')],
    ['pp-limits.c', [
      '#include <limits.h>', '#include <stdio.h>', '#include <limits.h>',
      '#if CHAR_BIT != 8 || INT_MAX != 32767 || MB_LEN_MAX != 1',
      '#error invalid target limits', '#endif',
      'int main(void) {',
      'char byte = 255; int least = INT_MIN;',
      'if (byte != CHAR_MAX || byte != UCHAR_MAX || CHAR_MIN != 0) return 1;',
      'if (least >= 0 || SHRT_MIN != INT_MIN || SHRT_MAX != INT_MAX) return 2;',
      'printf("%d %d %u %u\\n", least, INT_MAX, UINT_MAX, USHRT_MAX);',
      'return STATUS;', '}', '',
    ].join('\n')],
    ['pp-stddef.c', [
      '#include <stddef.h>', '#include <limits.h>', '#include <stddef.h>',
      '#ifndef NULL', '#error missing NULL', '#endif',
      'int main(void) {',
      'size_t bytes=sizeof(ptrdiff_t); ptrdiff_t delta=-2;',
      'wchar_t wide=44; char *end=NULL;',
      'if (bytes!=2 || sizeof(wchar_t)!=2 || end!=NULL) return 1;',
      'return delta+wide;', '}', '',
    ].join('\n')],
    ['pp-missing.c', '#include "absent.h"\nint main(void) { return 8; }\n'],
    ['pp-dep.c', '#include "pp=dep.h"\nint main(void) { return LEVEL; }\n'],
    ['pp=dep.h', '#define LEVEL 42\n'],
    ['pp-loop.c', '#include "pp-loop.h"\nint main(void) { return 8; }\n'],
    ['pp-loop.h', '#include "pp-loop.h"\n'],
    ['pp-types.c', [
      '#include "pp-type-a.h"', '#include "pp-type-b.h"', '#include "pp-type-a.h"',
      '#include <stdio.h>', 'typedef Count Total;',
      'int main(void) { Index first=-2; Total next=44; return first+next; }', '',
    ].join('\n')],
    ['pp-type-a.h', [
      '#ifndef FIRST_TYPE', '#define FIRST_TYPE',
      'typedef short Index;', '#endif', '',
    ].join('\n')],
    ['pp-type-b.h', [
      '/*' + 'x'.repeat(880) + '*/', '#if 0', 'typedef int Index;', '#endif',
      'typedef Index Count;', '',
    ].join('\n')],
    ['pp-type-bad.c', '#include "pp-type-bad.h"\nint main(void) { return 8; }\n'],
    ['pp-type-bad.h', 'typedef int Bad; trailing\n'],
    ['pp-type-scope.c', 'int main(void) { Index first=8; return first; }\n'],
    ['pp-undef.c', [
      '#include "pp-undef.h"', '#include <stdio.h>',
      '#if defined(OLD)', '#error OLD was not removed', '#endif',
      'int main(void) { puts(MESSAGE); return A+G+NEW; }', '',
    ].join('\n')],
    ['pp-undef.h', [
      '#undef B', '#define MESSAGE "first value"', '#undef MESSAGE',
      '#define MESSAGE "replacement value"', '#undef MISSING',
      '#if 0', '#undef NEW', '#error Disabled error', '#endif',
      '#ifdef B', '#error B was not removed', '#endif', '',
    ].join('\n')],
    ['pp-error.c', '#include "pp-error.h"\nint main(void) { return 8; }\n'],
    ['pp-error.h', '#error This configuration needs a different target\n'],
    ['pp-bad-undef.c', '#undef NAME extra\nint main(void) { return 8; }\n'],
    ['pp-logic.c', [
      '#define API_LEVEL 3', '#define OFF 0',
      '#if OFF || !defined(API_LEVEL) || API_LEVEL < 3', '#error Unexpected first branch',
      '#elif UNDEFINED || (API_LEVEL >= 3 && !(!defined API_LEVEL || OFF))',
      '#if (2 && 4) != 1 || (2 || 4) != 1', '#error Logical values need normalization', '#endif',
      '#if !(1 || 0 && 0)', '#error Invalid precedence', '#endif',
      '#if (1 || 0) && 0', '#error Invalid grouping', '#endif',
      '#if -7 / 3 != -2 || -7 % 3 != -1 || -(2 * 3 + 1) != -7 || +2 + 3 * 4 != 14',
      '#error Invalid arithmetic', '#endif',
      '#if (31 & 6 ^ 2 | 32) != 36 || (5 == 5 & 1) != 1 || (1 << 2 + 1) != 8 || (-16 >> 2) != -4',
      '#error Invalid bitwise precedence', '#endif',
      '#if !((0 && (1 / 0)) || 1 || (1 / 0)) || ~0 != -1',
      '#error Invalid short circuit', '#endif',
      '#if -3 < 2 && API_LEVEL <= 3 && 7 > 2 && API_LEVEL == 3 && !UNDEFINED',
      'int main(void) { return 42; }', '#else', '#error Invalid integer comparison', '#endif',
      '#else', '#error Missing selected branch', '#endif', '',
    ].join('\n')],
    ['pp-bad-expr.c', '#if (1 || 0\n#endif\nint main(void) { return 8; }\n'],
    ['pp-deep-expr.c', '#if ' + '('.repeat(13) + '1' + ')'.repeat(13) + '\n#endif\nint main(void) { return 8; }\n'],
    ['pp-zero.c', '#if 1 && 7 / 0\n#endif\nint main(void) { return 8; }\n'],
    ['pp-overflow.c', '#if -32768 / -1\n#endif\nint main(void) { return 8; }\n'],
    ['pp-shift.c', '#if 1 << 16\n#endif\nint main(void) { return 8; }\n'],
  ];
  for (const [name, source] of files) {
    writeFileSync(sample, source);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, sample]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc /spool/pp.c', 'bytes of 80286 code');
    await command('./a.out', '\r\nliteral #endif\r\n');
    await command('echo $?', '\r\n53\r\n');
    await command('cc /spool/pp-types.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('cc -DFEATURE_MAX=67 -o /spool/pp-run -D VERBOSE /spool/pp-options.c', 'cc: wrote /spool/pp-run');
    await command('/spool/pp-run', prompt);
    await command('echo $?', '\r\n68\r\n');
    await command('cc -DVERBOSE=bad /spool/pp-options.c', 'usage: cc');
    await command('cc /spool/pp-target.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('cc -U__i286__ -D__286BSD__=23 /spool/pp-target.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n23\r\n');
    await command('cc -DA -DOLD -DB -DC -DD -DE -DF -DG -UOLD -DNEW=40 /spool/pp-undef.c', 'bytes of 80286 code');
    await command('./a.out', '\r\nreplacement value\r\n');
    await command('echo $?', '\r\n42\r\n');
    await command('cc -UOLD=1 /spool/pp-undef.c', 'usage: cc');
    await command('cc -o /spool/pp-run /spool/pp-error.c', 'cc: #error This configuration needs a different target');
    await command('echo $?', '\r\n1\r\n');
    await command('/spool/pp-run', prompt);
    await command('echo $?', '\r\n68\r\n');
    await command('cc /spool/pp-logic.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n42\r\n');
    for (const name of ['pp-open.c', 'pp-else.c', 'pp-elif.c', 'pp-missing.c', 'pp-loop.c', 'pp-bad-undef.c',
      'pp-type-bad.c', 'pp-type-scope.c',
      'pp-bad-expr.c', 'pp-deep-expr.c', 'pp-zero.c', 'pp-overflow.c', 'pp-shift.c']) {
      await command('cc /spool/' + name, 'cc: source line ');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('mkdir -p /spool/include/main /spool/include/first "/spool/include/second place"', prompt);
    await command('cd /spool/include', prompt);
    await command('write main/probe.c #include "conf.h"', prompt);
    await command('append main/probe.c int main(void) { return LEVEL; }', prompt);
    await command('write first/conf.h #define LEVEL 11', prompt);
    await command(`echo '#define LEVEL 22' > 'second place/conf.h'`, prompt);
    const source = 'main/probe.c';
    await command(`cc -Imissing -I "second place" -Ifirst ${source}`, 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n22\r\n');
    await command(`cc -Ifirst/ -I"second place" ${source}`, 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n11\r\n');
    await command('write main/conf.h #define LEVEL 33', prompt);
    await command(`cc -Ifirst ${source}`, 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n33\r\n');
    await command('write main/conf.h #error bad local configuration', prompt);
    await command(`cc -Ifirst ${source}`, 'cc: #error bad local configuration');
    await command('echo $?', '\r\n1\r\n');
    await command(`cc -Ia -Ib -Ic -Id -Ie ${source}`, 'usage: cc');
    await command("echo '#include <conf.h>' > main/angle.c", prompt);
    await command('append main/angle.c int main(void) { return LEVEL; }', prompt);
    await command('cc main/angle.c', 'cc: source line 1');
    await command('echo $?', '\r\n1\r\n');
    await command('cc -Imissing -Ifirst main/angle.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n11\r\n');
    await command('cc -M -Ifirst main/angle.c',
      'angle.o: main/angle.c first/conf.h');
    await command('cc /spool/pp-dep.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('cc -M /spool/pp-dep.c', 'cc: invalid dependency name');
    await command('echo $?', '\r\n1\r\n');
    await command('cc --version', '286BSD cc');
    await command('cc -M -DSTATUS=43 /spool/pp-limits.c',
      'pp-limits.o: /spool/pp-limits.c /usr/include/limits.h');
    await command('cc -DSTATUS=43 /spool/pp-limits.c', 'bytes of 80286 code');
    await command('./a.out', '\r\n-32768 32767 65535 65535\r\n');
    await command('echo $?', '\r\n43\r\n');
    await command('cc -M /spool/pp-stddef.c',
      'pp-stddef.o: /spool/pp-stddef.c /usr/include/stddef.h /usr/include/limits.h /usr/include/stddef.h');
    await command('cc /spool/pp-stddef.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('cc -E /spool/pp-stddef.c > /spool/pp-expanded.c', prompt);
    await command('cc /spool/pp-expanded.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n42\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native C selects #elif branches, shares -D and -U with headers, reuses macro slots, and reports #error.');
  console.log('Passed: C preprocessor integer expressions respect precedence, signed division, and short circuiting.');
  console.log('Passed: cc -I searches configuration headers in order and gives the source directory precedence.');
  console.log('Passed: angle-bracket project headers use -I and appear in cc -M output.');
  console.log('Passed: the bundled compiler reads limits.h and reports the 80286 integer and byte limits.');
  console.log('Passed: stddef.h supplies the native scalar types and NULL and survives preprocessing and recompilation.');
  console.log('Passed: quoted headers define integer aliases that survive subsequent reads and stay local to the translation unit.');
}

async function checkCompilerSourceLines(serial) {
  const clean = readFileSync(disk);
  const files = {
    'pp-line.c': [
      '#if 0', '#line invalid', '#endif', '#line 652 "configure"',
      '#include "pp-defs.h"', 'main(){return(0);}', '',
    ].join('\r\n'),
    'pp-defs.h': '\n\n',
    'pp-line-error.c': [
      '#line 10 "generated.c"', 'int main(void) {',
      '#line 420', '    return (', '}', '',
    ].join('\n'),
    'pp-line-overflow.c': '#line 65536\nint main(void) { return 0; }\n',
    'pp-line-quote.c': '#line 10 "unterminated\nint main(void) { return 0; }\n',
  };
  try {
    for (const [name, contents] of Object.entries(files)) {
      const path = join(scratch, name);
      writeFileSync(path, contents);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cc -o /spool/conftest /spool/pp-line.c', 'cc: wrote /spool/conftest');
      await command('/spool/conftest', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cc /spool/pp-line-error.c', '\r\ncc: source line 421\r\n');
      await command('echo $?', '\r\n1\r\n');
      for (const file of ['pp-line-overflow.c', 'pp-line-quote.c']) {
        await command('cc /spool/' + file, 'cc: unsupported syntax or size');
        await command('echo $?', '\r\n1\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: #line compiles a generated C probe and sets diagnostic line numbers.');
}

async function checkMacroExpressions(serial) {
  const clean = readFileSync(disk);
  const shortMacros = Array.from('ABCDEFGHIJKLMN', (name, i) => `#define ${name} ${i + 1}`);
  const fullTable = [...'ABCDEFGHIJKLMNOPQRSTUVWXYZ', ...Array.from('ABCDEFGH', name => 'A' + name)]
    .map((name, i) => `#define ${name} ${i + 1}`);
  const longMacros = Array.from({ length: 9 }, (_, i) => `#define long_identifie${i} ${i + 1}`);
  const rejected = [
    ['macro-bad.c', '#define V (MISSING + 1)\nint main(void) { return V; }\n'],
    ['macro-cycle.c', '#define A (B)\n#define B (A)\nint main(void) { return A; }\n'],
    ['macro-open.c', '#define V (1 + 2\nint main(void) { return 0; }\n'],
    ['macro-overflow.c', [...fullTable, '#define AI 35', 'int main(void) { return 1; }', ''].join('\n'),
      'cc: macros full\r\ncc: source line 35'],
  ];
  const sources = [
    ['macro-math.h', [
      '#define ROWS ((BASE << 1) + 1)', '#define TOTAL (ROWS * 3)',
      '#define BAD_DIV (1 / ZERO)', '',
    ].join('\n')],
    ['macro-math.c', [
      '#include "macro-math.h"', '#define BASE 2', '#undef BASE', '#define BASE 4',
      '#if TOTAL != 27', '#error followed the original definition', '#endif',
      '#if 0 && BAD_DIV', '#error a skipped macro was evaluated', '#endif',
      'int main(void) { int items[TOTAL]; return sizeof(items) + ROWS + BIAS; }', '',
    ].join('\n')],
    ['macro-packed.c', [
      ...shortMacros, '#undef B', '#define B 17', '#undef I', '#define O (A+B)',
      '#if O != 18 || !defined(__286BSD__) || defined(I)', '#error wrong macros', '#endif',
      'int main(void) { return O + B + N; }', '',
    ].join('\n')],
    ['macro-long.c', [...longMacros, 'int main(void) { return long_identifie0 + long_identifie8; }', ''].join('\n')],
    ['macro-full.c', [...fullTable, 'int main(void) { return A + AH; }', ''].join('\n')],
  ];
  for (const [name, contents] of [...sources, ...rejected]) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('cc -DBIAS=(2*3) -o macro-test macro-math.c', 'cc: wrote macro-test');
    await command('./macro-test', prompt);
    await command('echo $?', '\r\n69\r\n');
    for (const [name, , message = 'unsupported syntax or size'] of rejected) {
      await command('cc -o macro-test ' + name, message);
      await command('echo $?', '\r\n1\r\n');
    }
    await command('./macro-test', prompt);
    await command('echo $?', '\r\n69\r\n');
    await command('cc -o macro-packed macro-packed.c', 'cc: wrote macro-packed');
    await command('./macro-packed', prompt);
    await command('echo $?', '\r\n49\r\n');
    await command('cc -o macro-full macro-full.c', 'cc: wrote macro-full');
    await command('./macro-full', prompt);
    await command('echo $?', '\r\n35\r\n');
    await command('cc -E macro-long.c', 'return 1 + 9;');
    await command('cc -o macro-long macro-long.c', 'cc: wrote macro-long');
    await command('./macro-long', prompt);
    await command('echo $?', '\r\n10\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: C expression macros resolve at use, respect short-circuit conditions, and work in array bounds and native code.');
  console.log('Passed: the C macro table supports 34 short names, nine full-length names, and removal and reuse.');
}

async function checkMakeRecipePrefixes(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'prefix.mk');
  writeFileSync(source, [
    'FAIL=false', 'LOOP=$(LOOP)',
    'continue:', '\t-false', "\t@-sh -c 'exit 7'", '\t-@$(FAIL)',
    '\t    # Ignore $(LOOP) in a comment.', '\t@write /spool/make-prefix-data complete',
    'stop:', '\t@-false', '\t@false', '\t@echo unexpected continuation',
    'invalid:', '\t-@echo $(LOOP)', '\t@echo unexpected continuation', '',
    'global:', '\tfalse', '\techo global continuation',
    'interrupt:', '\t@-write /spool/make-interrupted unexpected',
    'implicit: broken.s', 'missing: /spool/absent-input', '\t@echo unexpected continuation', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'prefix.mk', source]);
  const brokenSource = join(scratch, 'broken.s');
  writeFileSync(brokenSource, 'unsupported instruction\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'broken.s', brokenSource]);
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    const interrupted = 'make -f /spool/prefix.mk interrupt';
    guest.stdin.write(interrupted + '\r\x03');
    await expect(interrupted + '\r\n');
    await command('echo $?', '\r\n130\r\n');
    await command('test ! -e /spool/make-interrupted', prompt);
    await command('echo $?', '\r\n0\r\n');
    const dry = await command('make -n -f /spool/prefix.mk continue', prompt);
    assert.match(dry, /\r\nfalse\r\nsh -c 'exit 7'\r\nfalse\r\nwrite /);
    assert.doesNotMatch(dry, /\(ignored\)|LOOP/);
    await command('test ! -e /spool/make-prefix-data', prompt);
    await command('echo $?', '\r\n0\r\n');
    const result = await command('make -f /spool/prefix.mk continue', prompt);
    assert.match(result, /\r\nfalse\r\n\*\*\* Error code 1 \(ignored\)/);
    assert.match(result, /\r\n\*\*\* Error code 7 \(ignored\)/);
    assert.doesNotMatch(result, /\r\nsh -c|\r\nwrite /);
    await command('echo $?', '\r\n0\r\n');
    await command('cat /spool/make-prefix-data', '\r\ncomplete\r\n');
    const failed = await command('make -f /spool/prefix.mk stop', prompt);
    assert.doesNotMatch(failed, /unexpected continuation/);
    await command('echo $?', '\r\n1\r\n');
    const invalid = await command('make -f /spool/prefix.mk invalid', prompt);
    assert.match(invalid, /invalid or oversized recipe expansion/);
    assert.doesNotMatch(invalid, /\(ignored\)|unexpected continuation/);
    await command('echo $?', '\r\n2\r\n');
    const global = await command('make -si -f /spool/prefix.mk global', prompt);
    assert.match(global, /Error code 1 \(ignored\)\r\nglobal continuation\r\n/);
    assert.doesNotMatch(global, /\r\n(?:false|echo global continuation)\r\n/);
    await command('echo $?', '\r\n0\r\n');
    await command('cd /spool', prompt);
    await command('make -i -f prefix.mk implicit', 'Error code 1 (ignored)');
    await command('echo $?', '\r\n0\r\n');
    await command('test ! -e implicit', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('make -i -f prefix.mk missing', 'make: bad or missing rule');
    await command('echo $?', '\r\n1\r\n');
    await command('make -i -f prefix.mk invalid', 'invalid or oversized recipe expansion');
    await command('echo $?', '\r\n2\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: make recipe prefixes and -i ignore command failures, including implicit rules, while preserving build errors.');
}

async function checkMakeSyntax(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'make-input');
  const longTargets = Array.from({ length: 9 }, (_, i) => 'long-prerequisite-' + i);
  for (const [name, contents] of [
    ['make-redirect.data', 'streamed first line\n' + 'remaining input\n'.repeat(100)],
    ['make-redirect.mk', [
      'result: extract',
      '\t@echo next recipe',
      'extract:',
      '\t@head -n 1 < /spool/make-redirect.data > /spool/make-redirect.out', '',
    ].join('\n')],
    ['make-comment-large.mk', [
      '#' + 'description '.repeat(300),
      'FIRST=one\\', '  #' + 'continued note '.repeat(300),
      'SECOND=two', 'all: nested',
      "\t@echo '[# literal]' $(FIRST) $(SECOND)",
      '.include "make-comment-fragment.mk"',
      ' '.repeat(1600) + '# final comment without newline',
    ].join('\r\n')],
    ['make-comment-fragment.mk',
      '#' + 'included description '.repeat(150) + '\nnested:\n\t@echo nested rule\n'],
    ['make-over-limit.mk',
      'VALUE=' + 'x'.repeat(1500) + '\nall:\n\t@echo invalid rule ran\n'],
    ['make-wide-group.mk', [
      'group: ' + longTargets.slice(0, 4).join(' ') + ' \\',
      '    ' + longTargets.slice(4).join(' '),
      'recipe: ' + longTargets.join(' '), '\t@echo oversized recipe ran',
      ...longTargets.flatMap((target, i) => [target + ':', '\t@echo step-' + i]),
      '',
    ].join('\n')],
    ['make-lex.c', 'int main(void){return MAKE_TEST + SECOND_FLAG;}\n'],
    ['make-lex.mk', [
      '# test comments and continued assignments',
      'FLAGS=-DMAKE_TEST=42\\', '    -D SECOND_FLAG# ignored',
      'NOTE=build\\#check# ignored',
      '.PHONY: /spool/make-lex',
      '/spool/make-lex: /spool/make-lex.c \\', '\t/spool/host.bin # prerequisite comment',
      '\t@$(CC) $(FLAGS) -o $@ $<', '\t@echo $(NOTE)',
      '\t@echo ${.TARGET} $(.ALLSRC)', '\t@echo $>',
      '/spool/make-plain: /spool/source.c # implicit rule',
      'PORT_SRC ?= /missing', 'SOURCE=$(PORT_SRC)/source.c', 'LOOP=$(LOOP)',
      '/spool/make-expanded: $(SOURCE)', '/spool/make-cli-expanded: $(SOURCE)', '/spool/make-recursive: $(LOOP)',
      'quiet:', '\techo quiet-mode',
    ].join('\r\n')],
    ['make-defaults.mk', [
      'CC ?= should-not-replace-cc', 'PUBLIC ?= no', 'PRIVATE ?= local-default',
      'EMPTY ?= should-not-fill', 'FLAG ?= first', 'FLAG ?= ignored',
      'OVERRIDE ?= ignored', 'OVERRIDE = manifest', 'default:',
      '\t@echo "$(CC) [$(PUBLIC)] [$(PRIVATE)] [$(EMPTY)] [$(FLAG)] [$(OVERRIDE)]"', '',
    ].join('\n')],
    ['make-append.mk', [
      'OUT += first', 'OUT += $(INNER)', 'OUT += last',
      'INNER = second', 'INNER += third', 'INNER +=',
      'INHERITED += tail', 'EMPTY =', 'EMPTY += only', 'EMPTY +=',
      '.if "$(OUT)" == "first second third last"', 'CONDITION = selected', '.endif',
      'all:', '\t@echo "$(OUT)|$(INHERITED)|$(EMPTY)|$(CONDITION)"', '',
    ].join('\n')],
    ['make-large-append.mk', [
      'BIG = ' + 'x'.repeat(90), 'BIG += ' + 'z'.repeat(90),
      'RESET = ' + 'x'.repeat(90), 'RESET += ' + 'z'.repeat(90), 'RESET = reset',
      'all:', '\t@echo $(BIG)', '',
    ].join('\n')],
    ['make-cd.mk', 'all:\n\t@pwd\n\t@echo built here > result\nfail:\n\t@false\n' +
      'show:\n\t@echo "$(MACHINE_ARCH)|$(.CURDIR)|$(.OBJDIR)"\n'],
    ['make-deps.mk', [
      'S=/spool', 'INPUTS=$(S)/source.c $(S)/host.bin', 'GROUP=$(S)/report marker',
      'all: $(GROUP)', 'alias: $(S)/report',
      '/spool/report: $(INPUTS)', '\t@echo "report $<|$>"',
      'repeat: $(S)/host.bin $(INPUTS) $(S)/source.c',
      '\t@echo first $(.IMPSRC)', '\t@echo all $+', '\t@echo unique $^',
      'empty:', '\t@echo "empty [$^]"',
      'marker:', '\t@echo marker reached', 'stop:', '\t@false', '',
    ].join('\n')],
    ['make-main.mk', [
      '.PHONY: first stage finish',
      'first:', '\t@echo explicit-first',
      '.MAIN : ${STEPS}', 'STEPS = stage finish',
      'stage:', '\t@echo main-stage', 'finish:', '\t@echo main-finish', '',
    ].join('\n')],
    ['make-rule-names.mk', [
      'NAME=first', 'PREFIX=/spool/make-name-', 'FILE=${INPUT:Uout.s}',
      '.PHONY: $(PREFIX)$(NAME) ${MARKER:Umarker}',
      '$(PREFIX)$(NAME): marker', '\t@echo first $@',
      'NAME=second', '.PHONY: $(PREFIX)$(NAME)',
      '$(PREFIX)$(NAME):', '\t@echo second ${.TARGET}',
      '$(PREFIX)${FILE:S/.s$/.o/}:', '\t@echo suffix $@', '',
    ].join('\n')],
    ['make-shared-rule.mk', [
      'GOALS=stage finish',
      'VALUE=unused target: text',
      '  first\tfirst-long:', '\t@echo default [$@]',
      '${GOALS}: prepare', '\t@echo target [${.TARGET}] source [$<]',
      'prepare:', '\t@echo prepared',
      '',
    ].join('\n')],
  ]) {
    writeFileSync(input, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const defaultTargets = await command('make -f /spool/make-main.mk', '\r\nmain-stage\r\nmain-finish\r\n');
    assert.doesNotMatch(defaultTargets, /\r\nexplicit-first\r\n/);
    await command('make -f /spool/make-main.mk first', '\r\nexplicit-first\r\n');
    await command('make -f /spool/make-main.mk stage "finish"', '\r\nmain-stage\r\nmain-finish\r\n');
    await command('MAKE_QUOTED_TARGET=first; make -f /spool/make-main.mk "$MAKE_QUOTED_TARGET"', '\r\nexplicit-first\r\n');
    const invalidName = await command('make -f /spool/make-main.mk "stage finish"', 'make: bad or missing rule');
    assert.doesNotMatch(invalidName, /\r\nmain-(?:stage|finish)\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command('make -q -f /spool/make-main.mk', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('make -f /spool/make-main.mk STEPS=absent', 'make:');
    await command('echo $?', '\r\n1\r\n');
    await command('make -f /spool/make-redirect.mk', '\r\nnext recipe\r\n');
    await command('cat /spool/make-redirect.out', 'streamed first line');
    await command('make -f /spool/make-comment-large.mk',
      '\r\nnested rule\r\n[# literal] one  two\r\n');
    const tooLarge = await command('make -f /spool/make-over-limit.mk', 'make: manifest too large');
    assert.doesNotMatch(tooLarge, /invalid rule ran/);
    await command('echo $?', '\r\n1\r\n');
    const steps = longTargets.map((_, i) => '\r\nstep-' + i).join('') + '\r\n';
    await command('make -f /spool/make-wide-group.mk group', steps);
    await command('echo $?', '\r\n0\r\n');
    const rejected = await command('make -f /spool/make-wide-group.mk recipe', 'make: bad or missing rule');
    assert.doesNotMatch(rejected, /step-\d|oversized recipe ran/);
    await command('echo $?', '\r\n1\r\n');
    const preview = await command('make -f /spool/make-lex.mk -n', '\r\necho build#check\r\n');
    assert.match(preview, /\r\ncc -DMAKE_TEST=42 -D SECOND_FLAG -o \/spool\/make-lex \/spool\/make-lex\.c\r\n/);
    assert.match(preview, /\r\necho \/spool\/make-lex \/spool\/make-lex\.c +\/spool\/host\.bin\r\n/);
    assert.match(preview, /\r\necho \/spool\/make-lex\.c +\/spool\/host\.bin\r\n/);
    await command('test -e /spool/make-lex', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('make -n -f /spool/make-lex.mk /spool/make-plain', '\r\ncc -o /spool/make-plain /spool/source.c\r\n');
    await command('test -e /spool/make-plain', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('export PORT_SRC=/spool', prompt);
    await command('make -n -f /spool/make-lex.mk /spool/make-expanded',
      '\r\ncc -o /spool/make-expanded /spool/source.c\r\n');
    await command('make -f /spool/make-lex.mk /spool/make-expanded', 'cc: wrote /spool/make-expanded');
    await command('/spool/make-expanded', prompt);
    await command('echo $?', '\r\n53\r\n');
    await command('make -f /spool/make-lex.mk /spool/make-recursive', 'make: invalid or oversized recipe expansion');
    await command('echo $?', '\r\n2\r\n');
    await command('unset PORT_SRC', prompt);
    await command('make -f /spool/make-deps.mk',
      '\r\nreport /spool/source.c|/spool/source.c /spool/host.bin\r\nmarker reached\r\n');
    await command('make -f /spool/make-deps.mk alias',
      '\r\nreport /spool/source.c|/spool/source.c /spool/host.bin\r\n');
    await command('make -f /spool/make-deps.mk repeat',
      '\r\nfirst /spool/host.bin\r\nall /spool/host.bin /spool/source.c /spool/host.bin /spool/source.c\r\n' +
      'unique /spool/host.bin /spool/source.c\r\n');
    await command('make -f /spool/make-deps.mk empty', '\r\nempty []\r\n');
    await command('write /spool/make-name-first existing', prompt);
    await command('write /spool/make-name-second existing', prompt);
    await command('make -f /spool/make-rule-names.mk', '\r\nfirst /spool/make-name-first\r\n');
    await command('make -f /spool/make-rule-names.mk /spool/make-name-second', '\r\nsecond /spool/make-name-second\r\n');
    await command('make -f /spool/make-rule-names.mk NAME=cli', '\r\nfirst /spool/make-name-cli\r\n');
    await command('make -f /spool/make-rule-names.mk /spool/make-name-out.o', '\r\nsuffix /spool/make-name-out.o\r\n');
    await command('make -f /spool/make-rule-names.mk -V NAME', '\r\nsecond\r\n');
    const shared = 'make -f /spool/make-shared-rule.mk';
    const firstName = await command(shared, '\r\ndefault [first]\r\n');
    assert.doesNotMatch(firstName, /default \[first-long\]/);
    await command(shared + ' first-long', '\r\ndefault [first-long]\r\n');
    const sharedRecipe = await command(shared + ' stage finish', '\r\ntarget [finish] source [prepare]\r\n');
    assert.match(sharedRecipe, /\r\nprepared\r\ntarget \[stage\] source \[prepare\]\r\n/);
    await command(shared + ' GOALS="copy install" install',
      '\r\nprepared\r\ntarget [install] source [prepare]\r\n');
    await command(shared + ' target', 'make: bad or missing rule');
    await command('echo $?', '\r\n1\r\n');
    const multiple = await command('make -f /spool/make-lex.mk /spool/make-plain quiet', 'quiet-mode');
    assert.ok(multiple.includes('cc: wrote /spool/make-plain\r\n'), multiple);
    await command('make -f /spool/make-deps.mk INPUTS=/spool/source.c alias marker',
      '\r\nreport /spool/source.c|/spool/source.c\r\nmarker reached\r\n');
    const failed = await command('make -f /spool/make-deps.mk stop marker', prompt);
    assert.doesNotMatch(failed, /marker reached/);
    await command('echo $?', '\r\n1\r\n');
    await command('make -n bootstrap /usr/src/sys/i286/clock.s', '\r\nbootstrap /usr/src/sys/i286/clock.s\r\n');
    for (const line of ['make -s -f /spool/make-lex.mk quiet', 'make -f /spool/make-lex.mk -s quiet']) {
      assert.equal(await command(line, prompt), line + '\r\nquiet-mode\r\n' + prompt);
    }
    const silentPreview = 'make -sn -f /spool/make-lex.mk quiet';
    assert.equal(await command(silentPreview, prompt), silentPreview + '\r\necho quiet-mode\r\n' + prompt);
    await command('make -f /spool/make-lex.mk quiet', '\r\necho quiet-mode\r\nquiet-mode\r\n');
    await command('make -f /spool/make-lex.mk', '\r\nbuild#check\r\n');
    await command('/spool/make-lex', prompt);
    await command('echo $?', '\r\n43\r\n');
    await command('export PUBLIC="user supplied"', prompt);
    await command('PRIVATE=not-exported', prompt);
    await command('export EMPTY=""', prompt);
    await command('export OVERRIDE=environment', prompt);
    const defaults = 'cc [user supplied] [local-default] [] [first] [manifest]';
    await command('make -n -f /spool/make-defaults.mk', '\r\necho "' + defaults + '"\r\n');
    await command('make -f /spool/make-defaults.mk', '\r\n' + defaults + '\r\n');
    await command('make -es -f /spool/make-defaults.mk',
      '\r\ncc [user supplied] [local-default] [] [first] [environment]\r\n');
    await command('make -e -f /spool/make-defaults.mk -V OVERRIDE OVERRIDE=command', '\r\ncommand\r\n');
    const overrides = 'cc [command # line] [local-default] [] [] [last]';
    await command('make -f /spool/make-defaults.mk PUBLIC="command # line" FLAG= OVERRIDE=first OVERRIDE=last default',
      '\r\n' + overrides + '\r\n');
    await command('make -f /spool/make-defaults.mk OVERRIDE="default goal"', '\r\ncc [user supplied] [local-default] [] [first] [default goal]\r\n');
    await command('make -f /spool/make-defaults.mk', '\r\n' + defaults + '\r\n');
    const query = 'make -V CC -f /spool/make-defaults.mk -V PUBLIC -V OVERRIDE -V UNSET OVERRIDE=cmd default';
    assert.equal(await command(query, prompt), query + '\r\ncc\r\nuser supplied\r\ncmd\r\n\r\n' + prompt);
    await command('make -f /spool/make-lex.mk -V SOURCE -V NOTE', '\r\n$(PORT_SRC)/source.c\r\nbuild#check\r\n');
    await command('make -f /spool/make-lex.mk -V NOTE -v SOURCE PORT_SRC=/spool',
      '\r\nbuild#check\r\n/spool/source.c\r\n');
    await command('make -f /spool/make-lex.mk -v SOURCE -V UNSET', '\r\n$(PORT_SRC)/source.c\r\n\r\n');
    const noBootstrap = 'make -VCC bootstrap';
    assert.equal(await command(noBootstrap, prompt), noBootstrap + '\r\ncc\r\n' + prompt);
    const defaultsQuery = 'make -V MACHINE -V MACHINE_ARCH -V MAKE -V .MAKE -V .CURDIR -V .OBJDIR';
    assert.equal(await command(defaultsQuery, prompt),
      defaultsQuery + '\r\ni286\r\ni286\r\nmake\r\nmake\r\n/root\r\n/root\r\n' + prompt);
    await command("export INHERITED='${INNER} before'", prompt);
    await command('make -f /spool/make-append.mk', '\r\nfirst second third last|second third before tail|only|selected\r\n');
    await command('make -f /spool/make-append.mk -V OUT -V INHERITED',
      '\r\nfirst $(INNER) last\r\n${INNER} before tail\r\n');
    await command('make -e -f /spool/make-append.mk', '\r\nfirst second third last|second third before||selected\r\n');
    await command('make -f /spool/make-append.mk -V OUT OUT=override', '\r\noverride\r\n');
    await command('make -f /spool/make-large-append.mk -V BIG', 'make: invalid or oversized recipe expansion');
    await command('echo $?', '\r\n2\r\n');
    await command('make -f /spool/make-large-append.mk -V RESET', '\r\nreset\r\n');
    await command('export MACHINE=at286', prompt);
    await command('make -V MACHINE -V MACHINE_ARCH', '\r\nat286\r\ni286\r\n');
    await command('make -V MACHINE MACHINE=custom', '\r\ncustom\r\n');
    await command('unset MACHINE', prompt);
    await command('make -f /spool/make-lex.mk -V', 'usage: make');
    await command('echo $?', '\r\n1\r\n');
    await command('make -f /spool/make-lex.mk -v LOOP',
      'make: invalid or oversized recipe expansion');
    await command('echo $?', '\r\n2\r\n');
    await command('make -n -f /spool/make-lex.mk PORT_SRC=/spool /spool/make-cli-expanded',
      '\r\ncc -o /spool/make-cli-expanded /spool/source.c\r\n');
    await command('mkdir -p "/spool/make area"', prompt);
    await command('test -d "/spool/make area"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cp /spool/make-cd.mk "/spool/make area/Makefile"', prompt);
    const dirQuery = 'make -C "/spool/make area" -V CC';
    assert.equal(await command(dirQuery, prompt), dirQuery + '\r\ncc\r\n' + prompt);
    await command('make -V .CURDIR -C "/spool/make area" -V .OBJDIR',
      '\r\n/spool/make area\r\n/spool/make area\r\n');
    await command('make -C "/spool/make area" show', '\r\ni286|/spool/make area|/spool/make area\r\n');
    await command('make -C "/spool/make area" -n', '\r\npwd\r\necho built here > result\r\n');
    await command('test -e "/spool/make area/result"', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('make -s -C "/spool/make area"', '\r\n/spool/make area\r\n');
    await command('cat /spool/make area/result', '\r\nbuilt here\r\n');
    await command('pwd', '\r\n/root\r\n');
    await command('make -C "/spool/make area" -f Makefile fail', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('cp /spool/make-cd.mk "/spool/make area/custom rules.mk"', prompt);
    await command('make -C "/spool/make area" -f "custom rules.mk" -n all', '\r\npwd\r\necho built here > result\r\n');
    await command('make -f"/spool/make area/custom rules.mk" -n fail', '\r\nfalse\r\n');
    await command('make -C "/spool/make area" -f ""', 'usage: make');
    await command('pwd', '\r\n/root\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: make honors .MAIN for default selection, skips .PHONY, expands BSD target and prerequisite variables, and previews recipes.');
  console.log('Passed: make expands rule names and .PHONY lists using preceding assignments and command-line overrides.');
  console.log('Passed: several targets can share a rule while each recipe receives its own target name.');
  console.log('Passed: make imports exported values, honors empty settings and conditional defaults, and scopes command-line overrides to one build.');
  console.log('Passed: make -V prints raw values and blank unset values without running recipes or bootstrap targets.');
  console.log('Passed: make previews and builds an implicit source through variables and rejects recursive expansion.');
  console.log('Passed: make -C handles a quoted directory, previews without writes, and restores the working directory after success or failure.');
  console.log('Passed: make -f reads quoted manifests with or without -C and rejects an empty filename.');
  console.log('Passed: make builds several command-line targets in order, shares overrides, and stops on failure.');
  console.log('Passed: make builds long literal grouping rules and reports oversized recipe prerequisites before building them.');
}

async function checkRecursiveMake(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'recursive-make-input');
  const files = [
    ['outer.mk', [
      'MODE=parent', 'all: /spool/outer.out', '\t@echo ending [$@] [$(MODE)]',
      '/spool/outer.out: /spool/outer.in',
      '\t@$(MAKE) -C /spool -f inner.mk NAME=child; echo same-line',
      '\t@echo parent [$@] [$?] [$(MODE)]',
      '\t@touch -t 202402291205.00 $@', '\t-@$(MAKE) -f /spool/inner.mk fail',
      '\t@echo survived [${.OODATE}] [$(MODE)]', '',
    ]],
    ['inner.mk', [
      'MODE=inner', 'all:', '\t@pwd', '\t@echo child [$(NAME)] [$(MODE)]',
      'fail:', '\t@false', '',
    ]],
    ['repeat.mk', ['all:', '\t@make -f /spool/repeat.mk', '']],
    ['partial.mk', [
      ...Array.from({ length: 6 }, (_, i) => 'PAD' + i + '=' + 'x'.repeat(90)),
      'all:', '\t-@make -f /spool/repeat.mk', '\t@echo recovered', '',
    ]],
    ['flags.mk', ['all:', '\t@$(MAKE) -C /spool -f flags-child.mk', '\t@echo flags-parent', '']],
    ['flags-child.mk', ['MODE=child', 'all:', '\techo flags-child [$(MODE)]',
      '\tfalse', '\techo flags-survived', '']],
    ['outer.in', ['data', '']],
  ];
  try {
    for (const [name, lines] of files) {
      writeFileSync(source, lines.join('\n'));
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
    }
    const timed = [...serial, '-rtc', 'base=2024-02-29T12:04:00,clock=vm'];
    await withGuest(timed, async (_guest, expect, command) => {
      await expect(prompt);
      await command('touch -t 202402291203.00 /spool/outer.in', prompt);
      const built = await command('make -f /spool/outer.mk', '\r\nending [all] [parent]\r\n');
      assert.ok(built.includes('\r\n/spool\r\nchild [child] [inner]\r\nsame-line\r\n'), built);
      assert.ok(built.includes('\r\nparent [/spool/outer.out] [/spool/outer.in] [parent]\r\n'), built);
      assert.ok(built.includes('\r\n*** Error code 1 (ignored)\r\nsurvived [/spool/outer.in] [parent]\r\n'), built);
      await command('echo $?', '\r\n0\r\n');
      await command('pwd', '\r\n/root\r\n');
      await command('make -f /spool/repeat.mk', 'no space for a recursive invocation');
      await command('echo $?', '\r\n1\r\n');
      const partial = await command('make -f /spool/partial.mk', '\r\nrecovered\r\n');
      assert.match(partial, /no space for a recursive invocation/);
      await command('echo $?', '\r\n0\r\n');
      await command('rm /spool/outer.out', prompt);
      await command('make -f /spool/outer.mk', '\r\nending [all] [parent]\r\n');
      await command('export MODE=environment', prompt);
      const inherited = await command('make -esi -f /spool/flags.mk', '\r\nflags-parent\r\n');
      assert.match(inherited, /\r\nflags-child \[environment\]\r\n/);
      assert.match(inherited, /\r\nflags-survived\r\n/);
      assert.doesNotMatch(inherited, /\r\necho flags-child|\r\nfalse\r\n/);
      await command('echo $?', '\r\n0\r\n');
      await command("MAKEFLAGS='-n -s'", prompt);
      const local = await command('make -f /spool/flags-child.mk', prompt);
      assert.match(local, /\r\nflags-child \[child\]\r\n/);
      assert.doesNotMatch(local, /flags-survived/);
      await command('echo $?', '\r\n1\r\n');
      await command('export MAKEFLAGS', prompt);
      const preview = await command('make -C /spool -f flags-child.mk', '\r\necho flags-survived\r\n');
      assert.doesNotMatch(preview, /\r\nflags-child \[child\]\r\n|\r\nflags-survived\r\n/);
      await command('echo $?', '\r\n0\r\n');
      await command('export MAKEFLAGS=ise', prompt);
      await command('make -f /spool/flags.mk', '\r\nflags-parent\r\n');
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: recursive make restores the parent recipe, variables, and directory after success or failure.');
  console.log('Passed: make reads exported flags and propagates -e, -i and -s to sub-makes.');
}

async function checkBsdProgMake(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'bsd-prog-input');
  const files = [
    ['Makefile', 'PROG=\ttrue\n\n.include <bsd.prog.mk>\n'],
    ['true.c', readFileSync('vendor/freebsd-2.2.8/usr.bin/true/true.c')],
    ['true.1', 'TRUE(1)\n'],
    ['flags.mk', [
      'PROG=\tflagtest', 'SRCS=\tflag.c', 'CFLAGS+=\t-DFLAG=23',
      'MAN1=', '.include <bsd.prog.mk>', '',
    ].join('\n')],
    ['flag.c', '#include <unistd.h>\n#ifdef FLAG\n#include "local.h"\n#endif\nint main(void){return FLAG + BONUS;}\n'],
    ['broken.c', '#include "no-such-header.h"\n'],
    ['local.h', '#define BONUS 19\n'],
  ];
  try {
    for (const [name, data] of files) {
      writeFileSync(input, data);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
    }
    const timed = [...serial, '-rtc', 'base=2024-02-29T12:15:00,clock=vm'];
    await withGuest(timed, async (_guest, expect, command) => {
      await expect(prompt);
      await command('ls -1 /usr/share/mk', '\r\nbsd.prog.mk\r\n');
      await command('cd /spool', prompt);
      await command('touch -t 202402291200.00 true.c', prompt);
      await command('make', 'cc: wrote true');
      await command('./true', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('make', 'true is up to date.');
      await command('make install', prompt);
      await command('/usr/local/bin/true', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cmp true.1 /usr/man/man1/true.1', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('man -w 1 true', '\r\n/usr/man/man1/true.1\r\n');
      await command('make DESTDIR=/spool/stage BINDIR=/sbin NOMAN=1 install', prompt);
      await command('test -x /spool/stage/sbin/true && test ! -e /spool/stage/usr/man/man1/true.1', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('make clean', prompt);
      await command('test ! -e /spool/true && test -e /usr/local/bin/true', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('touch -t 202402291200.00 flag.c local.h', prompt);
      await command('cc -M -DFLAG=23 -UFLAG flag.c', '\r\nflag.o: flag.c /usr/include/unistd.h\r\n');
      await command('make -f flags.mk depend', prompt);
      const dependency = '_BSD_HEADERS+=flag.c /spool/local.h /usr/include/unistd.h\r\n';
      await command('cat .depend', dependency);
      await command('make -f flags.mk install', 'cc: wrote flagtest');
      await command('/usr/local/bin/flagtest', prompt);
      await command('echo $?', '\r\n42\r\n');
      await command('make -f flags.mk -q flagtest', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('sleep 2', prompt);
      await command(`echo '#define BONUS 20' > local.h`, prompt);
      await command('make -f flags.mk -q flagtest', prompt);
      await command('echo $?', '\r\n1\r\n');
      await command('make -f flags.mk', 'cc: wrote flagtest');
      await command('./flagtest', prompt);
      await command('echo $?', '\r\n43\r\n');
      await command('make -f flags.mk SRCS=broken.c depend', 'unsupported syntax or size');
      await command('echo $?', '\r\n1\r\n');
      await command('cat .depend', dependency);
      assert.doesNotMatch(await command('ls -a', prompt), /\.depend\.(?:raw|tmp)/);
      await command('make -f flags.mk cleandepend', prompt);
      await command('test ! -e .depend', prompt);
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: bsd.prog.mk builds, installs, and regenerates header dependencies for single-source BSD programs.');
}

async function checkBsdSubdirMake(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'bsd-subdir-input');
  const files = [
    ['parent.mk', 'SUBDIR=one two\n.include <bsd.subdir.mk>\n', 'tree/Makefile'],
    ['one.mk', 'PROG=first\n.include <bsd.prog.mk>\n', 'tree/one/Makefile'],
    ['two.mk', 'PROG=second\n.include <bsd.prog.mk>\n', 'tree/two/Makefile'],
    ['first.c', 'int main(void){return 41;}\n', 'tree/one/first.c'],
    ['second.c', 'int main(void){return 42;}\n', 'tree/two/second.c'],
  ];
  try {
    for (const [name, data] of files) {
      writeFileSync(input, data);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cd /spool', prompt);
      await command('mkdir -p tree/one tree/two', prompt);
      for (const [name, , destination] of files) {
        await command('cp ' + name + ' ' + destination, prompt);
      }
      await command('make -C tree depend', '===> two');
      await command('echo $?', '\r\n0\r\n');
      await command('cat tree/one/.depend', '\r\n_BSD_HEADERS+=first.c\r\n');
      await command('cat tree/two/.depend', '\r\n_BSD_HEADERS+=second.c\r\n');
      const output = await command('make -C tree MAKE=/usr/bin/make DESTDIR=/spool/stage all install',
        'chmod +x "/spool/stage/usr/local/bin/second"');
      assert.match(output, /===> one\r\n[\s\S]*cc: wrote first\r\n===> two\r\n/);
      await command('echo $?', '\r\n0\r\n');
      await command('pwd', '\r\n/spool\r\n');
      await command('/spool/stage/usr/local/bin/first', prompt);
      await command('echo $?', '\r\n41\r\n');
      await command('/spool/stage/usr/local/bin/second', prompt);
      await command('echo $?', '\r\n42\r\n');
      await command('make -C tree clean cleandepend', 'rm -f .depend');
      await command('echo $?', '\r\n0\r\n');
      await command('test ! -e tree/one/.depend && test ! -e tree/two/.depend', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('test ! -e tree/one/first && test ! -e tree/two/second', prompt);
      await command('echo $?', '\r\n0\r\n');
      const failed = await command('make -C tree SUBDIR="absent one"', '===> absent');
      assert.doesNotMatch(failed, /===> one/);
      await command('echo $?', '\r\n1\r\n');
      await command('make -C tree SUBDIR=', prompt);
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: bsd.subdir.mk visits two programs for each target, stages the binaries, and stops on failure.');
}

async function checkMakeModifiers(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'make-modifiers.mk');
  writeFileSync(input, [
    'FALLBACK=/etc/passwd', 'PRESENT=ready', 'EMPTY=',
    'all: ${UNSET:U$(FALLBACK)}',
    '\t@echo "$<|${PRESENT:Uwrong}|${EMPTY:Uwrong}|${UNSET:Dwrong}"',
    '\t@echo "${PRESENT:D${EMPTY:Dkept}}|$(UNSET:U${PRESENT})|${UNSET:U}"',
    'bad:', '\t@echo ${PRESENT:Zwrong}',
    'unclosed:', '\t@echo ${UNSET:U${FALLBACK}',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'modifiers.mk', input]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('make -f /spool/modifiers.mk all', '\r\n/etc/passwd|ready||\r\nkept|ready|\r\n');
      await command('make -f /spool/modifiers.mk PRESENT=override all', '\r\n/etc/passwd|override||\r\nkept|override|\r\n');
      for (const target of ['bad', 'unclosed']) {
        await command('make -f /spool/modifiers.mk ' + target, 'make: invalid or oversized recipe expansion');
        await command('echo $?', '\r\n2\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: make :U and :D handle defined, empty, and unset values, nested references, and prerequisites.');
}

async function checkMakePathModifiers(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'make-paths.mk');
  writeFileSync(input, [
    'MAIN=/usr/src/main.c', 'REST=port/util.h   plain .profile dir.with.dot/name',
    'FILES=$(MAIN) $(REST)', 'SYSTEM=/etc/passwd',
    'all: ${SYSTEM:H}',
    '\t@echo "$<|${FILES:H}|${FILES:T}"',
    '\t@echo "${FILES:R}|${FILES:E}|${MISSING:H}"',
    'edges:',
    '\t@echo "${EDGE:T}|${EDGE:H}"',
    'FILTERS=alpha.c beta.h gamma.c delta literal[1].c',
    'filter: ${SYSTEM:M/etc/*}',
    '\t@echo "$<|${FILTERS:M*.c}|${FILTERS:N*.c}"',
    '\t@echo "${FILTERS:M[a-c]*}|${FILTERS:Mliteral\\[?\\].c}|${FILTERS:Mnone*}"',
    '\t@echo "${FILTERS:N}|${FILTERS:M}"',
    '\t@echo "${FILTERS:M[[:alpha:]]eta.h}"',
    'FILESRC=/etc/passwd.txt',
    'suffix: ${FILESRC:.txt=}',
    '\t@echo "$<|${FILTERS:.c=.object}|${FILTERS:.c=}"',
    '\t@echo "${SMALL:=.extra}|${MISSING:.c=.o}"',
    'overflow:', '\t@echo ${FILTERS:=' + 'x'.repeat(64) + '}',
    'pattern:', '\t@echo ${FILTERS:%.c=%.o}',
    'bad:', '\t@echo ${FILES:TH}',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'paths.mk', input]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('make -f /spool/paths.mk all',
        '\r\n/etc|/usr/src port . . dir.with.dot|main.c util.h plain .profile name\r\n' +
        '/usr/src/main port/util plain  dir.with|c h profile dot/name|\r\n');
      await command('make -f /spool/paths.mk EDGE="/file folder/" edges', '\r\nfile | folder\r\n');
      await command('make -f /spool/paths.mk filter',
        '\r\n/etc/passwd|alpha.c gamma.c literal[1].c|beta.h delta\r\n' +
        'alpha.c beta.h|literal[1].c|\r\nalpha.c beta.h gamma.c delta literal[1].c|\r\nbeta.h\r\n');
      await command('make -f /spool/paths.mk SMALL=abc suffix',
        '\r\n/etc/passwd|alpha.object beta.h gamma.object delta literal[1].object|' +
        'alpha beta.h gamma delta literal[1]\r\nabc.extra|\r\n');
      for (const target of ['overflow', 'pattern']) {
        await command('make -f /spool/paths.mk ' + target, 'make: invalid or oversized recipe expansion');
        await command('echo $?', '\r\n2\r\n');
      }
      await command('make -f /spool/paths.mk bad', 'make: invalid or oversized recipe expansion');
      await command('echo $?', '\r\n2\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: make path modifiers, glob filters, and literal suffix replacement handle expanded word lists and size limits.');
}

async function checkMakeSubstitution(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'make-substitute.mk');
  writeFileSync(input, [
    'WORDS=ark arkark barc xark ark/ark ARK',
    'PATHSOURCE=/etc/wd', 'REPEATED=aaaa', 'PART=ark/ark',
    'all: ${PATHSOURCE:S/wd/passwd/}',
    `\t@echo '$<|\${WORDS:S/ark/x/}|\${WORDS:S/ark/x/g}'`,
    `\t@echo '\${WORDS:S/^ark/y/}|\${WORDS:S/ark$/z/}'`,
    `\t@echo '\${WORDS:S/^ark$//}|\${MISSING:S/w/x/}'`,
    `\t@echo '\${PART:S/ark\\/ark/<&>/}|\${PART:S|/|\\&|}|\${PART:S|$|.o|g}'`,
    `\t@echo '\${REPEATED:S/aa/aaa/g}|\${REPEATED:S/^/start-/g}'`,
    'overflow:', '\t@echo ${REPEATED:S/a/' + 'q'.repeat(45) + '/g}',
    'truncated:', '\t@echo ${PART:S/ark/x}',
    'badflag:', '\t@echo ${PART:S/ark/x/z}',
    'QUOTED=/spool/quoted file',
    "LITERAL=left; false | $$HOME * 'x'",
    'LONG=' + 'x '.repeat(63) + 'x',
    'quote:', '\t@cat ${QUOTED:Q}', '\t@echo ${LITERAL:Q}',
    '\t@echo empty${MISSING:Q}value',
    'quote-overflow:', '\t@echo ${LONG:Q}',
    'quote-invalid:', '\t@echo ${PART:Qz}',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'subst.mk', input]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('make -f /spool/subst.mk all',
        '\r\n/etc/passwd|x xark barc xx x/ark ARK|x xx barc xx x/x ARK\r\n' +
        'y yark barc xark y/ark ARK|z arkz barc xz ark/z ARK\r\n' +
        'arkark barc xark ark/ark ARK|\r\n<ark/ark>|ark&ark|ark/ark.o\r\naaaaaa|start-aaaa\r\n');
      await command('write "/spool/quoted file" file contents', prompt);
      await command('make -f /spool/subst.mk quote',
        "\r\nfile contents\r\nleft; false | $HOME * 'x'\r\nemptyvalue\r\n");
      await command('echo $?', '\r\n0\r\n');
      for (const target of ['overflow', 'truncated', 'badflag', 'quote-overflow', 'quote-invalid']) {
        await command('make -f /spool/subst.mk ' + target, 'make: invalid or oversized recipe expansion');
        await command('echo $?', '\r\n2\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: make :S replaces literal text in each word, handles anchors and escapes, and rejects malformed or oversized substitutions.');
  console.log('Passed: make :Q preserves whitespace and shell metacharacters in recipe arguments.');
}

async function checkMakeConditionals(serial) {
  const clean = readFileSync(disk);
  const files = [
    ['conditional.mk', [
      'KNOWN=', '.ifdef KNOWN', 'BASE=base', '.else', '.include "missing.mk"', '.endif',
      '.ifdef CHOICE', '.include "condition-child.mk"', '.else', 'VALUE=default', '.endif',
      '.ifndef EXPORTED', 'ENV=none', '.else', 'ENV=export', '.endif',
      '.ifdef LATE', '.include "missing.mk"', '.endif', 'LATE=1',
      'all:', '\t@echo ${BASE}:${VALUE}:${ENV}', '',
    ].join('\r\n')],
    ['condition-child.mk', [
      '.ifndef NEVER', '.ifdef KNOWN', 'VALUE=chosen', '.else', 'VALUE=wrong', '.endif',
      '.else', '.include "missing.mk"', '.endif',
    ].join('\n')],
    ['undef.mk', [
      'DROP=old', 'KEEP=old', 'EXPORTED=local', 'CC=override',
      '  .undef DROP # remove the global value', '.undef EXPORTED', '.undef CC',
      '.if defined(DROP)', 'SEEN=defined', '.else', 'SEEN=missing', '.endif',
      '.if defined(NEVER)', '.undef KEEP', '.endif', 'DROP?=next',
      'all:', '\t@echo ${DROP}:${KEEP}:${EXPORTED}:${CC}:${SEEN}', '',
    ].join('\n')],
    ['condition-chain.mk', [
      '.if defined(FIRST)', 'ARM=first', '.elif defined(SECOND)', 'ARM=second',
      '.elifdef THIRD', 'ARM=third', '.elifndef FALLBACK', 'ARM=implicit', '.else', 'ARM=last', '.endif',
      '.if !defined(ABSENT)', '.ifdef !ABSENT', 'GUARD=yes', '.endif', '.endif',
      'all:', '\t@echo ${ARM}:${GUARD}', '',
    ].join('\n')],
    ['condition-values.mk', [
      'MODE?=stock', 'ALIAS=${MODE}', 'RECURSE=${RECURSE}',
      '.if "${ALIAS}" == "from CF"', 'ARM=cf',
      '.elif ${MODE} != stock', 'ARM=custom',
      '.else', 'ARM=stock', '.endif',
      '.if "${UNSET}" == ""', '.if "a!=b" == "a!=b" # quoted operator',
      'EMPTY=yes', '.elif "${RECURSE}" == no', 'EMPTY=no', '.endif', '.endif',
      '.if "${MODE}" == never', '.if "${RECURSE}" == no', '.endif', '.endif',
      '.if "${.TARGET}" == ""', 'TARGET_UNSET=yes', '.endif',
      'all:', '\t@echo ${ARM}:${MODE}:${EMPTY}:${TARGET_UNSET}', '',
    ].join('\n')],
    ['condition-numbers.mk', [
      'VERSION?=220000',
      '.if ${VERSION} < 220000', 'ARM=old',
      '.elif ${VERSION} >= 0x35b60', 'ARM=new',
      '.else', 'ARM=wrong', '.endif',
      '.if 65536 > 65535', '.if -0X80000000 <= -2147483648',
      '.if 0x7fffffff >= 2147483647', '.if +016 == 16',
      '.if -65535 != -65536', '.if "016" != 16',
      'LIMITS=yes', '.endif', '.endif', '.endif', '.endif', '.endif', '.endif',
      'all:', '\t@echo ${ARM}:${LIMITS}', '',
    ].join('\n')],
    ['condition-empty.mk', [
      'VALUE?=', 'ALIAS=${VALUE}', 'RECURSE=${RECURSE}',
      'SRCS=one.c two.h', 'FALLBACK=known',
      '.if !empty(ALIAS)', 'ARM=value',
      '.elif empty(LATE)', 'ARM=empty',
      '.else', 'ARM=late', '.endif',
      '.if empty(UNDEFINED)', 'ABSENT=yes',
      '.elif empty(RECURSE)', 'ABSENT=no', '.endif',
      '.if !empty(SRCS:M*.c)', 'SRC=c', '.endif',
      '.if empty(SRCS:M*.s)', 'ASM=none', '.endif',
      '.if !empty(UNDEFINED:U${FALLBACK})', 'DEFAULT=yes', '.endif',
      '.if !empty(SRCS )', 'SPACE=yes', '.endif',
      'all:', '\t@echo ${ARM}:${ABSENT}:${SRC}:${ASM}:${DEFAULT}:${SPACE}', '',
    ].join('\n')],
    ['condition-path.mk', [
      'FILE?=path (test).txt', 'CYCLE=${CYCLE}',
      '.if exists("${FILE}")', 'FOUND=local',
      '.elif exists(/etc/passwd)', 'FOUND=stock', '.endif',
      '.if !exists("${UNSET}")', 'UNSET_OK=yes',
      '.elif exists("${CYCLE}")', 'UNSET_OK=no', '.endif',
      'all:', '\t@echo ${FOUND}:${UNSET_OK}', '',
    ].join('\n')],
    ['condition-bad.mk', '.ifdef NEVER\n.else\n.else\n.endif\nall:\n\t@echo unexpected\n'],
    ['condition-open.mk', '.ifndef NEVER\nall:\n\t@echo unexpected\n'],
    ['condition-elif.mk', '.ifdef NEVER\n.else\n.elifdef NEVER\n.endif\nall:\n\t@echo unexpected\n'],
    ['condition-operator.mk', '.if a <> b\n.endif\nall:\n\t@echo unexpected\n'],
    ['condition-overflow.mk', '.if 2147483648 > 0\n.endif\nall:\n\t@echo unexpected\n'],
    ['condition-relational.mk', '.if word <= 0\n.endif\nall:\n\t@echo unexpected\n'],
    ['condition-empty-invalid.mk', '.if empty()\n.endif\nall:\n\t@echo unexpected\n'],
    ['condition-path-invalid.mk', '.if exists(a b)\n.endif\nall:\n\t@echo unexpected\n'],
  ];
  for (const [name, content] of files) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const make = 'make -f /spool/conditional.mk';
    await command(make, '\r\nbase:default:none\r\n');
    await command('export EXPORTED=', prompt);
    await command(`${make} CHOICE=`, '\r\nbase:chosen:export\r\n');
    await command('unset EXPORTED', prompt);
    await command(`${make} NOTE="value with spaces" CHOICE=1`, '\r\nbase:chosen:none\r\n');
    await command('export EXPORTED=inherited', prompt);
    const undef = 'make -f /spool/undef.mk';
    await command(undef, '\r\nnext:old:inherited:cc:missing\r\n');
    await command(`${undef} DROP=cli`, '\r\ncli:old:inherited:cc:defined\r\n');
    await command(`${undef} -V EXPORTED -V DROP`, '\r\ninherited\r\nnext\r\n');
    await command('unset EXPORTED', prompt);
    const chain = 'make -f /spool/condition-chain.mk';
    for (const [args, arm] of [['FIRST= SECOND= THIRD=', 'first'], ['SECOND= THIRD=', 'second'],
      ['THIRD=', 'third'], ['', 'implicit'], ['FALLBACK=1', 'last']]) {
      await command(args ? `${chain} ${args}` : chain, `\r\n${arm}:yes\r\n`);
    }
    const values = 'make -f /spool/condition-values.mk';
    await command(values, '\r\nstock:stock:yes:yes\r\n');
    await command('export MODE=environment', prompt);
    await command(values, '\r\ncustom:environment:yes:yes\r\n');
    await command(`${values} MODE=earlier MODE="from CF"`, '\r\ncf:from CF:yes:yes\r\n');
    await command('unset MODE', prompt);
    const numbers = 'make -f /spool/condition-numbers.mk';
    await command(numbers, '\r\nnew:yes\r\n');
    await command(`${numbers} VERSION=219999`, '\r\nold:yes\r\n');
    const emptiness = 'make -f /spool/condition-empty.mk';
    await command(emptiness, '\r\nempty:yes:c:none:yes:yes\r\n');
    await command(`${emptiness} VALUE="from command line"`, '\r\nvalue:yes:c:none:yes:yes\r\n');
    await command(`${emptiness} LATE=1`, '\r\nlate:yes:c:none:yes:yes\r\n');
    await command('export VALUE=environment', prompt);
    await command(emptiness, '\r\nvalue:yes:c:none:yes:yes\r\n');
    await command(`${emptiness} VALUE=`, '\r\nempty:yes:c:none:yes:yes\r\n');
    await command('unset VALUE', prompt);
    const paths = 'make -C /spool -f condition-path.mk';
    await command(paths, '\r\nstock:yes\r\n');
    await command('write "/spool/path (test).txt" example', prompt);
    await command(paths, '\r\nlocal:yes\r\n');
    await command(`${paths} FILE=/spool`, '\r\nlocal:yes\r\n');
    await command('pwd', '\r\n/root\r\n');
    for (const name of ['condition-bad.mk', 'condition-open.mk', 'condition-elif.mk',
      'condition-operator.mk', 'condition-overflow.mk', 'condition-relational.mk',
      'condition-empty-invalid.mk', 'condition-path-invalid.mk']) {
      const result = await command(`make -f /spool/${name}`, 'make: bad or missing rule');
      assert.doesNotMatch(result, /\r\nunexpected\r\n/);
      await command('echo $?', '\r\n1\r\n');
    }
  });
  writeFileSync(disk, clean);
  console.log('Passed: make selects nested branches using file and empty tests, string and 32-bit comparisons, and command-line overrides.');
}

async function checkMakeIncludes(serial) {
  const clean = readFileSync(disk);
  const recipe = '\nboundary:\n\t@echo manifest at limit\n';
  const atLimit = '#'.padEnd(1271 - recipe.length, '=') + recipe;
  const assignmentAtLimit = 'SPARE='.padEnd(1271 - recipe.length, 'x') + recipe;
  const inactive = '.if 0 == 1\n' + 'UNUSED=conditional text\n'.repeat(80) + '.endif\n';
  const inlineComment = count => 'VALUE=ready \\# literal #' + ' ignored'.repeat(count) + '\n' +
    '.include "mk #.part"\nall:\n\t@echo $(VALUE) $(INCLUDED) # kept in recipe\n';
  const files = [
    ['mk-project', 'VALUE=-DMAKE_TEST=1\nFLAGS_DIR=cfg\nFLAGS_FILE?=shared flags.mk\n' +
      '.include "${FLAGS_DIR}/$(FLAGS_FILE)" # local settings\n' +
      '.include "${RECIPE:U/spool/mk-recipe}"'],
    ['mk-flags', 'PARENT=..\r\n  .include "${PARENT}/defaults.mk"\r\nVALUE=-DMAKE_TEST=73'],
    ['mk-defaults', 'EXTRA=-D SECOND_FLAG'],
    ['mk-opt', [
      ...Array.from({ length: 9 }, (_, index) => '.sinclude "missing-' + index + '.mk"'),
      '-include absent.d', '-include mk-defaults',
      'optional:', '\t@echo optional $(EXTRA)', '',
    ].join('\n')],
    ['mk-opt-cycle', '.sinclude "mk-opt-cycle"\n'],
    ['mk-opt-bad', '-include "unavailable.mk" unexpected\n'],
    ['mk-search', 'PART=shared flags.mk\nSYSTEM=common.mk\n' +
      '.include "one.mk"\n.include "$(PART)"\n.include <$(SYSTEM)> # system\n' +
      '.include "system fallback.mk"\n.sinclude <missing.mk>\n'],
    ['mk-angle-bad', '.include <missing.mk\n'],
    ['mk-source-search', '.include <Makefile.net-shell>\n'],
    ['mk-defined', '.ifdef ENABLE\nSELECTED = ${ENABLE}\n.else\nSELECTED = off\n.endif\n' +
      'KEEP ?= default\nMODE = local\n.undef REMOVE\n'],
    ['mk-recipe', '.PHONY: /spool/from-fragments\n/spool/from-fragments: /spool/mk-fragment.c\n' +
      '\t@$(CC) $(VALUE) $(EXTRA) -o ${.TARGET} $<'],
    ['mk-fragment.c', 'int main(void){return MAKE_TEST + SECOND_FLAG;}\n'],
    ['mk-missing', '/spool/from-fragments:\n\t@write /spool/from-fragments no\n.include "unavailable.mk"\n'],
    ['mk-cycle', '.include "mk-cycle"\n'],
    ['mk-long', '.include "mk-values"\n.include "mk-values"\n'],
    ['mk-values', 'SPARE=value for a fragment that exceeds the combined manifest limit\n'.repeat(13)],
    ['mk-comment-fragments', '.include "mk-padded"\n.include "mk-padded"\n' +
      'RESULT=ready \\\n # end of assignment\nRESULT+=now\n' +
      'all:\n\t@echo $(RESULT) # recipe comment\n'],
    ['mk-padded', '# 286BSD make fragment used to test the total manifest length\n'.repeat(13)],
    ['mk-inline-comments', inlineComment(256)],
    ['mk-inline-large', inlineComment(900)],
    ['mk-large-source', inactive + '.include "mk-large-include"\n' +
      'all:\n\t@echo large input $(FRAGMENT)\n'],
    ['mk-large-include', inactive + 'FRAGMENT=read\n'],
    ['mk-frame-limit', '.if 0 == 1\n' + 'IGNORE=0\n'.repeat(665) + '.endif\n.include "mk-defaults"\n'],
    ...Array.from({ length: 9 }, (_, index) => ['mk-depth-' + index,
      index < 8 ? '.include "mk-depth-' + (index + 1) + '"\n' : 'DEPTH=eight\n']),
    ['mk #.part', 'INCLUDED=yes\n'],
    ['mk-at-limit', atLimit],
    ['mk-cli-limit', assignmentAtLimit],
    ['mk-comment-over-limit', atLimit + '\n'],
    ['mk-over-limit', assignmentAtLimit + '\n'],
  ];
  for (const [name, contents] of files) {
    const input = join(scratch, name);
    writeFileSync(input, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('mkdir -p /spool/project/cfg', prompt);
    await command('cp /spool/mk-project /spool/project/Makefile', prompt);
    await command('cp /spool/mk-flags "/spool/project/cfg/shared flags.mk"', prompt);
    await command('test -f "/spool/project/cfg/shared flags.mk"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cp /spool/mk-defaults /spool/project/defaults.mk', prompt);
    await command('make -f /spool/project/Makefile -V VALUE -V EXTRA', '\r\n-DMAKE_TEST=73\r\n-D SECOND_FLAG\r\n');
    await command('make -f /spool/project/Makefile -V VALUE -V EXTRA FLAGS_FILE=../defaults.mk',
      '\r\n-DMAKE_TEST=1\r\n-D SECOND_FLAG\r\n');
    await command('make -f /spool/project/Makefile -n', 'cc -DMAKE_TEST=73 -D SECOND_FLAG -o /spool/from-fragments /spool/mk-fragment.c');
    await command('test -e /spool/from-fragments', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('cd /spool/project', prompt);
    await command('make', 'cc: wrote /spool/from-fragments');
    await command('make -f /spool/mk-at-limit', '\r\nmanifest at limit\r\n');
    await command('make -f /spool/mk-comment-over-limit', '\r\nmanifest at limit\r\n');
    const preview = await command('make -f /spool/mk-comment-fragments -n', ' # recipe comment');
    assert.match(preview, /\r\necho ready +now # recipe comment\r\n/);
    for (const input of ['mk-inline-comments', 'mk-inline-large']) {
      const compact = await command('make -f /spool/' + input + ' -n', 'kept in recipe');
      assert.match(compact, /\r\necho ready # literal +yes # kept in recipe\r\n/);
    }
    await command('make -f /spool/mk-large-source', '\r\nlarge input read\r\n');
    await command('make -f /spool/mk-depth-0 -v DEPTH', '\r\neight\r\n');
    await command('make -f /spool/mk-frame-limit', 'make: manifest too large');
    await command('echo $?', '\r\n1\r\n');
    await command('make -f /spool/mk-cli-limit VALUE=overflow', 'make: manifest too large');
    await command('echo $?', '\r\n1\r\n');
    await command('make -f /spool/mk-cli-limit', '\r\nmanifest at limit\r\n');
    await command('make -f /spool/mk-opt', '\r\noptional -D SECOND_FLAG\r\n');
    await command('mkdir "/spool/mk one" /spool/mk2 /spool/sys1 /spool/sys2', prompt);
    await command('cp /spool/mk-search /spool/project/path.mk', prompt);
    await command('write /spool/project/one.mk LOCAL=inside', prompt);
    await command('write "/spool/mk one/one.mk" LOCAL=outside', prompt);
    await command('write "/spool/mk one/shared flags.mk" COMMON=first', prompt);
    await command('write "/spool/mk2/shared flags.mk" COMMON=second', prompt);
    await command('write /spool/project/common.mk SYSTEM_TAG=local', prompt);
    await command('write "/spool/mk one/common.mk" SYSTEM_TAG=include', prompt);
    await command('write /spool/sys2/common.mk SYSTEM_TAG=system', prompt);
    await command('write "/spool/sys2/system fallback.mk" FALLBACK=found', prompt);
    await command('write "/spool/mk one/shared-top.mk" RESULT=top', prompt);
    await command('make -I "../mk one" -C /spool/project -I../mk2 -m ../sys1 -m../sys2 -f path.mk ' +
      '-V LOCAL -V COMMON -V SYSTEM_TAG -V FALLBACK', '\r\ninside\r\nfirst\r\nsystem\r\nfound\r\n');
    await command('make -I ../mk2 -I "../mk one" -m ../sys2 -f path.mk -V COMMON', '\r\nsecond\r\n');
    await command('make -I "../mk one" -f shared-top.mk -V RESULT', '\r\ntop\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('make -f /usr/src/sys/kern/Makefile.net-shell -V KERN', '\r\n/usr/src/sys/kern\r\n');
    await command('make -I /usr/src/sys/kern -f Makefile.net-shell -V KERN', '\r\n/usr/src/sys/kern\r\n');
    await command('make -m /usr/src/sys/kern -f /spool/mk-source-search -V KERN', '\r\n/usr/src/sys/kern\r\n');
    await command('make -DENABLE -C /spool/project -D KEEP -f /spool/mk-defined -D MODE -D REMOVE -v ' +
      'SELECTED -v KEEP -v MODE -v REMOVE', '\r\n1\r\n1\r\nlocal\r\n\r\n');
    await command('make -D MODE -f /spool/mk-defined -v MODE MODE=cli', '\r\ncli\r\n');
    await command('make -f /spool/mk-defined -v SELECTED -v KEEP', '\r\noff\r\ndefault\r\n');
    await command('make -f path.mk -V COMMON', 'make: bad or missing rule');
    await command('echo $?', '\r\n1\r\n');
    for (const options of ['-I', '-m ""', '-I / -I / -I / -I / -I /', '-D', '-D bad=1']) {
      await command('make ' + options, 'usage: make');
      await command('echo $?', '\r\n1\r\n');
    }
    for (const name of ['mk-long', 'mk-over-limit']) {
      await command('make -f /spool/' + name, 'make: manifest too large');
      await command('echo $?', '\r\n1\r\n');
    }
    for (const name of ['mk-missing', 'mk-cycle', 'mk-opt-cycle', 'mk-opt-bad', 'mk-angle-bad']) {
      await command('make -f /spool/' + name, 'make: bad or missing rule');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('/spool/from-fragments', prompt);
    await command('echo $?', '\r\n74\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: make reads nested fragments, accepts a 1,271-byte manifest, and rejects missing, cyclic, or oversized inputs.');
  console.log('Passed: optional make fragments skip missing files and retain errors for invalid syntax and include cycles.');
  console.log('Passed: make searches local, -I, and -m paths in order and uses only system paths for angle includes.');
  console.log('Passed: make -D sets global variables before conditionals and preserves assignment order.');
}

async function checkCaseScripts(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'case-input');
  const continuedPatterns = Array.from({ length: 8 }, (_, index) =>
    '\t' + String(index).repeat(108) + ' |');
  const nestedInline = [
    'for ITEM in exec_prefix bindir last; do',
    '  case "$ITEM" in',
    '    *_prefix | bindir ) case "$ITEM" in *_prefix ) continue;; esac;;',
    '  esac',
    '  echo "visited:$ITEM"',
    'done',
    'case yes in',
    '  no) case "$MISSING" in *) echo unreachable;; esac;;',
    '  yes) case inner in inner) echo nested-case;; esac;;',
    'esac',
    'for ITEM in one two; do',
    '  case "$ITEM" in one) break;; esac',
    '  echo unreachable',
    'done',
    'echo nested-inline-done', '',
  ].join('\n');
  const files = [
    ['cases.sh', [
      'BOX="i286 machine"', 'case "$BOX" in', 'i386 | amd64)', 'echo skipped', ';;',
      'ppc | i?86* )', 'if test "$BOX" = "i286 machine"; then', 'echo selected "$BOX"',
      'false', 'else', 'echo skipped', 'fi', ';;', '* )', 'echo skipped', ';;', 'esac',
      'echo "case-status=$?"',
      'case "${MISSING:-}" in', 'fixed)', 'echo skipped', ';;', '*)', 'echo empty subject', 'esac',
      'case cf in', 'disk) echo skipped;;', 'c?) echo "inline ;; retained" ; false ;;',
      '*) echo skipped ;;', 'esac', 'echo "inline-status=$?"',
      'case i286-machine in', 'i[3-6]86*) echo skipped ;;',
      'i[1-2]86-[!x-z]*) echo selected range ;;', 'esac',
      'case "file]tail" in', '*[]-]tail) echo closing bracket ;;', 'esac',
      'case ")" in', '[()|]) echo separator in set ;;', 'esac',
      'case "before[" in', '*[) echo literal opening bracket ;;', 'esac',
      'case "two words" in', '*" "*) echo quoted space ;;', 'esac',
      'case "x|y)" in', 'x\\|y\\)) echo escaped delimiters ;;', 'esac',
      'case "*?" in', "'*?') echo quoted wildcards ;;", 'esac',
      'case "" in', '"") echo empty pattern ;;', 'esac',
      'case "]" in', '[\\]]) echo escaped bracket member ;;', 'esac',
      "CASE_GLOB='*.c'", 'case hello.c in $CASE_GLOB) echo expanded wildcard;; esac',
      'case hello.c in "$CASE_GLOB") echo skipped;; *) echo protected wildcard;; esac',
      "CASE_WORD='two words | )'", 'case "$CASE_WORD" in $CASE_WORD) echo expanded spaces and separators;; esac',
      'case $CASE_WORD in $CASE_WORD) echo unsplit subject;; esac',
      "CASE_NL='", "'", "CASE_MULTI='above", "below'",
      'case $CASE_MULTI in *$CASE_NL*) echo newline in subject;; esac',
      'CASE_EMPTY=', 'case $CASE_EMPTY in "") echo unquoted empty subject;; esac',
      'case "x|y)" in ${MISSING:-"x|y)"}) echo expanded default;; esac',
      'set -u', 'case selected in selected|$MISSING) echo selected before expansion;;',
      '$MISSING) echo skipped;; esac', 'set +u',
      'case text in', `'${'x'.repeat(95)}$${'x'.repeat(40)}'\\`,
      `'${'x'.repeat(100)}') echo skipped;;`, '*) echo long literal pattern;; esac',
      'case "i286 with spaces" in', ...continuedPatterns.map(line => line + ' \\'),
      '"i286 with spaces") echo long alternatives;; *) echo skipped;; esac',
      'case unknown in', ...continuedPatterns,
      'never) echo skipped;; *) echo fallback after long alternatives;; esac',
      'case x in', ...Array(5).fill('x|'.repeat(51) + '\\'),
      'x) echo 256 matching alternatives;; *) echo skipped;; esac',
      'if false; then', 'case ignored in', '*)', 'echo skipped', ';;', 'esac', 'fi',
      'case outer in', 'miss)', 'case poison in', '*) echo skipped ;;', 'esac', ';;',
      'outer) case inner in', 'inner) echo nested-case ;;', 'esac',
      'echo resumed outer arm', ';;', '*) echo skipped ;;', 'esac',
      'case outer in', 'outer)', 'case inner in', 'inner) echo nested close ;;',
      'esac ;;', '*) echo skipped ;;', 'esac; echo after nested close',
      'case outer in', 'outer)', 'case inner in', 'inner)', 'echo implicit last arm',
      'esac;;', 'esac; echo after implicit arm',
      'case cf in disk) echo "${UNSET:?skipped arm}";; cf) echo same-line; false;; *) echo skipped;; esac',
      'echo "same-line-status=$?"',
      'case cf in',
      'disk) echo skipped;; cf) echo multiple arms;; esac',
      'if true; then case "two words" in "two words") echo nested inline;; esac; fi',
      'case cf in', 'cf)', 'if false; then', 'echo skipped',
      'else echo closed else; fi ;;', '*) echo skipped ;;', 'esac',
      'case cf in', 'cf)', 'if true',
      'then echo closed then; fi;;', '*) echo skipped ;;', 'esac',
      'case cf in', '(cf) echo opening parenthesis', ';; esac',
      'case empty in esac',
      'echo "empty-case-status=$?"',
      'case "$(echo \'two words\')" in "two words") echo captured subject;; esac',
      'case `echo abc | tr a-z A-Z` in',
      'ABC) echo captured pipeline;; esac',
      'case "$(false)" in "") echo "empty capture status=$?";; esac',
      'case "$(cat /spool/case-subject)" in',
      '*middle*) echo skipped;;',
      'start*end) RESULT=$(echo overwritten); echo long captured subject;;',
      '${MISSING:?skipped arm expanded}) echo skipped;; esac',
      'case "literal subject with more than sixty-three characters and a deliberately long body" in',
      'literal*body) echo long literal subject;; esac',
      'if false; then case "$(write /spool/skipped-case side-effect)" in *) echo skipped;; esac; fi',
      'test ! -e /spool/skipped-case && echo inactive capture skipped',
      '(echo first; echo second) 2>&1 |',
      'case `echo at | tr a-z A-Z` in',
      'AT)', 'read HEADER', 'echo "got $HEADER"',
      'sed s/second/changed/ | head -1', ';;',
      '*) echo skipped;;', 'esac >> /spool/case-output # redirected case stage',
      'cat /spool/case-output',
      'echo inner | case selected in', 'selected)', 'read SUBJECT',
      'echo "quoted line', ' esac', 'last line"',
      'case "$SUBJECT" in', 'inner) echo nested stage case;;', 'esac', ';;', 'esac',
      'echo finished cases', '',
    ].join('\r\n')],
    ['case-open.sh', 'case i286 in\n*)\necho no closure\n'],
    ['case-bad.sh', 'case i286 in\ni286|)\necho skipped\n;;\nesac\n'],
    ['case-tail.sh', 'case i286 in\ni286) echo skipped;; junk\nesac\n'],
    ['case-bad-capture.sh', 'case "$(echo missing" in *) echo skipped;; esac\n'],
    ['case-large-capture.sh', 'case "$(cat /spool/case-too-large)" in *) echo skipped;; esac\n'],
    ['case-unset.sh', 'set -u\ncase x in $MISSING) echo skipped;; esac\n', 'MISSING: parameter is unset'],
    ['case-pipe-open.sh', '(touch /spool/partial-case; echo first) | case x in\nx) cat;;\n'],
    ['case-too-long.sh', ['case x in', ...continuedPatterns, ...continuedPatterns,
      'x) echo skipped;; esac', ''].join('\n'), 'sh: continued line too long'],
  ];
  for (const [name, contents] of [...files, ['case-inline-nested.sh', nestedInline]]) {
    writeFileSync(input, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  for (const [name, contents] of [
    ['case-subject', 'start' + 'x'.repeat(503) + 'end\n'],
    ['case-too-large', 'x'.repeat(512)],
  ]) {
    writeFileSync(input, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const output = await command('sh /spool/cases.sh', '\r\nfinished cases\r\n');
    assert.match(output, /\r\nselected i286 machine\r\ncase-status=1\r\nempty subject\r\n/);
    assert.match(output, /\r\ninline ;; retained\r\ninline-status=1\r\n/);
    assert.match(output, /\r\nselected range\r\nclosing bracket\r\nseparator in set\r\nliteral opening bracket\r\n/);
    assert.match(output, /\r\nquoted space\r\nescaped delimiters\r\nquoted wildcards\r\nempty pattern\r\nescaped bracket member\r\n/);
    assert.match(output, /\r\nexpanded wildcard\r\nprotected wildcard\r\nexpanded spaces and separators\r\nunsplit subject\r\nnewline in subject\r\nunquoted empty subject\r\nexpanded default\r\nselected before expansion\r\nlong literal pattern\r\n/);
    assert.match(output, /\r\nlong alternatives\r\nfallback after long alternatives\r\n256 matching alternatives\r\n/);
    assert.match(output, /\r\nnested-case\r\nresumed outer arm\r\n/);
    const nested = await command('sh /spool/case-inline-nested.sh', '\r\nnested-inline-done\r\n');
    assert.match(nested, /\r\nvisited:bindir\r\nvisited:last\r\nnested-case\r\n/);
    assert.doesNotMatch(nested, /exec_prefix|unreachable|invalid/);
    assert.match(output, /\r\nnested close\r\nafter nested close\r\nimplicit last arm\r\nafter implicit arm\r\n/);
    assert.match(output, /\r\nsame-line\r\nsame-line-status=1\r\nmultiple arms\r\nnested inline\r\n/);
    assert.match(output, /\r\nclosed else\r\nclosed then\r\nopening parenthesis\r\nempty-case-status=0\r\n/);
    assert.match(output, /\r\ncaptured subject\r\ncaptured pipeline\r\nempty capture status=1\r\nlong captured subject\r\nlong literal subject\r\ninactive capture skipped\r\n/);
    assert.match(output, /\r\ngot first\r\nchanged\r\nquoted line\r\n esac\r\nlast line\r\nnested stage case\r\n/);
    assert.doesNotMatch(output, /\r\nskipped\r\n/);
    await command("sh -c 'case \"$1\" in (cf) echo inline command;; esac' sh cf", '\r\ninline command\r\n');
    await command("sh -c 'if false; then echo skipped; else echo inline else; fi'", '\r\ninline else\r\n');
    await command("sh -c 'case \"$(echo x)\" in (x) false;; esac'", prompt);
    await command('echo $?', '\r\n1\r\n');
    for (const [name, , message = 'invalid or incomplete if block'] of files.slice(1)) {
      await command('sh /spool/' + name, message);
      await command('echo $?', '\r\n2\r\n');
    }
    await command('test ! -e /spool/partial-case', prompt);
    await command('echo $?', '\r\n0\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: case selects arms, matches wildcard alternatives and bracket sets, and preserves status.');
  console.log('Passed: sh -c reads inline case and if blocks with their arguments and exit status.');
  console.log('Passed: multiline case stages preserve pipeline input, output redirection, nested cases, and quoted lines.');
}

async function checkWordSubstitution(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'word-input');
  const tick = '`';
  const literal = 'value "$HOME" ' + tick + 'hostname' + tick + ' | echo blocked > /tmp/word-surprise';
  const script = [
    'echo "arch=$(uname -m)"',
    'if test -z "$(false)"; then echo script-ok; fi',
    'echo "case ' + tick + 'hostname' + tick + '"',
    '',
  ].join('\r\n');
  const blockPrefix = tick + '\n';
  const paddedBlock = (limit, firstCommand, finalCommand) => {
    const comments = ('#' + 'a'.repeat(98) + '\n').repeat(9);
    const padding = limit - 1 - firstCommand.length - comments.length - finalCommand.length;
    const body = '\n' + firstCommand + comments + '#'.padEnd(padding - 1, 'b') + '\n' + finalCommand;
    assert.equal(Buffer.byteLength(body), limit);
    return 'CAPTURE=' + tick + body + tick + '\n';
  };
  const multiline = [
    'STATE=outer',
    'CAPTURE=' + tick + 'false ||',
    '  STATE=hidden',
    '  echo captured',
    tick + ' # end of capture',
    'echo "scope:$?:$CAPTURE:$STATE"',
    'CAPTURE=' + tick + 'echo another',
    'false' + tick,
    'echo "status:$?:$CAPTURE"',
    'if false; then',
    '  CAPTURE=' + tick + 'echo unreachable',
    '  echo also-unreachable' + tick,
    'fi',
    'echo "skipped:$CAPTURE"',
    'CAPTURE=' + tick + 'INNER=\\' + tick + 'echo child\\' + tick,
    'echo "$INNER"' + tick,
    'echo "nested:$?:$CAPTURE"',
    '',
  ].join('\r\n');
  const multilineGroups = [
    'CAPTURE=' + tick + '(',
    '  cd /usr',
    '  pwd)' + tick,
    'echo "group:$?:$CAPTURE"',
    'CAPTURE=' + tick + '(',
    '  echo private',
    '  false',
    ')' + tick,
    'echo "failed-group:$?:$CAPTURE"',
    'CAPTURE=' + tick + '(echo first)',
    '(echo second)' + tick,
    'echo "list:$?:$CAPTURE"',
    'echo "returned:$(pwd)"',
    '',
  ].join('\r\n');
  for (const [name, data] of [
    ['word-output', literal + '\r\n'],
    ['word-lines', 'line one\r\nline two\n\n'],
    ['word-long', 'x'.repeat(158)],
    ['word-nul', Buffer.from([65, 0, 66])],
    ['word-substitution.sh', script],
    ['backtick-lines.sh', multiline],
    ['backtick-groups.sh', multilineGroups],
    ['backtick-limit.sh', paddedBlock(1024, ':\n', 'echo body-fit\n') + 'echo "size:$?:$CAPTURE"\n'],
    ['backtick-excess.sh', paddedBlock(1025, 'echo unreachable > /tmp/oversize-capture\n', ':\n')],
    ['backtick-open.sh', 'CAPTURE=' + blockPrefix + 'echo unreachable\n'],
  ]) {
    writeFileSync(input, data);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('echo $(uname -m)', '\r\ni286\r\n');
      await command('echo "arch=$(uname -m)"', '\r\narch=i286\r\n');
      await command('echo "' + tick + 'hostname' + tick + '"', '\r\nat286\r\n');
      await command("echo \"$(echo 'alpha beta' | tr a-z A-Z)\" | tr A-Z a-z", '\r\nalpha beta\r\n');
      await command("echo pre$(echo 'alpha beta')post", '\r\nprealpha betapost\r\n');
      await command('test -z "$(false)"; echo empty-status=$?', '\r\nempty-status=0\r\n');
      await command('echo "group=$( (echo alpha | tr a-z A-Z) )"', '\r\ngroup=ALPHA\r\n');
      await command('ORIGINAL=kept; INNER=`(ORIGINAL=changed; echo "$ORIGINAL")`', prompt);
      await command('echo "$ORIGINAL:$INNER"', '\r\nkept:changed\r\n');
      await command('INNER=$( (LOCAL=$(hostname); echo "$LOCAL") )', prompt);
      await command('echo "$INNER:$LOCAL"', '\r\nat286:\r\n');
      await command('export PUBLIC=parent; PRIVATE=hidden', prompt);
      await command("INNER=$(sh -c 'cd /tmp; echo \"$PWD:$PUBLIC:$PRIVATE\" | cat; exit 7')", prompt);
      await command('echo "$?:$INNER:$PWD:$PUBLIC"', '\r\n7:/tmp:parent::/root:parent\r\n');
      await command("INNER=$(echo stream | sh -c 'cat | tr a-z A-Z'); echo \"$INNER\"", '\r\nSTREAM\r\n');
      await command("echo \"word $(/bin/sh -c 'echo $(echo result)')\"", '\r\nword result\r\n');
      await command('unset PUBLIC PRIVATE', prompt);
      await command("INNER=$(echo $(echo 'literal $HOME; echo blocked')); echo \"nested=[$INNER]\"",
        '\r\nnested=[literal $HOME; echo blocked]\r\n');
      await command('INNER=$(false $(echo unused)); echo nested-status=$?', '\r\nnested-status=1\r\n');
      await command('INNER=`(false)`; echo group-status=$?', '\r\ngroup-status=1\r\n');
      await command('INNER=$( (missing-command || echo recovered) ); echo "capture=$INNER"',
        '\r\ncapture=recovered\r\n');
      await command('INNER=$( (missing-command) 2>&1 ); echo "capture=$?:$INNER"',
        '\r\ncapture=127:sh: command not found\r\n');
      await command(`sh -c 'case \`(needle=" "; set | grep needle) 2>&1\` in *needle*) echo grouped-case;; esac'`,
        '\r\ngrouped-case\r\n');
      await command('INNER=`(test -t 1 || echo pipe)`; echo "stdout=$INNER"', '\r\nstdout=pipe\r\n');
      await command('INNER=`(test -t 2 && echo tty)`; echo "stderr=$INNER"', '\r\nstderr=tty\r\n');
      await command('INNER=`(test -t 2 || echo pipe) 2>&1`; echo "merged=$INNER"', '\r\nmerged=pipe\r\n');
      await command('INNER=`(dmesg)`', 'invalid command substitution');
      await command('echo "$INNER:$?"', '\r\npipe:2\r\n');
      await command('INNER=`(dmesg | head -n 1)`; echo "$INNER"', '\r\n286BSD ');
      await command('echo "$(cat /spool/word-output)"', '\r\n' + literal + '\r\n');
      await command('echo $(cat /spool/word-output)', '\r\n' + literal + '\r\n');
      await command('INNER=$(cat /spool/word-lines)', prompt);
      await command('echo "$?:[$INNER]"', '\r\n0:[line one\r\nline two]\r\n');
      await command('INNER=`cat /spool/word-lines | grep -v missing`', prompt);
      await command('echo "$?:[$INNER]"', '\r\n0:[line one\r\nline two]\r\n');
      await command('test ! -e /tmp/word-surprise; echo literal-status=$?', '\r\nliteral-status=0\r\n');
      await command('write /tmp/word-literal $(hostname)', prompt);
      await command('cat /tmp/word-literal', '\r\n$(hostname)\r\n');
      await command("echo 'literal $(hostname)'", '\r\nliteral $(hostname)\r\n');
      await command('echo \\$(hostname)', '\r\n$(hostname)\r\n');
      const output = await command('sh /spool/word-substitution.sh', '\r\ncase at286\r\n');
      assert.match(output, /\r\narch=i286\r\nscript-ok\r\n/);
      const captured = await command('sh /spool/backtick-lines.sh', '\r\nnested:0:child\r\n');
      for (const line of ['scope:0:captured:outer', 'status:1:another', 'skipped:another']) {
        assert.ok(captured.includes('\r\n' + line + '\r\n'), captured);
      }
      assert.doesNotMatch(captured, /unreachable|invalid/);
      const groups = await command('sh /spool/backtick-groups.sh', '\r\nreturned:/root\r\n');
      assert.match(groups, /\r\ngroup:0:\/usr\r\nfailed-group:1:private\r\nlist:0:first\r\nsecond\r\n/);
      await command('sh /spool/backtick-limit.sh', '\r\nsize:0:body-fit\r\n');
      await command('sh /spool/backtick-excess.sh', 'sh: continued line too long');
      await command('echo $?', '\r\n2\r\n');
      await command('sh /spool/backtick-open.sh', 'sh: unclosed quote');
      await command('echo $?', '\r\n2\r\n');
      await command('test ! -e /tmp/oversize-capture; echo $?', '\r\n0\r\n');
      for (const bad of ['echo $(hostname) $(hostname)', 'echo "long:$(cat /spool/word-long)"',
        'echo "$(cat /spool/word-nul)"', 'INNER=$(cat /spool/word-nul)',
        'INNER=$(echo $(echo $(echo too deep)))',
        'INNER=$(echo $(echo first) $(echo second))']) {
        await command(bad, 'invalid command substitution');
        await command('echo $?', '\r\n2\r\n');
      }
      await command('tty', '\r\n/dev/ttyv0\r\n');
      await command('tty -s < /etc/services', prompt);
      await command('echo $?', '\r\n1\r\n');
      await command('echo -n still here', '\r\nstill here' + prompt);
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: shell substitutions preserve embedded newlines, private state, and bounded output.');
}

async function checkScriptComments(serial) {
  const clean = readFileSync(disk);
  const script = join(scratch, 'comments.sh');
  const rejected = join(scratch, 'assignment-rejected.sh');
  writeFileSync(script, [
    'DUALCASE=1; export DUALCASE # comment; echo skipped',
    'echo "exported=$DUALCASE" # literal quote here: "',
    'PADDED="  a b  "',
    'SINGLE=$PADDED',
    'DOUBLE=$PADDED FOLLOW=$PADDED',
    'echo "single=[$SINGLE] double=[$DOUBLE] follow=[$FOLLOW]"',
    'echo \'# quoted\' a#b \\#',
    'echo "${UNSET:-a # default}" # after expansion',
    'if true', 'then echo then-body # <<missing', 'else echo skipped', 'fi # end',
    'if false', 'then echo skipped', 'else case x in # case header',
    'x) echo else-case ;; # close arm', 'esac', 'fi',
    'if true; then echo same-line; echo second-command; fi',
    'if false; then echo skipped; elif true; then echo same-line-elif; fi',
    'if false; then echo skipped; else echo same-line-else; fi; echo after-fi',
    'if true; then if true; then echo nested-inline; fi; fi',
    '{ BRACED=kept; echo "literal }; ${UNSET:-default; value}"; }',
    'echo "braced=$BRACED"',
    'if { echo checking; false; }; then echo skipped; else echo brace-if; fi',
    'if { (echo grouped-left); true; } && true && (echo grouped-right; exit) 2>/dev/null',
    'then echo grouped-then; else echo skipped; fi',
    'if true && (false; exit); then echo skipped; else echo grouped-status; fi',
    '{ { echo inner; }; false; } || echo brace-alternative',
    '{ echo in-pipe | grep in-pipe; true; } && echo brace-conjunction',
    'echo continued-\\', 'command', 'echo "quoted\\', 'value"',
    'echo "double', 'quoted" # trailing comment',
    "echo 'single", "# quoted'", 'VALUE="one', 'two"; echo "$VALUE"',
    "FIRST=begin; SECOND=\"$FIRST next\"; LARGE='" + 'a'.repeat(110),
    'b'.repeat(135) + "'; THIRD=\"$SECOND after\"",
    'echo "large=${#LARGE} third=$THIRD"',
    'SPACES="  one two  "; COPY1=$SPACES; COPY2="$SPACES"; LARGE="' + 'a'.repeat(60),
    'b'.repeat(100) + '"', 'echo "unquoted=[$COPY1] quoted=[$COPY2]"',
    'if true; then', "LARGE='" + 'x'.repeat(115),
    'y'.repeat(115) + "'; LAST=yes", 'fi', 'echo "large=${#LARGE} last=$LAST"',
    'if false; then', 'echo "skipped ' + 'a'.repeat(112),
    'b'.repeat(112) + '"', 'fi', 'echo waited for quote',
    'VALUE="$(echo "before\'after")" # after substitution',
    'echo "value=$VALUE"',
    'echo keep # ignore \\', 'echo following',
    'case amd64 in', 'i486)', 'echo skipped ;;',
    'a'.repeat(130) + ' | \\', 'b'.repeat(125) + ' | \\', 'amd64)',
    'echo folded-case ;;', '*) echo skipped ;;', 'esac',
    "cat <<'EOF' # here-document delimiter", '# literal document', 'EOF',
    'echo before-write; write /root/comment.c #include <stdio.h>',
    'true && # comment after the operator', 'echo and-continued',
    'false ||', 'echo or-continued',
    'echo pending |',
    "sed 's/placeholder/unchanged/; s/absent/missing/; s/unmatched/ignored/' |",
    "sed 's/placeholder/unchanged/; s/absent/missing/; s/unmatched/ignored/' |",
    "sed 's/pending/long pipeline/'",
    'echo "' + 'x'.repeat(100), 'y'.repeat(80) + '"',
    'echo oversized-status=$?',
    'false &&', 'echo skipped', 'true ||', 'echo skipped',
    'if true &&', 'true; then echo continued-if; fi',
    'cat /root/comment.c', '',
  ].join('\r\n'));
  writeFileSync(rejected, ["FIRST=changed; LARGE='" + 'x'.repeat(115),
    'y'.repeat(115) + "'; echo skipped", ''].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'comments.sh', script]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'assignment-rejected.sh', rejected]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /spool/comments.sh', '\r\n#include <stdio.h>\r\n');
      for (const line of ['exported=1', '# quoted a#b #', 'a # default', 'then-body',
        'single=[  a b  ] double=[  a b  ] follow=[  a b  ]',
        'else-case', 'continued-command', 'quotedvalue', 'keep', 'following',
        'and-continued', 'or-continued', 'continued-if',
        'long pipeline', 'sh: command exceeds 159 bytes', 'oversized-status=2',
        'same-line', 'second-command', 'same-line-elif', 'same-line-else', 'after-fi', 'nested-inline',
        'literal }; default; value', 'braced=kept', 'checking', 'brace-if', 'inner',
        'grouped-left', 'grouped-right', 'grouped-then', 'grouped-status',
        'brace-alternative', 'in-pipe', 'brace-conjunction',
        'double\r\nquoted', 'single\r\n# quoted', 'one\r\ntwo', "value=before'after",
        'large=246 third=begin next after', 'large=231 last=yes',
        'unquoted=[  one two  ] quoted=[  one two  ]',
        'waited for quote', 'folded-case', '# literal document', 'before-write']) {
        assert.ok(output.includes('\r\n' + line + '\r\n'), output);
      }
      assert.doesNotMatch(output, /skipped|invalid|expected NAME/);
      await command('echo $?', '\r\n0\r\n');
      const invalid = await command('sh -x /spool/assignment-rejected.sh', 'expected NAME or NAME=value');
      assert.doesNotMatch(invalid, /^\+ FIRST=changed/m);
      await command('echo $?', '\r\n2\r\n');
      for (const bad of ['{ echo missing;', '{ { true; } junk; }', '{ true && ; }', '}']) {
        const result = await command('echo skipped; ' + bad, 'invalid shell group');
        assert.doesNotMatch(result, /\r\nskipped\r\n/);
        await command('echo $?', '\r\n2\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: scripts preserve quoted newlines and hashes, literal source and here-documents, and run inline conditional lists.');
}

async function checkSubshellGroups(serial) {
  const clean = readFileSync(disk);
  const files = [
    ['scope.sh', [
      'BASE=parent', 'set one two', 'cd /spool',
      '(BASE=child; cd /tmp; pwd; echo in=$BASE; set inner; echo inner-args=$#:$1; exit 23; echo skipped)',
      'echo subshell-status=$?', 'echo outer=$BASE:$#:$1', 'pwd',
      '((echo nested-subshell))', '({ echo brace-in-subshell; }; echo after-brace)',
      '{ (echo subshell-in-brace); echo after-subshell; }',
      '(X=$(echo value); echo captured=$X)',
      'if (false); then echo skipped; else echo checked-subshell; fi',
      '(echo one | grep one; echo two)', '',
    ].join('\n')],
    ['scope-frames.sh', [
      ...Array.from({ length: 6 }, (_, index) => `P${index}=${'a'.repeat(112)}`),
      '(R=' + 'b'.repeat(106) + '; ((((echo bad))); echo pressure=$?); echo mid=$?)',
      'echo caller=$?', '(echo reusable)', 'echo preserved=${R:-yes}', '',
    ].join('\n')],
    ['scope-pipe.sh', [
      'PIPEVAR=outside',
      'if (echo group; echo other) | grep group >/dev/null; then echo group-condition; fi',
      '(PIPEVAR=inside; echo "$PIPEVAR"; exit 9)|sed s/inside/grouped/|grep grouped',
      'echo pipe-status=$?:$PIPEVAR',
      '{ echo brace-pipe; echo other; } | grep brace-pipe',
      '(cat /spool/scope-data; echo z)|wc -c',
      'echo spill-status=$?',
      '(echo preserved; echo blocked|cat) | grep preserved', '',
    ].join('\n')],
    ['scope-lines.sh', [
      'BASE=outside',
      '(BASE=hidden # inside the subshell',
      ' echo "quoted', 'newline"',
      ') && {',
      ' echo outer=$BASE',
      ' { echo nested-lines', ' }',
      ' false ||', '   echo continued-lines',
      '}',
      'echo group-status=$?', '',
    ].join('\n')],
    ['scope-redirected-stream.sh', [
      'exec 5>/spool/group-output', 'OUTSIDE=parent', '{', "cat <<'END'",
      'literal here-document', '} >&5', '$OUTSIDE', 'END',
      ...Array.from({ length: 12 }, () => '# { physical lines cross the capture buffer }'.repeat(3)),
      'case selected in selected) echo case-output ;; esac',
      'OUTSIDE=body', 'false', '} >&5', 'echo "outside:$OUTSIDE:$?"',
      'cat /spool/group-output', 'exec 5>&-',
      'if false; then', '{', 'echo unreachable', '} >&7', 'fi',
      'echo streamed-group-done', '',
    ].join('\n')],
    ['scope-data', 'x'.repeat(1536)],
  ];
  try {
    for (const [name, contents] of files) {
      const script = join(scratch, name);
      writeFileSync(script, contents);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, script]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /spool/scope.sh', '\r\ntwo\r\n');
      for (const line of ['/tmp', 'in=child', 'inner-args=1:inner', 'subshell-status=23',
        'outer=parent:2:one', '/spool', 'nested-subshell', 'brace-in-subshell', 'after-brace',
        'subshell-in-brace', 'after-subshell', 'captured=value', 'checked-subshell', 'one']) {
        assert.ok(output.includes('\r\n' + line + '\r\n'), output);
      }
      assert.doesNotMatch(output, /skipped|invalid|no space/);
      const pressure = await command('sh /spool/scope-frames.sh', '\r\npreserved=yes\r\n');
      assert.match(pressure, /no room for shell state\r\npressure=1\r\nmid=0\r\ncaller=0\r\nreusable\r\n/);
      assert.doesNotMatch(pressure, /\r\nbad\r\n/);
      const piped = await command('sh /spool/scope-pipe.sh', '\r\npreserved\r\n');
      for (const line of ['group-condition', 'grouped', 'pipe-status=0:outside', 'brace-pipe', '1538',
        'spill-status=0', 'sh: use simple commands in the first pipeline group']) {
        assert.ok(piped.includes('\r\n' + line + '\r\n'), piped);
      }
      assert.doesNotMatch(piped, /\r\n(?:other|blocked)\r\n/);
      const streamed = await command('sh /spool/scope-redirected-stream.sh', '\r\nstreamed-group-done\r\n');
      assert.match(streamed, /\r\noutside:body:1\r\nliteral here-document\r\n} >&5\r\n\$OUTSIDE\r\ncase-output\r\n/);
      assert.doesNotMatch(streamed, /unreachable|bad file descriptor|sh: invalid/);
      const continued = await command('sh /spool/scope-lines.sh', '\r\ngroup-status=0\r\n');
      assert.match(continued, /\r\nquoted\r\nnewline\r\nouter=outside\r\nnested-lines\r\ncontinued-lines\r\n/);
      assert.doesNotMatch(continued, /invalid|exceeds|unfinished/);
      for (const bad of ['(', '(true; }', '({ echo missing; )', '(echo skipped &&)', ')']) {
        const invalid = await command('echo skipped; ' + bad, 'invalid shell group');
        assert.doesNotMatch(invalid, /\r\nskipped\r\n/);
        await command('echo $?', '\r\n2\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: parenthesized groups restore shell state and release script frames after failure.');
}

async function checkForFields(serial) {
  const clean = readFileSync(disk);
  try {
    const script = join(scratch, 'for-fields.sh');
    writeFileSync(script, [
      'IFS=:', "WORDS=':/a b::/bin:'",
      'for word in $WORDS; do', 'echo "part=[$word]"', 'done',
      'for word in "$WORDS" literal:colon; do', 'echo "literal=[$word]"', 'done',
      "IFS=' :'", "WORDS='  a : :  b  '",
      'for word in $WORDS; do', 'echo "mixed=[$word]"', 'done',
      'IFS=', "WORDS='one two'",
      'for word in $WORDS; do', 'echo "whole=[$word]"', 'done', 'unset IFS',
      'for word in $WORDS; do', 'echo "default=[$word]"', 'done',
      'IFS=:', 'for word in ${VALUE:=x:y}; do', 'echo "saved=[$word]"', 'done',
      'echo "assigned=[$VALUE]"', '',
    ].join('\n'));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'for-fields.sh', script]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /spool/for-fields.sh', '\r\nassigned=[x:y]\r\n');
      const lines = ['part=[]', 'part=[/a b]', 'part=[]', 'part=[/bin]',
        'literal=[:/a b::/bin:]', 'literal=[literal:colon]', 'mixed=[a]', 'mixed=[]', 'mixed=[b]',
        'whole=[one two]', 'default=[one]', 'default=[two]', 'saved=[x]', 'saved=[y]', 'assigned=[x:y]'];
      assert.ok(output.includes('\r\n' + lines.join('\r\n') + '\r\n'), output);
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: for lists split unquoted variables using IFS and preserve quoted values.');
}

async function checkNestedControlBlocks(serial) {
  const clean = readFileSync(disk);
  try {
    const body = join(scratch, 'nested-control.sh');
    const sourced = join(scratch, 'nested-control-dot.sh');
    const brace = join(scratch, 'brace-groups.sh');
    writeFileSync(body, [
      'if true; then', 'if :; then', 'for ITEM in first second; do',
      'if test -n "$ITEM"; then', 'if test "$ITEM" = first; then', 'if true; then',
      'if test "${#ITEM}" -eq 5; then', 'if test "$ITEM" != second; then',
      '. /spool/nested-control-dot.sh', 'continue', 'fi', 'fi', 'fi', 'fi',
      'echo handled=$ITEM', 'fi', 'done', 'fi', 'fi', 'echo final=$FROM_DOT', '',
    ].join('\n'));
    writeFileSync(sourced, 'FROM_DOT=$ITEM\necho sourced=$FROM_DOT\n');
    writeFileSync(brace, [
      'STATE=initial', 'true || {', "  echo 'unreachable",
      ...Array.from({ length: 8 }, () => 'unreachable '.repeat(6)),
      "  still-unreachable' |", '  cat > /tmp/skipped-brace',
      '  if true; then', '    echo unreachable', '  fi', '}',
      'echo "skip-or:$?:$STATE"',
      'false && {', '  echo unreachable', '}', 'echo "skip-and:$?"',
      'false || {', '  STATE=changed', '  if true; then',
      '    echo selected-brace', '  fi', '}; echo "run-or:$?:$STATE"',
      'true && {', '  false', '}', 'echo "run-and:$?"',
      'case yes in', '  yes)', '    false || {', '      echo case-brace',
      '    } ;;', 'esac',
      'set -e', 'false && {', '  echo unreachable', '}',
      'if false; then', '  if true; then', '    echo unreachable',
      '  fi || echo unreachable', 'fi', 'echo brace-done', '',
    ].join('\n'));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'nested-control.sh', body]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'nested-control-dot.sh', sourced]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'brace-groups.sh', brace]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /spool/nested-control.sh', prompt);
      assert.match(output, /\r\nsourced=first\r\nhandled=second\r\nfinal=first\r\n/);
      await command('echo $?', '\r\n0\r\n');
      const groups = await command('sh /spool/brace-groups.sh', '\r\nbrace-done\r\n');
      for (const line of ['skip-or:0:initial', 'skip-and:1', 'selected-brace',
        'run-or:0:changed', 'run-and:1', 'case-brace']) {
        assert.ok(groups.includes('\r\n' + line + '\r\n'), groups);
      }
      assert.doesNotMatch(groups, /unreachable|invalid/);
      await command('test ! -e /tmp/skipped-brace; echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: eight nested control blocks survive sourcing and continue to the next loop item.');
}

async function checkForScripts(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'for-input');
  const prefix = '#!/bin/sh\r\nWORDS="first two"\r\n';
  const header = 'for item in "$WORDS" "" last; do\r';
  const chunkBytes = 128;
  const padding = chunkBytes - prefix.length - header.length;
  const comments = '#' + 'x'.repeat(padding - 3) + '\r\n';
  assert.equal(prefix.length + comments.length + header.length, chunkBytes);
  const longWord = 'p'.repeat(85);
  const script = prefix + comments + header + '\n' + [
    'head -n 1 /etc/passwd > /dev/null',
    ...Array.from({ length: 13 }, () => '# cross more disk blocks '.repeat(4)),
    'echo "item=[$item] line=$LINENO"',
    'case "$item" in', 'last) false;;', '*) true;;', 'esac',
    'done', 'echo "loop-status=$?"',
    'for unused in', 'do', 'echo skipped', 'done', 'echo "empty-status=$?"',
    'if false; then', 'for hidden in no; do', 'echo skipped', 'done', 'fi',
    'for step in first second third; do',
    'if test "$step" = first; then', 'continue', 'else', 'echo "$step"', 'fi',
    'case "$step" in', 'second)', 'break', 'echo skipped', ';;',
    '*) echo skipped;;', 'esac', 'echo skipped', 'done', 'echo "break-status=$?"',
    'for step in only; do', 'false', 'continue', 'echo skipped', 'done', 'echo "continue-status=$?"',
    'VALUE=start', 'while test "$VALUE" != end; do', 'echo "while=$VALUE"',
    ...Array.from({ length: 5 }, () => '# cross more disk blocks '.repeat(4)),
    'if test "$VALUE" = start; then', 'VALUE=next', 'continue', 'fi',
    'VALUE=end', 'false', 'done', 'echo "while-status=$?"',
    'until test "$VALUE" = done', 'do', 'echo "until=$VALUE"',
    'VALUE=done', 'done', 'echo "until-status=$?"',
    'while false; do', 'echo skipped', 'done', 'echo "while-empty=$?"',
    'if false; then', 'until false; do', 'echo skipped', 'done', 'fi',
    'while true; do', 'if true; then', 'break', 'fi',
    'echo skipped', 'done', 'echo "while-break=$?"',
    'set -- "" "two words" last', 'for argument', 'do',
    'echo "argument=[$argument]"', 'set -- changed', 'done',
    'set --', 'for unused; do', 'echo skipped', 'done',
    `for item in ${longWord} word-two-last; do`,
    '. /spool/loop-child.sh', 'echo "long-list=$item"', 'done',
    'STATE=keep', `while test "$STATE" = keep && test "${'x'.repeat(36)}"; do`,
    'echo long-test', 'STATE=done', 'done',
    'for tail in lastword', 'do', 'echo "tail=$tail"', 'done', '',
  ].join('\r\n');
  const inline = '#' + 'x'.repeat(chunkBytes - 10) + '\r\n' + [
    'for step in one two; do if test "$step" = one; then',
    'echo "inline if=$step"', 'else', 'echo "inline else=$step"',
    'fi; done; echo inline-complete',
    'for item in x y', 'do echo "inline do=$item"', 'done',
    'for item in a b; do echo "inline single=$item; done"; done',
    'for item in a b; \\', 'do echo "inline joined=$item" # ; done', 'done',
    'for empty in; do echo skipped; done',
    'if false; then', 'for hidden in no; do if true; then',
    'echo skipped', 'fi; done', 'fi',
    'VALUE=first', 'while test "$VALUE" != end; do echo "inline while=$VALUE"',
    'case "$VALUE" in', 'first) VALUE=second;;', '*) VALUE=end;;', 'esac',
    'done; echo inline-while-complete',
    'until test "$VALUE" = done', 'do echo "inline until=$VALUE"',
    'VALUE=done', 'done; echo inline-until-complete',
    'while false; do if true; then', 'echo skipped', 'fi; done', '',
  ].join('\r\n');
  const multilineEval = [
    "TEXT='if true; then",
    ...Array.from({ length: 8 }, () => '# ' + 'cross a CF sector '.repeat(4)),
    'echo "evaluated=$step:$1"', "fi'",
    'set -- positional', 'for step in first second; do',
    'eval "$TEXT" || exit 17', 'done', 'echo eval-complete', '',
  ].join('\r\n');
  const nested = [
    `for outer in ${longWord} last; do`,
    'if false; then', 'for never in skipped; do', 'echo skipped', 'done', 'fi',
    'n=0', 'while test "$n" -lt 3; do', 'n=$((n+1))',
    'if test "$n" = 1; then', 'continue', 'fi',
    'for inner in left right; do', '. /spool/loop-child.sh',
    'echo "active=$outer:$n:$inner"', 'done', 'break', 'echo skipped', 'done',
    'done',
    'for outer in first second third; do', 'for inner in one two; do',
    'case "$outer" in', 'first)', 'echo "numbered=$outer:$inner"', 'continue 2', ';;',
    'second)', 'echo "numbered=$outer:$inner"', 'break 2', ';;', 'esac',
    'echo skipped', 'done', 'echo skipped', 'done',
    'for outer in first second; do', 'while true; do',
    'echo "outermost=$outer"', 'break 17', 'done', 'echo skipped', 'done',
    'echo nested-complete', '',
  ].join('\r\n');
  const names = Array.from({ length: 36 }, (_, index) => 'option' + String(index).padStart(2, '0'));
  const longList = [
    'COUNT=0', 'for NAME in ' + names.slice(0, 12).join(' ') + ' \\',
    '  ' + names.slice(12, 24).join(' ') + ' \\',
    '  ' + names.slice(24).join(' ') + '; do',
    '  COUNT=$((COUNT+1))', 'done', 'echo "long-list:$COUNT:$NAME"', '',
  ].join('\r\n');
  const overlong = [
    'for NAME in ' + 'x'.repeat(100) + ' \\',
    ...Array.from({ length: 4 }, () => '  ' + 'x'.repeat(110) + ' \\'),
    '  final', 'do echo skipped; done', '',
  ].join('\r\n');
  const files = [
    ['iterate.sh', script],
    ['inline-loop.sh', inline],
    ['for-eval.sh', multilineEval],
    ['for-nested.sh', nested],
    ['for-long-list.sh', longList],
    ['for-long-over.sh', overlong],
    ['for-bad.sh', 'for x in one\necho skipped\ndone\n'],
    ['for-skipped-bad.sh', 'if false; then\nfor 9bad in one; do\necho skipped\ndone\nfi\n'],
    ['for-break.sh', 'if true; then\nbreak\necho skipped\nfi\n'],
    ['for-break-bad.sh', 'for x in one; do\nbreak 2 3\necho skipped\ndone\n'],
    ['for-continue-bad.sh', 'for x in one; do\ncontinue 0\necho skipped\ndone\n'],
    ['while-bad.sh', 'while true\necho skipped\ndone\n'],
    ['overfull-for.sh', `VALUES="${Array(6).fill('x'.repeat(90)).join('\n')}"\nfor item in $VALUES; do\necho skipped\ndone\n`],
  ];
  for (const [name, contents] of files) {
    writeFileSync(input, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  const loops = [
    ['busy-loop.sh', 'echo loop-ready\nfor step in first second; do\nwhile true; do\ntrue\ndone\ndone\n'],
    ['sleep-loop.sh', 'echo loop-ready\nwhile sleep 15; do\necho skipped\ndone\n'],
    ['linear.sh', "trap 'write /spool/interrupt-cleanup cleanup-ran' EXIT\n" +
      'echo loop-ready\n' + 'true\n'.repeat(8000)],
  ];
  writeFileSync(input, 'true\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'loop-child.sh', input]);
  for (const [name, contents] of loops) {
    writeFileSync(input, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    const output = await command('/spool/iterate.sh', '\r\ntail=lastword\r\n');
    assert.match(output, /\r\nitem=\[first two\] line=19\r\nitem=\[\] line=19\r\nitem=\[last\] line=19\r\nloop-status=1\r\nempty-status=0\r\n/);
    assert.match(output, /\r\nsecond\r\nbreak-status=0\r\ncontinue-status=0\r\n/);
    assert.match(output, /\r\nwhile=start\r\nwhile=next\r\nwhile-status=1\r\nuntil=end\r\nuntil-status=0\r\nwhile-empty=0\r\nwhile-break=0\r\n/);
    assert.match(output, /\r\nargument=\[\]\r\nargument=\[two words\]\r\nargument=\[last\]\r\n/);
    assert.ok(output.includes('\r\nlong-list=' + longWord + '\r\nlong-list=word-two-last\r\nlong-test\r\n'), output);
    assert.doesNotMatch(output, /\r\n(?:first|third)\r\n/);
    assert.doesNotMatch(output, /\r\nskipped\r\n/);
    const inlineOutput = await command('sh /spool/inline-loop.sh', '\r\ninline-until-complete\r\n');
    assert.match(inlineOutput, /\r\ninline if=one\r\ninline else=two\r\ninline-complete\r\ninline do=x\r\ninline do=y\r\n/);
    assert.match(inlineOutput, /\r\ninline single=a; done\r\ninline single=b; done\r\ninline joined=a\r\ninline joined=b\r\n/);
    assert.match(inlineOutput, /\r\ninline while=first\r\ninline while=second\r\ninline-while-complete\r\ninline until=end\r\n/);
    assert.doesNotMatch(inlineOutput, /\r\nskipped\r\n|invalid or incomplete/);
    const evaluated = await command('sh /spool/for-eval.sh', '\r\neval-complete\r\n');
    assert.match(evaluated, /\r\nevaluated=first:positional\r\nevaluated=second:positional\r\n/);
    const nestedOutput = await command('sh /spool/for-nested.sh', '\r\nnested-complete\r\n');
    const expectedNested = [longWord, 'last'].flatMap(word =>
      ['left', 'right'].map(inner => 'active=' + word + ':2:' + inner));
    assert.ok(nestedOutput.includes('\r\n' + expectedNested.join('\r\n') + '\r\n'), nestedOutput);
    assert.match(nestedOutput, /\r\nnumbered=first:one\r\nnumbered=second:one\r\noutermost=first\r\nnested-complete\r\n/);
    assert.doesNotMatch(nestedOutput, /\r\nskipped\r\n|invalid or incomplete/);
    await command('sh /spool/for-long-list.sh', '\r\nlong-list:36:option35\r\n');
    for (const [name] of files.slice(5)) {
      const failure = await command('sh /spool/' + name, 'invalid or incomplete if block');
      assert.doesNotMatch(failure, /\r\nskipped\r\n/);
      await command('echo $?', '\r\n2\r\n');
    }
    for (const [name] of loops) {
      await command('sh /spool/' + name, '\r\nloop-ready\r\n', false);
      await pause(125);
      guest.stdin.write('\x03');
      await expect(prompt);
      await command('echo $?', '\r\n130\r\n');
    }
    await command('cat /spool/interrupt-cleanup', '\r\ncleanup-ran\r\n');
    guest.stdin.write('sh /spool/iterate.sh\recho kept-typeahead\r');
    await expect('\r\ntail=lastword\r\nat286% echo kept-typeahead\r\nkept-typeahead\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: disk for loops rewind across CF blocks, preserve quoted words and status, and skip empty or inactive bodies.');
  console.log('Passed: nested for and while loops restore outer words, sourcing, and loop control.');
  console.log('Passed: break and continue skip one or several loop tails across nested shell blocks.');
  console.log('Passed: while and until re-evaluate conditions, rewind across disk blocks, and keep the last body status.');
  console.log('Passed: inline do bodies replay from disk, and commands after done run once.');
  console.log('Passed: Ctrl-C interrupts straight-line scripts and busy or sleeping shell loops, and a finished loop preserves typeahead.');
}

async function checkWideAssembler(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'wide.s');
  const expected = join(scratch, 'wide.bin');
  const data = Array.from({ length: 16 }, (_, index) => [
    'pad' + index + ':', 'db ' + index + ', 255, 0, 127',
    'dw 0xabcd, 0xff00, 7, 3, 0, 83, 100',
  ]).flat();
  const text = ['entry:', 'call farcode', 'ret', ...data, 'farcode:', 'mov ax, 73', 'ret', ''].join('\n');
  assert.ok(text.length > 511 && text.length <= 3071);
  writeFileSync(source, text);
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const payload = readFileSync(expected);
  assert.ok(payload.length > 96);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'wide.s', source]);
  writeFileSync(source, ['jz farcode', ...data, 'farcode:', 'ret', ''].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-branch.s', source]);
  writeFileSync(source, [
    'mov bx, 0x12f0', 'sub bx, 0x1200', 'mov ax, bx', 'mov cx, 3', 'mov dx, 2',
    'again:', 'add ax, dx', 'loop again', 'xor bx, bx', 'mov bl, 7', 'add ax, bx',
    'cmp ax, 253', 'jnz failed', 'ret', 'failed:', 'mov ax, 1', 'ret', 'int 0x80', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const registers = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'registers.s', source]);
  writeFileSync(source, 'mov ax, bl\nret\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-register.s', source]);
  writeFileSync(source, [
    'push bp', 'mov bp, sp', 'push bx', 'mov ax, 37', 'mov [bp - 2], ax',
    'add al, [bp - 2]', 'xor ax, [bp - 2]', 'pop bx', 'pop bp', 'ret',
    'mov bx, [0x1234]', 'mov [0x1234], ax', 'mov al, [0x1234]',
    'mov [bx + si], ax', 'mov [di + bx - 128], bl', 'cmp [bp + si + 127], ah',
    'mov dl, [bp + di - 129]', 'mov ax, [bp]', 'sub ax, [bx + 128]',
    'mov [si], ch', 'mov [di], dh', 'mov [bx], bh', 'mov ax, [bx + 0]', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const memory = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'addressing.s', source]);
  for (const [index, line] of ['mov [bp + bx], ax', 'mov ax, [bx + 3', 'mov [si], [di]'].entries()) {
    writeFileSync(source, line + '\nret\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-address-' + index + '.s', source]);
  }
  writeFileSync(source, [
    'mov ax, 7', 'mov bl, 6', 'mul bl', 'xor dx, dx', 'mov bx, 7', 'div bx',
    'neg ax', 'imul bl', 'mov cl, 6', 'idiv cl', 'not al', 'mov ah, 0',
    'push bp', 'mov bp, sp', 'push bx', 'mul word [bp - 2]', 'pop bx', 'pop bp', 'ret',
    'not byte [bx + si]', 'neg word [bp]', 'imul byte [di - 129]',
    'div word [bx + 127]', 'idiv word [0x1234]', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const unary = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'unary.s', source]);
  for (const [index, line] of ['not cs', 'div [bx]', 'neg word [bp + bx]', 'imul ax, bx'].entries()) {
    writeFileSync(source, line + '\nret\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-unary-' + index + '.s', source]);
  }
  const origin = shellBinary(readFileSync(shell)).values.get('worker_text');
  assert.ok(origin > 255);
  writeFileSync(source, [
    'push bp', 'mov bp, sp', 'push bx', 'lea si, [bp - 2]', 'mov ax, 42',
    'mov [si], ax', 'test ax, 0xff00', 'jne failed', 'test  word [si], 2', 'je failed',
    'mov bl, 0xff', 'test byte [si], 128', 'jne failed', 'test [si], bl', 'je failed',
    'test bl, [si]', 'je failed', 'test bl, 128', 'je failed', 'test al, 128', 'jne failed',
    'pop bx', 'pop bp', 'ret', 'failed:', 'pop bx', 'pop bp', 'mov ax, 1', 'ret',
    'lea ax, [0xabcd]', 'lea dx, [di + bx - 129]', 'test bl, cl', 'test si, 0x80ff',
    'test word [0xabcd], 0x8000', 'test byte [bx + 127], 0xff', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const operands = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'operands.s', source]);
  for (const [index, line] of ['lea al, [si]', 'lea ax, bx', 'test ds, ax', 'test [si], 1', 'test byte [si], 256'].entries()) {
    writeFileSync(source, line + '\nret\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-op-' + index + '.s', source]);
  }
  writeFileSync(source, [
    'cpu 286', 'org ' + origin, 'mov si, input', 'mov di, output', 'mov cx, 3',
    'cld', 'ds rep movsb', 'mov al, 33', 'mov di, output', 'mov cx, 3',
    'repne es scasb', 'jne failed', 'mov ax, [output]', 'cmp ax, 0x6261', 'jne failed',
    'mov ax, 42', 'aam', 'cmp ax, 0x0402', 'jne failed', 'aad', 'cmp ax, strict word 42', 'jne failed',
    'aam 16', 'cmp ax, 0x020a', 'jne failed', 'aad 16', 'ret', 'failed:', 'mov ax, 1', 'ret',
    'input:', 'db "ab!"', 'output:', 'db 0, 0, 0',
    'std', 'repe cmpsw', 'repz cmpsb', 'repnz scasw', 'rep movsw', 'rep stosb',
    'rep stosw', 'rep lodsb', 'rep lodsw', 'rep insb', 'rep insw', 'rep outsb', 'rep outsw',
    'es lodsb', 'cs rep movsb', 'ss movsw', 'aam 255', 'aad 0',
    'cbw', 'cwd', 'wait', 'pushf', 'popf', 'sahf', 'lahf', 'pusha', 'popa',
    'iret', 'clc', 'stc', 'cmc', 'hlt', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const stringOps = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'string-ops.s', source]);
  const badStringOps = ['rep nop', 'repne movsb', 'repz lodsb ax', 'repne',
    'cs cs movsw', 'ds repne movsb', 'ss nop', 'aam 256', 'aad 16, 10'];
  for (const [index, line] of badStringOps.entries()) {
    writeFileSync(source, line + '\nret\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-string-' + index + '.s', source]);
  }
  writeFileSync(source, [
    'TEXT_BASE equ ' + origin, 'org TEXT_BASE', 'entry:', 'mov ax, [sider]', 'mov bx, sider', 'cmp ax, [bx]', 'jnz bad',
    'mov dx, [table + 2]', 'cmp dx, entry + 2', 'jnz bad', 'ret',
    'bad:', 'mov ax, 1', 'ret', 'sider dw SCORE',
    'table dw sider, entry + 2, sider - 1', 'db entry - ' + origin + ', BYTE_VALUE + 2',
    'space resb 3', '.words resw 2', '.pairs resd 2', 'dw space.words, space.pairs',
    'SCORE equ 137', 'BYTE_VALUE equ 13', '',
  ].join('\n'));
  execFileSync('nasm', ['-w-zeroing', '-f', 'bin', '-o', expected, source]);
  const labels = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'labels.s', source]);
  writeFileSync(source, 'first:\nmov ax, first + 43\nret\n');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const defaultOrigin = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'origin-zero.s', source]);
  writeFileSync(source, [
    'org ' + origin, 'call DEST', 'ret', 'mov ax, STATUS', 'ret', 'int VECTOR',
    'DEST equ ' + (origin + 4), 'STATUS equ 61', 'VECTOR equ 0x80', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const constants = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'constants.s', source]);
  execFileSync('nasm', ['-f', 'bin', '-o', expected, 'ports/hello.s']);
  const hello = readFileSync(expected);
  const badLabels = [
    'mov ax, missing\nret\n', 'nop\norg ' + origin + '\nret\n', 'org 1\norg 2\nret\n',
    'a equ 1\na:\nret\n', 'a:\na equ 1\nret\n', 'a equ 65536\nret\n',
    'db "unterminated\nret\n', 'SIZE equ $ - future\nfuture:\nret\n',
    '9bad dw 1\n', 'repeat dw 1\nrepeat resw 1\n',
  ];
  for (const [index, sample] of badLabels.entries()) {
    writeFileSync(source, sample);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-label-' + index + '.s', source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc /spool/source.c', 'bytes of 80286 code');
    await command('as -o /spool/wide-as /spool/wide.s', 'as: wrote /spool/wide-as');
    const output = await command('uuencode /spool/wide-as WIDE.BIN', '\r\nend\r\n');
    const program = decodeUu(output, 'WIDE.BIN');
    assert.equal(program.readUInt16LE(2), payload.length);
    assert.deepEqual(program.subarray(8), payload);
    await command('/spool/wide-as', prompt);
    await command('echo $?', '\r\n73\r\n');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n53\r\n');
    await command('as -o /spool/wide-as /spool/bad-branch.s', 'invalid instruction');
    await command('/spool/wide-as', prompt);
    await command('echo $?', '\r\n73\r\n');
    await command('as -o /spool/reg-as /spool/registers.s', 'as: wrote /spool/reg-as');
    const registerOutput = await command('uuencode /spool/reg-as REGS.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(registerOutput, 'REGS.BIN').subarray(8), registers);
    await command('/spool/reg-as', prompt);
    await command('echo $?', '\r\n253\r\n');
    await command('as -o /spool/reg-as /spool/bad-register.s', 'invalid instruction');
    await command('as -o /spool/mem-as /spool/addressing.s', 'as: wrote /spool/mem-as');
    const memoryOutput = await command('uuencode /spool/mem-as MEM.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(memoryOutput, 'MEM.BIN').subarray(8), memory);
    for (let index = 0; index < 3; index++) {
      await command('as -o /spool/mem-as /spool/bad-address-' + index + '.s', 'invalid instruction');
    }
    await command('/spool/mem-as', prompt);
    await command('echo $?', '\r\n111\r\n');
    await command('as -o /spool/unary-as /spool/unary.s', 'as: wrote /spool/unary-as');
    const unaryOutput = await command('uuencode /spool/unary-as UNARY.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(unaryOutput, 'UNARY.BIN').subarray(8), unary);
    for (let index = 0; index < 4; index++) {
      await command('as -o /spool/unary-as /spool/bad-unary-' + index + '.s', 'invalid instruction');
    }
    await command('/spool/unary-as', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('as -o /spool/string-as /spool/string-ops.s', 'as: wrote /spool/string-as');
    const stringOutput = await command('uuencode /spool/string-as STRING.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(stringOutput, 'STRING.BIN').subarray(8), stringOps);
    for (let index = 0; index < badStringOps.length; index++) {
      await command('as -o /spool/string-as /spool/bad-string-' + index + '.s', 'invalid instruction');
    }
    await command('/spool/string-as', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('as -o /spool/operand-as /spool/operands.s', 'as: wrote /spool/operand-as');
    const operandOutput = await command('uuencode /spool/operand-as OPERANDS.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(operandOutput, 'OPERANDS.BIN').subarray(8), operands);
    for (let index = 0; index < 5; index++) {
      await command('as -o /spool/operand-as /spool/bad-op-' + index + '.s', 'invalid instruction');
    }
    await command('/spool/operand-as', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('as -o /spool/label-as /spool/labels.s', 'as: wrote /spool/label-as');
    const labelOutput = await command('uuencode /spool/label-as LABEL.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(labelOutput, 'LABEL.BIN').subarray(8), labels);
    for (let index = 0; index < badLabels.length; index++) {
      const path = '/spool/bad-label-' + index + '.s';
      await command('as -o /spool/label-as ' + path, 'invalid instruction');
      await command('rm ' + path, prompt);
    }
    await command('/spool/label-as', prompt);
    await command('echo $?', '\r\n137\r\n');
    await command('as -o /spool/zero-as /spool/origin-zero.s', 'as: wrote /spool/zero-as');
    const zeroOutput = await command('uuencode /spool/zero-as ZERO.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(zeroOutput, 'ZERO.BIN').subarray(8), defaultOrigin);
    await command('/spool/zero-as', prompt);
    await command('echo $?', '\r\n43\r\n');
    await command('as -o /spool/equ-as /spool/constants.s', 'as: wrote /spool/equ-as');
    const constantOutput = await command('uuencode /spool/equ-as CONST.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(constantOutput, 'CONST.BIN').subarray(8), constants);
    await command('/spool/equ-as', prompt);
    await command('echo $?', '\r\n61\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('as -o /spool/asmhello /usr/src/ports/hello.s', 'as: wrote /spool/asmhello');
    const helloOutput = await command('uuencode /spool/asmhello HELLO.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(helloOutput, 'HELLO.BIN').subarray(8), hello);
    await command('/spool/asmhello', '\r\nHello from assembly; running on 286BSD.\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('make kernel /usr/src/sys/i286/clock.s', 'Linked /usr/obj/286BSD.COM');
    await command('echo $?', '\r\n0\r\n');
    await command('cp /usr/src/sys/i286/clock.s "/spool/clock module.s"', prompt);
    await command('make kernel "/spool/clock module.s"', 'Linked /usr/obj/286BSD.COM');
    await command('echo $?', '\r\n0\r\n');
  });
  writeFileSync(disk, clean);
  writeFileSync(source, [
    'bits 16', 'cpu 286', 'push bp', 'mov bp, sp', 'push strict word 42',
    'mov word [ss:bp - 2], 40', 'add word [bp - 2], strict word 2',
    'push word [bp - 2]', 'pop cx', 'push byte -128', 'pop dx',
    'mov bx, 0xff80', 'cmp dx, bx', 'jne failed', 'xchg cx, dx', 'cmp cx, bx', 'jne failed',
    'mov ax, 97', 'xchg ax, dx', 'push dx', 'pop word [bp - 2]', 'xchg [bp - 2], ax',
    'mov bx, 97', 'cmp ax, bx', 'jne failed', 'push ds', 'pop dx', 'mov cx, ds', 'cmp cx, dx',
    'jne failed', 'imul dx, [bp - 2], strict word 2', 'mov bx, 84', 'cmp dx, bx', 'jne failed',
    'pop ax', 'imul ax, byte -1', 'imul ax, ax, byte -1', 'pop bp', 'ret',
    'failed:', 'pop ax', 'pop bp', 'mov ax, 1', 'ret',
    'push strict word forward + 2', 'push strict word -32768', 'push strict byte 127',
    'push es', 'push ss', 'push cs', 'pop es', 'pop ds', 'pop ss', 'push [bp]',
    'pop [bp + si + 127]', 'xchg al, cl', 'xchg bl, [si - 129]', 'xchg si, di', 'xchg bx, ax',
    'imul si, strict word forward', 'imul bx, word [0x4321], byte -128', 'imul ax, strict word -32768',
    'forward:', 'dw 0, 0', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const stack = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'stack.s', source]);
  const badStack = ['pop cs', 'push al', 'pop byte [si]', 'push byte 128', 'push byte -129',
    'xchg si, al', 'xchg ax, 1', 'xchg [si], [di]',
    'imul al, byte 2', 'imul ax, byte [si], 3', 'imul bx, si, byte 128', 'imul ax, bx, byte -129'];
  for (const [index, line] of badStack.entries()) {
    writeFileSync(source, line + '\nret\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-stack-' + index + '.s', source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('as -o /spool/stack-as /spool/stack.s', 'as: wrote /spool/stack-as');
    const stackOutput = await command('uuencode /spool/stack-as STACK.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(stackOutput, 'STACK.BIN').subarray(8), stack);
    for (let index = 0; index < badStack.length; index++) {
      await command('as -o /spool/stack-as /spool/bad-stack-' + index + '.s', 'invalid instruction');
    }
    await command('/spool/stack-as', prompt);
    await command('echo $?', '\r\n42\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: the guest assembles a larger native executable byte-identically to NASM and rejects distant short jumps.');
  console.log('Passed: the native assembler matches NASM for register operands, immediate values, loop and int.');
  console.log('Passed: native memory operands match NASM, use a live stack frame, and reject invalid addresses.');
  console.log('Passed: unary arithmetic matches NASM for byte and word operands and runs signed and unsigned multiply and divide.');
  console.log('Passed: string prefixes and decimal adjustments match NASM, run in the guest, and reject invalid operands.');
  console.log('Passed: native lea and test match NASM for register, immediate, and memory forms and reject invalid operand sizes.');
  console.log('Passed: native push, pop, xchg and immediate imul match NASM and operate on live stack locations.');
  console.log('Passed: origins, displacements, and named storage without a colon match NASM and read live worker data.');
  console.log('Passed: equ defines forward absolute constants, accepts them in origins and operands, and rejects duplicate names.');
  console.log('Passed: assembly writes an embedded quoted message using its computed length and matches NASM byte for byte.');
}

async function checkRedirectedScript(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'redirected.sh');
  const file = '/spool/redirected.sh';
  const output = '\r\nbegin\r\nhello world\r\nUPPER\r\nfinished\r\n';
  writeFileSync(source, [
    'NAME=world', 'echo begin', 'cat << EXPAND', 'hello $NAME', 'EXPAND',
    'echo upper | tr a-z A-Z',
    "cat > /spool/redirected-inner <<'LITERAL'", '$NAME stays literal', 'LITERAL',
    'echo finished', 'exit 37', '',
  ].join('\n'));
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'redirected.sh', source]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      for (const target of ['/spool/redirected-out', '/tmp/redirected-out', '/dev/null']) {
        const line = `sh ${file} > ${target}`;
        assert.equal(await command(line, prompt), line + '\r\n' + prompt);
        await command('echo $?', '\r\n37\r\n');
        if (target !== '/dev/null') await command('cat ' + target, output);
      }
      await command(`sh ${file} >> /spool/redirected-out`, prompt);
      await command('echo $?', '\r\n37\r\n');
      await command('cat /spool/redirected-out', output + output.slice(2));
      await command('cat /spool/redirected-inner', '\r\n$NAME stays literal\r\n');
      await command('cat /usr/share/man/whatis > /tmp/too-big', 'Read-only, bad path, or full');
      await command('echo $?', '\r\n1\r\n');
      await command('wc -c /tmp/too-big', '\r\n511 /tmp/too-big\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: redirected scripts run pipelines and here-documents, preserve status, and report a full output file.');
}

async function checkScriptTrace(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'trace.sh');
  writeFileSync(source, [
    'NAME=$1', 'if false; then', 'echo skipped arm', 'else', 'echo "$NAME"', 'fi',
    'false || echo ran fallback', 'exit 7', 'echo after exit', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'trace.sh', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const traced = await command('sh -x /spool/trace.sh hello', '+ exit 7');
    assert.ok(traced.includes('\r\n+ NAME=hello\r\n'));
    assert.ok(traced.includes('\r\n+ false\r\n'));
    assert.ok(traced.includes('\r\n+ echo "hello"\r\nhello\r\n'));
    assert.ok(traced.includes('\r\n+ echo ran fallback\r\nran fallback\r\n'));
    assert.ok(!traced.includes('skipped arm') && !traced.includes('after exit'));
    await command('echo $?', '\r\n7\r\n');

    const quiet = 'sh -x /spool/trace.sh hello 2>/dev/null';
    assert.equal(await command(quiet, prompt), quiet + '\r\nhello\r\nran fallback\r\n' + prompt);
    await command('echo $?', '\r\n7\r\n');

    await command('sh -x -c echo redirected > /tmp/sh-stdout', '\r\n+ echo redirected\r\n');
    const redirected = await command('cat /tmp/sh-stdout', '\r\nredirected\r\n');
    assert.ok(!redirected.includes('+ echo redirected'), redirected);
    const combined = await command('sh -x -c echo joined > /tmp/sh-both 2>&1', prompt);
    assert.ok(!combined.includes('\r\n+ echo joined\r\n'), combined);
    await command('cat /tmp/sh-both', '\r\n+ echo joined\r\njoined\r\n');

    await command('sh -x /missing-trace-file', 'No such file');
    const next = await command('echo trace is off', '\r\ntrace is off\r\n');
    assert.ok(!next.includes('+ echo'), next);
  });
  writeFileSync(disk, clean);
  console.log('Passed: sh -x traces evaluated commands and selected branches on stderr, preserves status, and honors 2>&1.');
}

async function checkRequiredParameters(serial) {
  const clean = readFileSync(disk);
  for (const [name, script] of [
    ['required-command.sh', 'echo start\necho "${REQUIRED:?missing configuration}" ; echo unreachable\necho unreachable\n'],
    ['required-pipe.sh', 'echo start\necho "${REQUIRED:?missing configuration}" | echo unreachable\necho unreachable\n'],
    ['required-case.sh', 'echo start\ncase "${REQUIRED:?missing configuration}" in\n*) echo unreachable ;;\nesac\n'],
    ['required-for.sh', 'echo start\nfor item in "${REQUIRED:?missing configuration}"\ndo\necho unreachable\ndone\n'],
  ]) {
    const source = join(scratch, name);
    writeFileSync(source, script);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('REQUIRED=present', prompt);
    await command('echo "${REQUIRED:?${NEVER:?should remain unused}}"', '\r\npresent\r\n');
    await command('REQUIRED=', prompt);
    await command('echo "x${REQUIRED?must exist}y"', '\r\nxy\r\n');
    const empty = await command('echo "${REQUIRED:?}"', 'sh: REQUIRED: parameter is unset or empty');
    assert.ok(!empty.includes('invalid or long parameter expansion'), empty);
    await command('echo $?', '\r\n2\r\n');
    await command('unset REQUIRED', prompt);
    await command('echo "${REQUIRED?${CAPTION:-configure first}}"', 'sh: REQUIRED: configure first');
    const quiet = await command('echo "${REQUIRED:?message}" 2>/dev/null', prompt);
    assert.ok(!quiet.includes('sh: REQUIRED'), quiet);
    await command('echo $?', '\r\n2\r\n');
    for (const kind of ['command', 'pipe', 'case', 'for']) {
      const output = await command('sh /spool/required-' + kind + '.sh', 'sh: REQUIRED: missing configuration');
      assert.ok(output.includes('\r\nstart\r\n') && !output.includes('unreachable'), output);
      assert.ok(!output.includes('invalid or long parameter expansion'), output);
      await command('echo $?', '\r\n2\r\n');
    }
  });
  writeFileSync(disk, clean);
  console.log('Passed: required shell parameters expand diagnostic words, write to stderr and terminate scripts before later commands.');
}

async function checkScriptErrexit(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'errexit.sh');
  for (const [name, lines] of [
    ['errexit.sh', [
      'false && echo missed', 'false || echo recovered', 'if false; then', 'echo missed',
      'elif true; then', 'echo selected', 'fi', 'while false; do', 'echo missed', 'done',
      'until true; do', 'echo missed', 'done', 'echo input | false', 'echo missed',
    ]],
    ['assign-e.sh', ['TOKEN=$(false)', 'echo missed']],
    ['sh-mode.sh', [
      'set -e -x', 'false || echo recovered-mode', 'set +x +e', 'false',
      'echo continued', 'if set -e; then', 'echo enabled', 'fi', 'false', 'echo missed',
    ]],
  ]) {
    writeFileSync(source, lines.join('\n') + '\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const script = await command('sh -e /spool/errexit.sh', '\r\nrecovered\r\nselected\r\n');
    assert.doesNotMatch(script, /\r\nmissed\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command('sh /spool/errexit.sh', '\r\nmissed\r\n');
    await command('echo $?', '\r\n0\r\n');
    const inline = await command("sh -ec 'true && false ; echo missed'", prompt);
    assert.doesNotMatch(inline, /\r\nmissed\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command("sh -e -c 'false && echo missed ; echo survives'", '\r\nsurvives\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command("sh -exc 'false'", '\r\n+ false\r\n');
    await command('echo $?', '\r\n1\r\n');
    const assign = await command('sh -e /spool/assign-e.sh', prompt);
    assert.doesNotMatch(assign, /\r\nmissed\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command('write /tmp/redirect-e echo first', prompt);
    await command('append /tmp/redirect-e false', prompt);
    await command('append /tmp/redirect-e echo missed', prompt);
    await command('sh -e /tmp/redirect-e > /tmp/script-out', prompt);
    await command('echo $?', '\r\n1\r\n');
    const redirected = await command('cat /tmp/script-out', '\r\nfirst\r\n');
    assert.doesNotMatch(redirected, /\r\nmissed\r\n/);
    const dynamic = await command('sh /spool/sh-mode.sh', '\r\ncontinued\r\nenabled\r\n');
    assert.match(dynamic, /\r\n\+ echo recovered-mode\r\nrecovered-mode\r\n/);
    assert.doesNotMatch(dynamic, /\r\n\+ echo continued|\r\nmissed\r\n/);
    await command('echo $?', '\r\n1\r\n');
    const invalid = await command("sh -c 'set -x -z ; echo untraced'", '\r\nuntraced\r\n');
    assert.match(invalid, /usage: set/);
    assert.doesNotMatch(invalid, /\r\n\+ echo untraced/);
  });
  writeFileSync(disk, clean);
  console.log('Passed: sh -e stops after failed commands and substitutions while allowing tested statuses in lists, if, and loops.');
}

async function checkScriptNounset(serial) {
  const clean = readFileSync(disk);
  const path = join(scratch, 'nounset.sh');
  writeFileSync(path, [
    'set -u', 'EMPTY=', 'NAME=alpha', 'echo "[$EMPTY] [$NAME] argc=$#"',
    'echo "${UNSET_NAME-fallback}"', 'echo "count=${#NAME} prefix=${NAME%ha}"',
    'echo "calc=$((NAME_NUM+1))"', 'echo skipped',
  ].join('\n') + '\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'nounset.sh', path]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const file = await command('sh /spool/nounset.sh', 'sh: NAME_NUM: parameter is unset');
    assert.match(file, /\r\n\[\] \[alpha\] argc=0\r\nfallback\r\ncount=5 prefix=alp\r\n/);
    assert.doesNotMatch(file, /skipped|invalid arithmetic expansion/);
    await command('echo $?', '\r\n2\r\n');
    for (const [expression, name] of [
      ['$UNSET_NAME', 'UNSET_NAME'], ['${UNSET_NAME}', 'UNSET_NAME'], ['${#UNSET_NAME}', 'UNSET_NAME'],
      ['${UNSET_NAME%a}', 'UNSET_NAME'], ['${UNSET_NAME:-$OTHER}', 'OTHER'], ['$1', '1'], ['$!', '!'],
    ]) {
      const failed = await command("sh -uc 'echo " + expression + " ; echo skipped'",
        'sh: ' + name + ': parameter is unset');
      assert.doesNotMatch(failed, /\r\nskipped\r\n/);
      await command('echo $?', '\r\n2\r\n');
    }
    await command("sh -uc 'set +u ; echo gone=[$UNSET_NAME]'", '\r\ngone=[]\r\n');
    await command("sh -uc 'echo $1' sh ok", '\r\nok\r\n');
    await command('echo interactive=[$UNSET_NAME]', '\r\ninteractive=[]\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: sh nounset checks undefined names, arguments and arithmetic while respecting defaults, empty values and set +u.');
}

async function checkExitTraps(serial) {
  const source = join(scratch, 'exit-trap.sh');
  const scripts = new Map([
    ['exit-trap.sh', [
      'trap \'echo cleanup=$? arg=$1; false\' EXIT',
      'PATH=/bin:/usr/bin', 'RETAINED=yes', 'set > /spool/trap-visible', 'exit 37',
    ]],
    ['fail-trap.sh', ['trap \'echo failure=$?\' 0', 'false', 'echo unreachable']],
    ['source-trap.sh', ['trap \'echo sourced=$?\' EXIT']],
    ['parent-trap.sh', ['. /spool/source-trap.sh', '(trap \'echo skipped\' EXIT)', "escaped=$(trap 'echo escaped' EXIT)", 'exit 41']],
  ]);
  for (const [name, lines] of scripts) {
    writeFileSync(source, lines.join('\n') + '\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('sh /spool/exit-trap.sh value', '\r\ncleanup=37 arg=value\r\n');
    await command('echo $?', '\r\n37\r\n');
    const names = await command('cat /spool/trap-visible', "RETAINED='yes'");
    assert.match(names, /PATH='\/bin:\/usr\/bin'/);
    assert.doesNotMatch(names, /\.exit|cleanup=/);
    const failed = await command('sh -e /spool/fail-trap.sh', '\r\nfailure=1\r\n');
    assert.doesNotMatch(failed, /unreachable/);
    await command('echo $?', '\r\n1\r\n');
    const parent = await command('sh /spool/parent-trap.sh', '\r\nsourced=41\r\n');
    assert.doesNotMatch(parent, /\r\n(?:skipped|escaped)\r\n/);
    await command('echo $?', '\r\n41\r\n');
    await command("sh -c 'trap \"exit 22\" EXIT; exit 10'", prompt);
    await command('echo $?', '\r\n22\r\n');
    const removed = await command("sh -c 'trap \"echo skipped\" 0; trap - EXIT; exit 7'", prompt);
    assert.doesNotMatch(removed, /\r\nskipped\r\n/);
    await command('echo $?', '\r\n7\r\n');
    await command('rm /spool/trap-visible ' + [...scripts.keys()].map(name => '/spool/' + name).join(' '), prompt);
  }, 10000, '4M');
  console.log('Passed: script EXIT traps run once, preserve status and arguments, and stay out of set output.');
}

async function checkNamedScriptOptions(serial) {
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const types = await command("sh -c 'set -auo errexit ; echo modes=$- ; set -o ; set +o'", prompt);
    assert.match(types, /\r\nmodes=aeu\r\nnoclobber off\r\nallexport on\r\nerrexit on\r\nnoglob off\r\nnounset on\r\npipefail off\r\nxtrace off\r\n/);
    assert.match(types, /\r\nset \+o noclobber\r\nset -o allexport\r\nset -o errexit\r\nset \+o noglob\r\nset -o nounset\r\nset \+o pipefail\r\nset \+o xtrace\r\n/);
    const valid = await command("sh -c 'set -o nounset ; set +o nounset ; echo modes=[$-]'", prompt);
    assert.match(valid, /\r\nmodes=\[\]\r\n/);
    const rejected = await command("sh -c 'set -u -o unrecognized || echo rejected ; echo modes=[$-]'", prompt);
    assert.match(rejected, /\r\nrejected\r\nmodes=\[\]\r\n/);
    await command('echo modes=[$-]', '\r\nmodes=[]\r\n');
    const exported = await command("sh -ac 'PROFILE=cf ; set +a ; PRIVATE=yes ; PROFILE=at ; export'", prompt);
    assert.match(exported, /\r\nPROFILE=at\r\n/);
    assert.doesNotMatch(exported, /\r\nPRIVATE=/);
    await command('echo profile=[$PROFILE] private=[$PRIVATE]', '\r\nprofile=[] private=[]\r\n');
    await command(`sh -c 'sh -ac "NESTED=cf" ; echo nested=[$NESTED]'`, '\r\nnested=[]\r\n');
    await command('cd /usr ; cd /root', prompt);
    await command(`sh -c 'cd /etc ; echo dirs=$PWD:$OLDPWD'`, '\r\ndirs=/etc:/root\r\n');
    await command('echo dirs=$PWD:$OLDPWD', '\r\ndirs=/root:/usr\r\n');
    await command('OPTIND=1 ; getopts ab OPT -ab ; echo first=$OPT', '\r\nfirst=a\r\n');
    await command(`sh -c 'getopts xy OPT -xy ; echo child=$OPT'`, '\r\nchild=x\r\n');
    await command('getopts ab OPT -ab ; echo next=$OPT', '\r\nnext=b\r\n');
    await command('false | true ; echo default=$?', '\r\ndefault=0\r\n');
    await command('set -o pipefail', prompt);
    await command('echo modes=[$-]', '\r\nmodes=[]\r\n');
    await command('false | true ; echo failed=$?', '\r\nfailed=1\r\n');
    await command('pipe-missing | false | true ; echo rightmost=$?', '\r\nrightmost=1\r\n');
    await command('false | pipe-missing ; echo final=$?', '\r\nfinal=127\r\n');
    await command('! false | true && echo inverted', '\r\ninverted\r\n');
    await command('VALUE=$(false | echo kept) ; echo "$VALUE:$?"', '\r\nkept:1\r\n');
    await command('(echo grouped; false) | cat ; echo grouped-status=$?', '\r\ngrouped\r\ngrouped-status=1\r\n');
    await command('false | set +o pipefail | true ; echo initial-option=$?', '\r\ninitial-option=1\r\n');
    await command('set +o pipefail ; false | true ; echo disabled=$?', '\r\ndisabled=0\r\n');
    const stopped = await command("sh -eo pipefail -c 'false | true ; echo skipped'", prompt);
    assert.doesNotMatch(stopped, /\r\nskipped\r\n/);
    await command('echo $?', '\r\n1\r\n');
  });
  console.log('Passed: named shell options preserve short flags, and pipefail applies to pipelines and command substitutions.');
}

async function checkNoclobber(serial) {
  await withGuest(serial, async (_guest, expect, command) => {
    const file = '/tmp/noclobber';
    const fresh = '/tmp/noclobber-new';
    const denied = 'sh: cannot create redirect target (noclobber)';
    await expect(prompt);
    await command(`echo original > ${file}`, prompt);
    await command('set -o noclobber', prompt);
    await command('echo modes=$-', '\r\nmodes=C\r\n');
    await command('set +o', '\r\nset -o noclobber\r\n');
    await command(`touch ${fresh} > ${file}`, denied);
    await command('echo $?', '\r\n1\r\n');
    await command(`test ! -e ${fresh} && echo preserved`, '\r\npreserved\r\n');
    await command(`cat /no-such-file 2>${file}`, denied);
    await command(`exec 3>${file}`, 'exec: cannot open redirection');
    await command(`cat ${file}`, '\r\noriginal\r\n');
    await command(`echo added >>${file}`, prompt);
    await command(`cat ${file}`, '\r\noriginal\r\nadded\r\n');
    await command(`cat /no-such-file > ${fresh} 2>&1`, prompt);
    await command(`cat ${fresh}`, 'No such file');
    await command(`echo forced | cat >|${fresh}`, prompt);
    await command(`cat ${fresh}`, '\r\nforced\r\n');
    await command(`cat /no-such-file 2>| ${file}`, prompt);
    await command(`cat ${file}`, 'No such file');
    await command(`exec 3>|${file}; echo numbered >&3; exec 3>&-`, prompt);
    await command(`cat ${file}`, '\r\nnumbered\r\n');
    await command('echo ignored >/dev/null 2>/dev/null', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(`set +C; echo unlocked > ${file}`, prompt);
    await command(`sh -C -c 'echo child > ${file}'`, denied);
    await command(`cat ${file}`, '\r\nunlocked\r\n');
  });
  console.log('Passed: noclobber protects shell output, preserves append and device writes, and supports explicit overwrite.');
}

async function checkVariableListing(serial) {
  const clean = readFileSync(disk);
  try {
    const script = join(scratch, 'set-list.sh');
    writeFileSync(script, [
      `ZZ="value with 'quotes' and spaces"`, "MM='line one", "line two'",
      'AA=', 'PATH=/spool:/bin', 'set', 'set >/spool/shell-values',
      'unset AA MM PATH ZZ', '. /spool/shell-values',
      `if test "\${AA+yes}" = yes -a "$ZZ" = "value with 'quotes' and spaces"; then echo restored; fi`,
      'echo "path=$PATH"', 'echo "lines=$MM"',
      'printenv ZZ || echo unexported', 'export ZZ MM',
      'printenv "ZZ"', 'printenv MM', '',
    ].join('\n'));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'set-list.sh', script]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /spool/set-list.sh', '\r\nlines=line one\r\nline two\r\n');
      const assignments = ["AA=''", "LOGNAME='root'", "MM='line one\r\nline two'",
        "PATH='/spool:/bin'", "SHELL='/bin/sh'", "USER='root'", "ZZ='value with '\\''quotes'\\'' and spaces'"];
      assert.ok(output.includes('\r\n' + assignments.join('\r\n') + '\r\n'), output);
      assert.ok(output.includes('\r\nrestored\r\npath=/spool:/bin\r\n'), output);
      assert.ok(output.includes("\r\nunexported\r\nvalue with 'quotes' and spaces\r\nline one\r\nline two\r\n"), output);
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: set saves shell variables and printenv displays only exported values.');
}

async function checkExtendedShellVariables(serial) {
  const clean = readFileSync(disk);
  const variable = (i) => `V${String(i).padStart(2, '0')}=${String.fromCharCode(97 + i % 26).repeat(96)}`;
  const files = {
    'vars.sh': [
      ...Array.from({ length: 36 }, (_, i) => variable(i)),
      'KEEP=caller', 'echo length=${#V35}',
      '(KEEP=child; unset V35; (KEEP=inner; echo nested=$KEEP); echo child=$KEEP:${V35:-removed})',
      'echo outer=$KEEP:${#V35}',
      'set -- -n value', 'getopts n: key', 'echo parsed=$key:$OPTARG',
      'TEXT=prefix.suffix', 'END=.suffix', 'echo trim=${TEXT%${END}}',
      'PATH=/spool:/bin',
      'set >/spool/saved-vars',
      'unset PATH V35', '. /spool/saved-vars', 'echo restored=${#V35}:$PATH',
      'export ENVTEST=worker-banks', 'cc -o /spool/env-worker /spool/env-worker.c',
      '/spool/env-worker', 'echo worker=$?',
      'make -f /spool/env.mk',
      '',
    ].join('\n'),
    'vars-pressure.sh': [
      ...Array.from({ length: 39 }, (_, i) => variable(i)),
      `FILL=${'x'.repeat(53)}`, 'echo fill=${#FILL}',
      'getopts n: key -n value',
      'echo rolled-back=${OPTARG:-unset}:${key:-unset}:${#V38}',
      'unset FILL', 'getopts n: key -n value', 'echo retry=$key:$OPTARG',
      '',
    ].join('\n'),
    'vars-wide-left.sh': Array.from({ length: 30 }, (_, i) => variable(i)).join('\n') + '\n',
    'vars-wide-right.sh': Array.from({ length: 30 }, (_, i) => variable(i+30)).join('\n') + '\n',
    'vars-wide-upper.sh': Array.from({ length: 20 }, (_, i) => variable(i+60)).join('\n') + '\n',
    'vars-wide-over.sh': Array.from({ length: 28 }, (_, i) => variable(i+80)).join('\n') + '\n',
    'vars-wide.sh': [
      '. /spool/vars-wide-left.sh', '. /spool/vars-wide-right.sh', '. /spool/vars-wide-upper.sh',
      '. /spool/vars-wide-over.sh', 'echo "wide:${#V00}:${#V42}:${#V107}"',
      'export CHILD=visible', "sh -c 'echo \"child:$CHILD:${V79-unset}\"'",
      'SAVED=$( (V107=shadow; echo "$V107") )', 'echo "saved:$SAVED:${#V107}"',
      '(V79=a; (V79=b; echo "second=$V79"); echo "first=$V79")',
      'echo "restored:${#V79}"',
      'getopts x: PICK -x data', 'echo "wide-opt:$PICK:$OPTARG:$OPTIND"',
      'export ENVTEST=worker-banks', 'cc -o /spool/env-worker /spool/env-worker.c',
      '/spool/env-worker', 'echo "wide-worker:$?"',
      '',
    ].join('\n'),
    'vars-wide-pressure.sh': [
      'OPTARG=zz', 'OPTIND=1', '. /spool/vars-wide-left.sh', '. /spool/vars-wide-right.sh',
      '. /spool/vars-wide-upper.sh', 'PAD=$V00', 'R=', 'I=80',
      'while test "$I" -lt 220; do', '  eval "F$I=$PAD" || break', '  I=$((I+1))', 'done',
      'while R=$R.; do', '  :', 'done', 'getopts x: PICK -x y',
      'echo "rollback:$?:$OPTARG:${PICK-unset}:$OPTIND:${#V79}"', '',
    ].join('\n'),
    'env-worker.c': [
      '#include <stdlib.h>', '#include <string.h>',
      'int main(void) { char *s; s=getenv("ENVTEST"); if (!s) return 2; return strcmp(s,"worker-banks"); }', '',
    ].join('\n'),
    'env.mk': 'all:\n\t@echo make-env=$(ENVTEST)\n',
  };
  try {
    for (const [name, contents] of Object.entries(files)) {
      const path = join(scratch, name);
      writeFileSync(path, contents);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('FIRST=existing', prompt);
      await command('export FIRST SECOND="two words" THIRD=', prompt);
      const exported = await command('env', prompt);
      for (const entry of ['FIRST=existing', 'SECOND=two words', 'THIRD=']) {
        assert.ok(exported.includes(`\r\n${entry}\r\n`), exported);
      }
      await command('export SECOND=changed 1INVALID', 'sh: expected NAME or NAME=value');
      await command('echo "$SECOND"', '\r\ntwo words\r\n');
      await command('unset FIRST SECOND THIRD', prompt);
      const output = await command('sh /spool/vars.sh', prompt);
      for (const line of ['length=96', 'nested=inner', 'child=child:removed',
        'outer=caller:96', 'parsed=n:value', 'trim=prefix', 'restored=96:/spool:/bin',
        'worker=0', 'make-env=worker-banks']) {
        assert.ok(output.includes(`\r\n${line}\r\n`), output);
      }
      assert.doesNotMatch(output, /sh:|protection fault/i);
    }, 15000, '4M');
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('unset USER LOGNAME SHELL', prompt);
      const output = await command('sh /spool/vars-pressure.sh', prompt);
      assert.match(output, /\r\nfill=53\r\nsh: variable table is full\r\n/);
      assert.match(output, /\r\nrolled-back=unset:unset:96\r\nretry=n:value\r\n/);
    }, 15000, '2M');
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /spool/vars-wide.sh', '\r\nwide-worker:0\r\n');
      for (const line of ['wide:96:96:96', 'child:visible:unset', 'saved:shadow:96',
        'second=b', 'first=a', 'restored:96', 'wide-opt:x:data:3']) {
        assert.ok(output.includes('\r\n' + line + '\r\n'), output);
      }
      assert.doesNotMatch(output, /sh:|protection fault/i);
      const pressure = await command('sh /spool/vars-wide-pressure.sh', '\r\nrollback:1:zz:unset:1:96\r\n');
      assert.match(pressure, /sh: variable table is full/);
      assert.doesNotMatch(pressure, /protection fault/i);
    }, 30000, '8M');
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: extended shell variables survive sorting, sourcing, nested groups and option parsing, and reach make and native workers.');
}

async function checkRawAssembler(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'rawdata.s');
  const expected = join(scratch, 'boot-reference.bin');
  const programs = [
    ['bootdemo', '286'],
    ['pmboot', '286BSD guest-built protected mode'],
  ];
  writeFileSync(source, [
    'bits 16', 'cpu 286', 'org 0x100',
    '%define ALIGNMENT 8', 'db 1', 'align ALIGNMENT', 'db 2', 'align 4, db 0xa5',
    'db 3', 'alignb 4', 'db 4', 'align (ALIGNMENT << 1), nop', 'align 1',
    'slots equ 3', 'dw storage_end', 'resb slots + 1', 'resw (slots - 1)',
    'resd 1', 'resb 0', 'storage_end:',
    '%define ROWS 2', 'times (slots + ROWS) dw 0x286',
    'times (1 + ($ - $$) % 3) db 0x45',
    'times 2 dw 0xa55a', 'times 3 db 0xff', 'mov ax, es',
    'sldt dx', 'str [bp+si+127]', 'lldt word [0x1234]', 'ltr di', 'verr bx', 'verw [si-129]',
    'sgdt [bx+di]', 'sidt [0x2345]', 'lgdt [bp]', 'lidt [bp+2]',
    'smsw [si]', 'smsw cx', 'lmsw [bp+di+128]', 'lmsw ax',
    'lar ax, si', 'lar di, word [0x3456]', 'lsl bx, dx', 'lsl sp, [si+10]',
    'lds ax, [es:0x1234]', 'les di, [bp]', 'bound dx, [bx+si-129]',
    'enter 0x1234, 31', 'enter 0, 0', 'leave', 'ret 0x1234', 'retf 4', 'retf',
    'daa', 'das', 'aaa', 'aas', 'xlat', 'xlatb', 'int3', 'into',
    'call bx', 'jmp si', 'call [es:bp-2]', 'jmp word [0x1234]',
    'call far [bp]', 'jmp far [cs:forward]', 'call 0x1234:0x4321', 'jmp 0x2345:0x5432',
    'lea di, [bx+forward+si]', 'mov dx, [cs:forward+di-2]',
    'mov word [bp+forward-8], 0x1234', 'jmp [cs:forward+bx-2]',
    'mov cx, [5+bx+di-2]', 'mov bx, [bp+4-4]', 'mov ax, [forward+7-4]',
    'mov ax, [es:0x3456]', 'mov [cs:0x3456], ax', 'mov cx, [ss : bp-2]',
    'xor [ds:bx+di], bl', 'test word [es:si], 0x100',
    'lmsw [ds:bp+128]', 'imul dx, [ss:bp+2], byte -4', 'str [cs:0x4567]',
    'mov byte [es:0x4321], -1', 'mov word [bp-2], 0x1234', 'mov byte [bx], al',
    'add byte [di], 250', 'or word [es:bx+si], strict word 0x3210',
    'adc word [si], strict word 3', 'sbb byte [bp+8], -5', 'and byte [bx], 0x0f',
    'sub word [bp+di-129], strict word 0x0f00', 'xor word [bx], strict word 0xffff',
    'cmp word [ss:bp], strict word 7',
    'or bx, ax', 'adc al, bl', 'sbb bx, [bp]', 'in ax, dx', 'out dx, ax',
    'inc cl', 'dec dh', 'inc si', 'dec bp', 'inc byte [bx+di]', 'dec word [es:bp-4]',
    'shl ax, 4', 'shr dx, 12', 'shl bl, 1', 'shr bx, 1', 'shl bh, cl', 'shr di, cl',
    'shl byte [bx+si], 1', 'shr word [es:bp-4], 1+2',
    'rcl word [0xabcd], cl', 'ror byte [di+128], 0',
    'shl al, 4', 'hlt', 'jump_value equ 7', 'db jump_value', 'backward:',
    ...['jo', 'jno', 'jb', 'jae', 'jz', 'jnz', 'jbe', 'ja', 'js', 'jns',
      'jp', 'jnp', 'jl', 'jge', 'jle', 'jg', 'jc', 'jnc', 'je', 'jne', 'jcxz']
      .map((instruction, index) => instruction + (index % 2 ? ' backward' : ' forward')),
    'jmp short forward', 'jmp short backward', 'forward:', 'ret', '',
    'up: jmp near down', 'call near up', 'loope down', 'loopz up',
    'loopne down', 'loopnz up', 'down: ret', '',
    'special_scope:', 'call ..@shared', 'jmp short .resume',
    '..@shared: ret', '.resume: ret', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const dataReference = readFileSync(expected);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'rawdata.s', source]);
  writeFileSync(source, 'dw 0xa55a\ntimes 1 - ($ - $$) db 0\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-pad.s', source]);
  writeFileSync(source, 'mov cs, ax\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-seg.s', source]);
  const badOpcodes = ['shl ss, 1', 'shr dx, al', 'shl ax, 256', 'shl [bx], 1',
    'shr word [bp], 256', 'bits 32', 'cpu 386',
    'sgdt ax', 'smsw al', 'lldt byte [si]', 'verr ds', 'lar ax, bl', 'lsl [bp], ax',
    'align 0', 'align 6', 'org 0x101\nalign 8', 'align 8, db 256', 'alignb 8, db 0',
    'resb -1', 'resw 16384', 'resd 16384', 'times -1 db 0', 'times UNKNOWN db 0',
    'mov ax, [fs:si]', 'mov ax, [es:]', 'mov ax, [ss:es:di]',
    'mov byte [si], 256', 'add byte [si], -129', 'cmp word [bp], al', 'xchg byte [si], 3',
    'inc cs', 'dec [bp]',
    'lds al, [bp]', 'les ax, bx', 'bound ax, ax', 'enter 2, 256', 'retf ax',
    'call bx trailing', 'jmp al', 'call far ax', 'jmp word target\ntarget: ret',
    'mov ax, [bx+bx]', 'mov ax, [bx+bp]', 'mov ax, [si+di]',
    'mov ax, [bp-si]', 'mov ax, [bp+missing]', 'mov ax, [bx+]',
    'jmp short distant\ntimes 128 db 0\ndistant:'];
  const payload = join(scratch, 'raw-payload.bin');
  writeFileSync(payload, Buffer.from(Array.from({ length: 4097 }, (_, index) => (index * 109) & 255)));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'raw-payload.bin', payload]);
  const bigSource = ['org 0x100', 'dw trailer', 'incbin "PAYLOAD"',
    'times 4607 - ($ - $$) db 0x7c', 'trailer:', 'db 0xa5', ''].join('\n');
  writeFileSync(source, bigSource.replace('PAYLOAD', payload));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const bigReference = readFileSync(expected);
  assert.equal(bigReference.length, 4608);
  writeFileSync(source, bigSource.replace('PAYLOAD', '/spool/raw-payload.bin'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'raw-large.s', source]);
  writeFileSync(source, 'times 32767 db 0x5a\ntimes 32767 db 0x5a\ndw 0\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'raw-oversize.s', source]);
  const streamedSource = ['org 0', 'dw trailer', 'times 511 - ($ - $$) db 0x5a',
    'dw 0x1234', 'align 1024, db 0x5a', 'incbin "PAYLOAD"', 'resd 1025',
    'times 32767 - ($ - $$) db 0x74', 'times 32767 db 0x6d',
    'trailer:', 'db 0xa7', ''].join('\n');
  writeFileSync(source, streamedSource.replace('PAYLOAD', payload));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  const streamedReference = readFileSync(expected);
  assert.equal(streamedReference.length, maxFileBytes);
  writeFileSync(source, streamedSource.replace('PAYLOAD', '/spool/raw-payload.bin'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'raw-stream.s', source]);
  writeFileSync(source, 'times 7000 db 0x11\ndw missing\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'raw-late-error.s', source]);
  const sectors = await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('make -f /usr/src/ports/Makefile.cf bootsectors', 'as: wrote /spool/pmboot.bin');
    await command('echo $?', '\r\n0\r\n');
    await command('as -b -o /root/raw.bin /spool/rawdata.s', 'as: wrote /root/raw.bin');
    const data = await command('uuencode /root/raw.bin RAW.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(data, 'RAW.BIN'), dataReference);
    await command('as -b -o /spool/raw-large.bin /spool/raw-large.s', 'as: wrote /spool/raw-large.bin');
    await command('as -o /spool/raw-large.bin /spool/raw-large.s', 'invalid instruction');
    await command('as -b -o /spool/raw-large.bin /spool/raw-oversize.s', 'invalid instruction');
    const bigData = await command('uuencode /spool/raw-large.bin LARGE.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(bigData, 'LARGE.BIN'), bigReference);
    await command('as -b -o /spool/aborted.bin /spool/raw-late-error.s', 'invalid instruction');
    await command('test -f /spool/aborted.bin', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('as -b -o /spool/streamed.bin /spool/raw-stream.s', 'as: wrote /spool/streamed.bin');
    await command('as -b -o /spool/streamed.bin /spool/raw-stream.s', 'as: wrote /spool/streamed.bin');
    await command('as -b -o /spool/streamed.bin /spool/raw-late-error.s', 'invalid instruction');
    await command('as -b -o /spool/host.bin /spool/raw-stream.s', 'as: wrote /spool/host.bin');
    const assembled = [];
    for (const [name] of programs) {
      const path = '/spool/' + name + '.bin';
      await command('as -b -o ' + path + ' /spool/bad-pad.s', 'invalid instruction');
      await command('as -b -o ' + path + ' /spool/bad-seg.s', 'invalid instruction');
      for (const instruction of badOpcodes) {
        for (const [index, line] of instruction.split('\n').entries()) {
          await command((index ? 'append' : 'write') + ' /root/bad-opcode.s ' + line, prompt);
        }
        await command('as -b -o ' + path + ' /root/bad-opcode.s', 'invalid instruction');
      }
      const raw = await command('uuencode ' + path + ' BOOT.BIN', '\r\nend\r\n');
      assembled.push(decodeUu(raw, 'BOOT.BIN'));
    }
    return assembled;
  });
  for (const name of ['streamed.bin', 'host.bin']) {
    const exported = join(scratch, 'raw-export-' + name);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, name, exported]);
    assert.deepEqual(readFileSync(exported), streamedReference);
  }
  for (const [index, [name, marker]] of programs.entries()) {
    const sector = sectors[index];
    assert.equal(sector.length, 512);
    assert.equal(sector.readUInt16LE(510), 0xaa55);
    execFileSync('nasm', ['-f', 'bin', '-o', expected, 'ports/' + name + '.s']);
    assert.deepEqual(sector, readFileSync(expected));
    await bootAssembledSector(sector, name, marker);
  }
  writeFileSync(disk, clean);
  console.log('Passed: the raw assembler writes 4,608 exact bytes and preserves its output on native or raw overflow.');
  console.log('Passed: the raw assembler streams 65,535 bytes matching NASM and publishes a replacement only after a successful second pass.');
  console.log('Passed: QEMU boots floppy sectors assembled in 286BSD, including a protected-mode VGA demo.');
}

async function checkCal(serial) {
  const clean = readFileSync(disk);
  await withGuest([...serial, '-rtc', 'base=2024-02-29T12:00:00,clock=vm'],
    async (_guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('cc -o /spool/cal /usr/src/ports/cal.c', 'cc: wrote /spool/cal');
      const current = await command('/spool/cal', '\r\n25 26 27 28 29\r\n');
      assert.match(current, /February 2024/);
      const year = await command('/spool/cal 2024', prompt);
      const yearLines = year.split('\r\n').slice(1, -1);
      assert.equal(yearLines[0].trim(), '2024');
      const weekdays = 'Su Mo Tu We Th Fr Sa';
      assert.equal(yearLines.filter(line => line === [weekdays, weekdays, weekdays].join('  ')).length, 4);
      assert.match(year, /October\s+November\s+December/);
      const thisYear = await command('/spool/cal -y', prompt);
      assert.deepEqual(thisYear.split('\r\n').slice(1, -1), yearLines);
      const reform = await command('/spool/cal 9 1752', '\r\n       1  2 14 15 16\r\n');
      assert.match(reform, /September 1752/);
      await command('/spool/cal 2 1700', '\r\n25 26 27 28 29\r\n');
      const gregorian = await command('/spool/cal 2 1900', prompt);
      assert.doesNotMatch(gregorian, /(?:^|[ ])29[ \r]/m);
      await command('/spool/cal 13 2024', prompt);
      await command('echo $?', '\r\n2\r\n');
    });
  writeFileSync(disk, clean);
  console.log('Passed: cal reads the RTC, prints year columns, and renders Julian, Gregorian and September 1752 dates.');
}

async function checkCalendar(serial) {
  const clean = readFileSync(disk);
  const path = join(scratch, 'calendar');
  writeFileSync(path, [
    '12/28\tThursday', '12/29\tFriday', '\tBring the spare CF card',
    '12/30\tSaturday', '12/31\tSunday', '1/1\tMonday', '1/2\tTuesday',
    '2/27\tToo early', '2/28\tReview', '2/29\tLeap day', '3/1\tNext month',
    '2/29\t' + 'x'.repeat(200), '\tSkip an overlong event', '2/29\tCall home',
  ].join('\r\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'calendar', path]);
  await withGuest([...serial, '-rtc', 'base=2024-02-29T12:00:00,clock=vm'],
    async (_guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      const result = await command('cc -o /spool/agenda /usr/src/ports/extra/calendar.c', prompt);
      assert.match(result, /cc: wrote \/spool\/agenda/, result);
      const cases = [
        ['-t 29.12.2023', ['12/29\tFriday', '\tBring the spare CF card', '12/30\tSaturday', '12/31\tSunday', '1/1\tMonday']],
        ['-t 1.1.2024 -B1 -A0', ['12/31\tSunday', '1/1\tMonday']],
        ['-t 28.2.2024 -A1', ['2/28\tReview', '2/29\tLeap day', '2/29\tCall home']],
        ['-f /spool/calendar', ['2/29\tLeap day', '3/1\tNext month', '2/29\tCall home']],
      ];
      await command('cd /spool', prompt);
      for (const [options, expected] of cases) {
        const output = await command('./agenda ' + options, prompt);
        assert.deepEqual(output.split('\r\n').slice(1, -1), expected, output);
      }
      const piped = await command('cat calendar | ./agenda -f - -t 1.1.2024 -A0', prompt);
      assert.deepEqual(piped.split('\r\n').slice(1, -1), ['1/1\tMonday'], piped);
      await command('./agenda -t 29.2.2023', 'calendar: invalid date');
      await command('echo $?', '\r\n2\r\n');
      await command('./agenda -A32', prompt);
      await command('echo $?', '\r\n2\r\n');
      await command('./agenda -f /spool/missing', 'calendar: cannot open input');
      await command('echo $?', '\r\n1\r\n');
    });
  writeFileSync(disk, clean);
  console.log('Passed: native calendar selects leap days and weekend reminders, handles rollover and continuations, and validates options.');
}

async function checkDateFormatting(serial) {
  const clean = readFileSync(disk);
  await withGuest([...serial, '-rtc', 'base=2024-02-09T05:06:07,clock=vm'], async (_guest, expect, command) => {
    await expect(prompt);
    await command('date -u', '\r\n2024-02-09 05:06:');
    await command("date -u '+%F|%D|%x|%C|%d|%e|%R|%Z|%z%nleft%tright'",
      '\r\n2024-02-09|02/09/24|02/09/24|20|09| 9|05:06|UTC|+0000\r\nleft\tright\r\n');
    await command("date -u '+%a %A %b %B %h'", '\r\nFri Friday Feb February Feb\r\n');
    for (const [epoch, date] of [
      [0, '1970-01-01 00:00:00 0 Thursday January'],
      [951841889, '2000-02-29 16:31:29 951841889 Tuesday February'],
      [2147483648, '2038-01-19 03:14:08 2147483648 Tuesday January'],
      [4107542400, '2100-03-01 00:00:00 4107542400 Monday March'],
      [4294967295, '2106-02-07 06:28:15 4294967295 Sunday February'],
    ]) {
      await command(`date -r ${epoch} '+%F %T %s %A %B'`, '\r\n' + date + '\r\n');
    }
    await command('date -r 4294967296', 'usage: date');
    await command('echo $?', '\r\n1\r\n');
    const stamp = '/spool/guest.bin';
    await command(`test -f ${stamp}`, prompt);
    await command('echo $?', '\r\n0\r\n');
    for (const [touchTime, date] of [
      ['200002291631.29', '2000-02-29 16:31:28 951841888'],
      ['210003010000.00', '2100-03-01 00:00:00 4107542400'],
      ['210602070628.14', '2106-02-07 06:28:14 4294967294'],
    ]) {
      await command(`touch -c -t ${touchTime} ${stamp}`, prompt);
      await command('echo $?', '\r\n0\r\n');
      await command(`date -r ${stamp} '+%F %T %s'`, '\r\n' + date + '\r\n');
    }
    await command(`touch -c -t 210602070628.16 ${stamp}`, prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(`date -r ${stamp}`, 'date: no usable modification time');
    await command('echo $?', '\r\n1\r\n');
    await command("date -j 0002291631.29 '+%F %T %s'", '\r\n2000-02-29 16:31:29 951841889\r\n');
    await command("date -j -f '%F %T' '2106-02-07 06:28:15' '+%s'", '\r\n4294967295\r\n');
    await command("date -j -f '%F' '1970-01-01' '+%T %s'", '\r\n00:00:00 0\r\n');
    for (const invalid of ['210002290000', '210602070628.16', '196901010000']) {
      await command('date -j ' + invalid, 'date: invalid calendar time');
      await command('echo $?', '\r\n1\r\n');
    }
    await command("date -f '%F' '2024-02-09'", 'usage: date');
    await command('echo $?', '\r\n1\r\n');
    await command('date -r /spool/date-stamp-missing', 'date: no usable modification time');
    await command('echo $?', '\r\n1\r\n');
    await command('date -u', '\r\n2024-02-09 05:06:');
    await command('man date | head -n 5', 'date - display or set the hardware clock');
    await command('date -u -invalid', 'date: could not set RTC');
    await command('echo $?', '\r\n1\r\n');
    await command('date -u 4402290123.45', '\r\n2044-02-29 01:23:');
    const stamped = await command("date -u '+%F %T %s'", prompt);
    const fields = stamped.match(/\r\n(2044-02-29) (\d{2}:\d{2}:\d{2}) (\d+)\r\n/);
    assert.ok(fields, stamped);
    const seconds = Number(fields[3]);
    assert.ok(seconds > 0x7fffffff, stamped);
    assert.equal(seconds, Date.parse(`${fields[1]}T${fields[2]}Z`) / 1000);
  }).finally(() => writeFileSync(disk, clean));
  console.log('Passed: date formats RTC, calendar, epoch, and CF modification times and preserves the clock under -j.');
}

async function checkArMembers(serial) {
  const clean = readFileSync(disk);
  const magic = Buffer.from('!<arch>\n');
  function member(name, content) {
    const header = Buffer.from(name.padEnd(16) + '0'.padEnd(12) + '0'.padEnd(6) + '0'.padEnd(6) +
      '644'.padEnd(8) + String(content.length).padEnd(10) + '`\n');
    return Buffer.concat([header, content, content.length % 2 ? Buffer.from('\n') : Buffer.alloc(0)]);
  }
  const short = Buffer.from([0, 1, 255, 10, 13]);
  const long = Buffer.from([22, 0, 99, 128]);
  const name = 'native object with spaces.o';
  const longName = Buffer.from(name + '\0');
  const valid = Buffer.concat([magic, member('/', Buffer.alloc(4)), member('odd.o/', short),
    member('#1/' + longName.length, Buffer.concat([longName, long])), member('empty.o/', Buffer.alloc(0))]);
  const overflow = Buffer.from(valid);
  overflow.write('4294967296', 8 + 48, 'ascii');
  const big = Buffer.from(Array.from({ length: 4097 }, (_, i) => (i * 17 + (i >> 6)) & 255));
  const cross = Buffer.concat([magic, member('first.o/', Buffer.alloc(440)),
    member('#1/' + longName.length, Buffer.concat([longName, big])),
    member('last.o/', short)]);
  const gnuName = 's'.repeat(61) + '.o';
  const gnuFirst = name + '/\n';
  const gnuTable = member('//', Buffer.from(gnuFirst + gnuName + '/\n'));
  const gnu = Buffer.concat([magic, member('/SYM64/', Buffer.alloc(8)), gnuTable,
    member('/0', short), member('/' + gnuFirst.length, long)]);
  const badOffset = Buffer.concat([magic, gnuTable, member('/1', short)]);
  const traversal = Buffer.concat([magic, member('../outside.o/', short)]);
  for (const [file, content] of [['native archive.a', valid], ['ar-empty.a', magic],
    ['ar-short.a', valid.subarray(0, valid.length - 1)], ['ar-over.a', overflow],
    ['ar-cross.a', cross], ['ar-pad.a', cross.subarray(0, cross.length - 1)],
    ['ar-gnu.a', gnu], ['ar-offset.a', badOffset], ['ar-path.a', traversal]]) {
    const path = join(scratch, file);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, file, path]);
  }
  const archive = '"/spool/native archive.a"';
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('write /spool/ar-hello.c int main(void) { puts("a.out still runs"); return 0; }', prompt);
    await command('cc /spool/ar-hello.c', 'bytes of 80286 code');
    await command('man ar | head -n 5', 'ar - list, print, or extract library archive members');
    await command(`ar t ${archive}`, `\r\nodd.o\r\n${name}\r\nempty.o\r\n`);
    await command('./a.out', '\r\na.out still runs\r\n');
    await command(`ar -t ${archive} "${name}"`, `\r\n${name}\r\n`);
    const empty = await command('ar t /spool/ar-empty.a', prompt);
    assert.equal(empty, 'ar t /spool/ar-empty.a\r\n' + prompt);
    for (const [selection, data] of [['', Buffer.concat([short, long])], ['"obj/odd.o"', short], [`"${name}"`, long]]) {
      const md5 = createHash('md5').update(data).digest('hex');
      await command(`ar p ${archive} ${selection} | md5`, `\r\n${md5}\r\n`);
    }
    await command(`ar p ${archive} missing.o`, 'ar: member not found');
    await command('echo $?', '\r\n1\r\n');
    await command('ar t /spool/ar-cross.a', `\r\nfirst.o\r\n${name}\r\nlast.o\r\n`);
    const multiblock = createHash('md5').update(big).digest('hex');
    await command(`ar p /spool/ar-cross.a "${name}" | md5`, `\r\n${multiblock}\r\n`);
    await command(`cat /spool/ar-cross.a | ar p - "${name}" | md5`, `\r\n${multiblock}\r\n`);
    await command('ar t /spool/ar-gnu.a', `\r\n${name}\r\n${gnuName}\r\n`);
    const gnuDigest = createHash('md5').update(long).digest('hex');
    await command(`ar p /spool/ar-gnu.a ${gnuName} | md5`, `\r\n${gnuDigest}\r\n`);
    for (const bad of ['ar-short.a', 'ar-over.a', 'ar-pad.a', 'ar-offset.a']) {
      await command(`ar t /spool/${bad}`, 'ar: incomplete or invalid archive');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('mkdir /spool/ar-dir && cd /spool/ar-dir', prompt);
    await command(`ar x ${archive}`, prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('md5 -q odd.o', createHash('md5').update(short).digest('hex'));
    await command(`md5 -q "${name}"`, createHash('md5').update(long).digest('hex'));
    await command('md5 -q empty.o', createHash('md5').digest('hex'));
    await command(`ar x ${archive} odd.o`, 'ar: cannot extract member');
    await command('md5 -q odd.o', createHash('md5').update(short).digest('hex'));
    await command(`rm "${name}"`, prompt);
    await command(`cat /spool/ar-cross.a | ar x - "${name}"`, prompt);
    await command(`md5 -q "${name}"`, multiblock);
    await command('ar x /spool/ar-pad.a last.o', 'ar: incomplete or invalid archive');
    await command('test ! -e last.o && echo unpublished', '\r\nunpublished\r\n');
    await command('ar x /spool/ar-path.a', 'ar: cannot extract member');
    await command('test ! -e /spool/outside.o && echo contained', '\r\ncontained\r\n');
    await command('ar x /spool/ar-cross.a last.o', prompt);
    await command('md5 -q last.o', createHash('md5').update(short).digest('hex'));
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/ar-write /usr/src/ports/extra/ar-write.c', 'cc: wrote /spool/ar-write');
    await command('export PATH=/spool:$PATH', prompt);
    await command(`ar -cq /spool/ar-new.a odd.o "${name}"`, prompt);
    await command('ar q /spool/ar-new.a last.o', prompt);
    await command('ar t /spool/ar-new.a', `\r\nodd.o\r\n${name}\r\nlast.o\r\n`);
    await command(`ar p /spool/ar-new.a "${name}" | md5`, `\r\n${multiblock}\r\n`);
    const original = await command('md5 -q /spool/ar-new.a', prompt);
    await command('ar q /spool/ar-new.a /spool/no-member', 'ar: cannot write archive');
    await command('echo $?', '\r\n1\r\n');
    assert.equal(await command('md5 -q /spool/ar-new.a', prompt), original);
    const truncated = await command('md5 -q /spool/ar-pad.a', prompt);
    await command('ar q /spool/ar-pad.a odd.o', 'ar: cannot write archive');
    await command('echo $?', '\r\n1\r\n');
    assert.equal(await command('md5 -q /spool/ar-pad.a', prompt), truncated);
  });
  writeFileSync(disk, clean);
  console.log('Passed: ar reads and extracts binary members, preserves existing files, and rejects truncated or invalid archives.');
  console.log('Passed: ar creates and appends binary archives, and preserves the original archive after a failed append.');
}

async function checkAssemblerWideData(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['wide-data.s', [
      'bits 16', 'org 0x100', '%define SMALL 42',
      'words dd 0x04c11db7, +0, -0, 4294967295, -2147483648',
      'wide dq 0X0123456789abcdef, 18446744073709551615',
      'dq -9223372036854775808, -1, words, SMALL, 0',
      'times SMALL/21 dd 0x89abcdef', 'times 3 dq -123456789012345',
      'times 2 dq end_of_data', 'times 0 dq 31', 'zeroes resq 2',
      'dd end_of_data-1, words+4', 'end_of_data:', 'db 0xa5', '',
    ].join('\n')],
    ['wide-dd-over.s', 'dd 4294967296\n'],
    ['wide-dd-neg.s', 'dd -2147483649\n'],
    ['wide-dq-over.s', 'dq 0x10000000000000000\n'],
    ['wide-dq-neg.s', 'dq -9223372036854775809\n'],
    ['wide-dd-empty.s', 'dd 0x, 4\n'],
    ['wide-dq-tail.s', 'dq 1,\n'],
    ['wide-times.s', 'times 2 dd 4294967296\n'],
  ];
  for (const [name, contents] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'wide-data-reference.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'wide-data.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -b -o wide-data.bin wide-data.s', 'as: wrote wide-data.bin');
    for (const [name] of sources.slice(1)) {
      await command('as -b -o wide-data.bin ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const output = await command('uuencode wide-data.bin DATA.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(output, 'DATA.BIN'), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: dd, dq, and resq match NASM for wide data, repeated values, and flat reservations.');
}

async function checkAssemblerAbsolute(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['absolute.s', [
      'bits 16', 'org 0x100', 'entry:',
      'dw globals, globals.index, end_vars, LENGTH, CAPACITY, IMAGE_BYTES',
      'FILE_POSITION equ $-entry', 'dw remote, remote.after, FILE_POSITION', 'db 0x5a', 'file_end:',
      'IMAGE_BYTES equ file_end-entry', 'absolute file_end',
      'globals resb 1', '.index resw 2', 'scratch resd 2', 'quad resq 2', 'end_vars:',
      'LENGTH equ end_vars-globals', 'CAPACITY equ $-globals+1',
      'absolute 0x800', 'remote resb 1', '.after:', '',
    ].join('\n')],
    ['abs-data.s', 'ret\nabsolute 0x200\ndb 1\n'],
    ['abs-code.s', 'ret\nabsolute 0x200\nnop\n'],
    ['abs-overflow.s', 'ret\nabsolute 0xffff\nspace resw 1\n'],
    ['abs-unknown.s', 'ret\nabsolute missing\nspace resw 1\n'],
  ];
  for (const [name, contents] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'absolute-reference.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'absolute.s')]);
  const image = readFileSync(expected);
  assert.equal(image.length, 19);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -b -o absolute.bin absolute.s', 'as: wrote absolute.bin');
    for (const [name] of sources.slice(1)) {
      await command('as -b -o absolute.bin ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const output = await command('uuencode absolute.bin ABSOLUTE.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(output, 'ABSOLUTE.BIN'), image);
  });
  writeFileSync(disk, clean);
  console.log('Passed: absolute reservations match NASM addresses without writing file bytes and preserve the target on failure.');
}

async function checkRawAssemblerSymbols(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'raw-symbols.s');
  const output = join(scratch, 'raw-symbols.bin');
  const routine = 'entry_point_for_machine';
  const tail = 'final_instruction_after_data';
  const origin = 'starting_address_of_the_program';
  const value = 'long_signature_for_the_program';
  const next = value + '2';
  const count = 'repeat_count_for_the_program';
  const prefix = [
    origin + ' equ 0x100', 'org ' + origin, value + ' equ 0xbeef',
    next + ' equ ' + value + ' + 1', count + ' equ 3',
    routine + ':', 'jmp short ' + routine + '.success', 'db 1',
    '.success:', 'jmp ' + tail,
  ];
  const labels = Array.from({ length: 590 }, (_, index) => 's' + index + ': db ' + (index & 255));
  const suffix = (last) => [tail + ':', `dw s${last}, ${value}`, 'dw ' + next + ', ' + tail, 'ret'];
  const maxRoutine = routine.padEnd(39, 'x');
  const maxValue = value.padEnd(47, 'x');
  const variants = [
    ['symbols-native', [...prefix, ...labels.slice(0, 270), ...suffix(269)]],
    ['symbols-small', [...prefix, ...labels.slice(0, 320), ...suffix(319)]],
    ['symbols-buffered', [...prefix, ...labels, ...suffix(589)]],
    ['symbols-stage', [...prefix, ...labels, 'times ' + count + ' db 0x91', 'times 768 db 0x91', ...suffix(589)]],
    ['symbols-max', [
      maxValue + ' equ 0xbeef', maxRoutine + ':', 'jmp short ' + maxRoutine + '.success',
      'db 1', '.success:', 'mov ax, ' + maxValue, 'ret',
    ]],
  ];
  const references = new Map();
  for (const [name, lines] of variants) {
    writeFileSync(source, lines.join('\n') + '\n');
    execFileSync('nasm', ['-f', 'bin', '-o', output, source]);
    references.set(name, readFileSync(output));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name + '.s', source]);
  }
  for (const [name, lines] of [
    ['symbols-overflow', [
      ...Array.from({ length: 136 }, (_, index) => 'f'.repeat(27) + String(index).padStart(4, '0') + ':'),
      'ret',
    ]],
    ['symbols-name-limit', ['f'.repeat(48) + ':', 'ret']],
    ['symbols-undefined', [...variants.at(-1)[1], 'dw unknown']],
  ]) {
    writeFileSync(source, lines.join('\n') + '\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name + '.s', source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    for (const name of references.keys()) {
      const raw = name === 'symbols-native' ? '' : ' -b';
      await command('as' + raw + ' -o /spool/' + name + '.bin /spool/' + name + '.s',
        'as: wrote /spool/' + name + '.bin');
    }
    await command('as -b -o /spool/symbols-stage.bin /spool/symbols-overflow.s', 'invalid instruction');
    await command('as -b -o /spool/symbols-stage.bin /spool/symbols-name-limit.s', 'invalid instruction');
    await command('as -b -o /spool/symbols-stage.bin /spool/symbols-undefined.s', 'invalid instruction');
  });
  for (const [name, reference] of references) {
    const exported = join(scratch, name + '.bin');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, name + '.bin', exported]);
    const binary = readFileSync(exported);
    if (name === 'symbols-native') {
      assert.equal(binary.readUInt16LE(0), 0x286c);
      assert.equal(binary.readUInt16LE(2), reference.length);
      assert.deepEqual(binary.subarray(8), reference);
    } else {
      assert.deepEqual(binary, reference);
    }
  }
  writeFileSync(disk, clean);
  console.log('Passed: native and raw assembler symbol tables with over 270 and 590 entries match NASM, and failures preserve the target.');
}

async function checkDosAssembler(serial) {
  const clean = readFileSync(disk);
  const [program, red] = await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('make -f /usr/src/ports/Makefile.cf dosdemo', 'as: wrote /spool/pmdemo.com');
    await command('echo $?', '\r\n0\r\n');
    const output = await command('uuencode /spool/pmdemo.com PMDEMO.COM', '\r\nend\r\n');
    await command('as -DPM_ATTR=0x4f -b -o /spool/pmred.com /usr/src/ports/pmdos.s', 'as: wrote /spool/pmred.com');
    await command('as -DPM_ATTR=0x100 -b -o /spool/pmred.com /usr/src/ports/pmdos.s', 'invalid instruction');
    const alternate = await command('uuencode /spool/pmred.com PMRED.COM', '\r\nend\r\n');
    return [decodeUu(output, 'PMDEMO.COM'), decodeUu(alternate, 'PMRED.COM')];
  });
  writeFileSync(disk, clean);
  const expected = join(scratch, 'pmdemo-reference.com');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, 'ports/pmdos.s']);
  assert.deepEqual(program, readFileSync(expected));
  execFileSync('nasm', ['-DPM_ATTR=0x4f', '-f', 'bin', '-o', expected, 'ports/pmdos.s']);
  assert.deepEqual(red, readFileSync(expected));
  assert.notDeepEqual(red, program);
  const dosbox = process.env.BSD286_BOOT_DOSBOX;
  if (dosbox) {
    writeFileSync(join(scratch, 'PMDEMO.COM'), program);
    expectDosBox286(dosbox, 'pmdemo', ['mount c "' + scratch + '"', 'c:', 'PMDEMO.COM'],
      '286BSD guest-built DOS protected mode');
    writeFileSync('build/PMDEMO.COM', program);
    console.log('Passed: the guest-built DOS COM enters protected mode and writes to COM1 on a 286.');
  }
}

async function checkCfAssembler(serial) {
  const clean = readFileSync(disk);
  const sector = await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('make -f /usr/src/ports/Makefile.cf cfloader', 'as: wrote /spool/cfmbr.bin');
    await command('echo $?', '\r\n0\r\n');
    const output = await command('uuencode /spool/cfmbr.bin CFMBR.BIN', '\r\nend\r\n');
    return decodeUu(output, 'CFMBR.BIN');
  });
  assert.deepEqual(sector, readFileSync(mbr));

  // Use the guest's boot code with the existing partition table.
  const rebuilt = Buffer.from(clean);
  sector.copy(rebuilt, 0, 0, 446);
  writeFileSync(disk, rebuilt);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect('rootfs: CF partition, read-only files loaded on demand');
    await command('cat /etc/fstab', 'cfroot');
  });
  writeFileSync(disk, clean);
  console.log('Passed: the native assembler rebuilds the CF boot sector byte for byte and QEMU boots it.');
}

async function checkFloppyAssembler(serial) {
  const clean = readFileSync(disk);
  const kernel = readFileSync('build/286AT.COM');
  const formats = [
    { image: 'boot-at-test.img', size: 1440, sectorsPerTrack: 18, options: '' },
    { image: 'boot-at-1200.img', size: 1200, sectorsPerTrack: 15, options: '-DFLOPPY_1200=1 ' },
  ];
  const floppyEnd = 1 + Math.ceil(kernel.length / sectorBytes);
  const largestKernel = join(scratch, 'floppy-largest.com');
  const largestFloppy = join(scratch, 'floppy-largest.img');
  const padded = Buffer.alloc(127 * sectorBytes);
  assert.ok(kernel.length <= padded.length);
  kernel.copy(padded);
  writeFileSync(largestKernel, padded);
  execFileSync('nasm', ['-f', 'bin', '-DCOM_PAYLOAD="' + largestKernel + '"',
    '-o', largestFloppy, 'src/boot-test.asm']);
  const rebuilt = await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    const assemble = (end, options = '') => 'as ' + options + '-DFLOPPY_END=' + end +
      ' -b -o /spool/floppy.bin /usr/src/sys/kern/boot-test.asm';
    await command(assemble(128), 'as: wrote /spool/floppy.bin');
    const large = await command('uuencode /spool/floppy.bin FLOPPY', '\r\nend\r\n');
    assert.deepEqual(decodeUu(large, 'FLOPPY'), readFileSync(largestFloppy).subarray(0, sectorBytes));
    const sectors = [];
    for (const { options } of formats) {
      await command(assemble(floppyEnd, options), 'as: wrote /spool/floppy.bin');
      await command(assemble(129, options), 'FLOPPY_END must be between 2 and 128');
      const output = await command('uuencode /spool/floppy.bin FLOPPY', '\r\nend\r\n');
      sectors.push(decodeUu(output, 'FLOPPY'));
    }
    return sectors;
  });
  writeFileSync(disk, clean);
  const dosbox = process.env.BSD286_BOOT_DOSBOX;
  for (const [index, { image, size, sectorsPerTrack }] of formats.entries()) {
    const floppy = readFileSync(join('build', image));
    assert.equal(floppy.length, size * 1024);
    assert.deepEqual(rebuilt[index], floppy.subarray(0, sectorBytes));
    rebuilt[index].copy(floppy);
    const name = 'guest-floppy-' + size;
    const boot = join(scratch, name + '.img');
    writeFileSync(boot, floppy);
    await withGuest([...serial, '-boot', 'a', '-drive',
      'file=' + boot + ',if=floppy,format=raw,readonly=on'], async (_guest, expect, command) => {
      await expect(prompt);
      await command('uname -m', '\r\ni286\r\n');
    });
    console.log('Passed: the guest rebuilds the ' + size + ' KiB floppy loader and QEMU boots it.');
    if (dosbox) {
      const mount = 'imgmount a "' + boot + '" -t floppy -size 512,' + sectorsPerTrack + ',2,80';
      expectDosBox286(dosbox, name, [mount, 'boot -l a'], prompt);
      console.log('Passed: the ' + size + ' KiB floppy boots on the DOSBox-X 286 CPU.');
    }
  }
}

async function checkAssemblerIncludes(serial) {
  const clean = readFileSync(disk);
  const binary = join(scratch, 'binary piece.bin');
  const small = join(scratch, 'part-last.bin');
  const source = join(scratch, 'compose.s');
  const expected = join(scratch, 'compose.bin');
  writeFileSync(binary, Buffer.from(Array.from({ length: 2800 }, (_, index) => (index * 29) & 255)));
  writeFileSync(small, Buffer.of(1, 0, 2, 255, 0));
  for (const file of [binary, small]) {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, file.split('/').at(-1), file]);
  }
  const labels = Array.from({ length: 81 }, (_, index) => 'label' + index + ':');
  const program = ['START equ 1047', 'entry:', 'jmp finish', 'payload:', ...labels,
    'incbin "FIRST", START - 24, 1201', 'incbin "LAST"',
    'incbin "FIRST", 2798', 'incbin "FIRST", 2801, 8',
    'incbin "LAST", 1, 99', 'incbin "LAST", 0, 0', 'dw label80, finish',
    'finish:', 'mov ax, 81', 'ret', ''].join('\n');
  writeFileSync(source, program.replaceAll('FIRST', binary).replaceAll('LAST', small));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  writeFileSync(source, program.replaceAll('FIRST', '/spool/binary piece.bin').replaceAll('LAST', '/root/part-last.bin'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'compose.s', source]);
  writeFileSync(binary, Buffer.alloc(3073));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'oversize.bin', binary]);
  writeFileSync(source, 'incbin "/spool/oversize.bin"\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-incbin.s', source]);
  writeFileSync(source, 'incbin "/spool/binary piece.bin", 512,\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-extent.s', source]);
  const longLabels = Array.from({ length: 114 }, (_, index) => 'cap_label_' + String(index).padStart(5, '0') + ':');
  writeFileSync(source, longLabels.concat('ret', '').join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'many-labels.s', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cp /spool/part-last.bin /root/part-last.bin', prompt);
    await command('as -o /spool/composed /spool/compose.s', 'as: wrote /spool/composed');
    await command('as -o /spool/composed /spool/bad-incbin.s', 'invalid instruction');
    await command('as -o /spool/composed /spool/bad-extent.s', 'invalid instruction');
    await command('as -o /spool/composed /spool/many-labels.s', 'invalid instruction');
    const image = await command('uuencode /spool/composed COMPOSE', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'COMPOSE').subarray(8), readFileSync(expected));
    await command('as -b -o /spool/composed.bin /spool/compose.s', 'as: wrote /spool/composed.bin');
    const raw = await command('uuencode /spool/composed.bin RAW', '\r\nend\r\n');
    assert.deepEqual(decodeUu(raw, 'RAW'), readFileSync(expected));
    await command('as -O -b -o /spool/composed.bin /spool/compose.s', 'as: wrote /spool/composed.bin');
    const relaxed = await command('uuencode /spool/composed.bin RELAXED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(relaxed, 'RELAXED'), readFileSync(expected));
    await command('/spool/composed', prompt);
    await command('echo $?', '\r\n81\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: incbin links whole files and slices from CF and RAM, matching NASM and preserving the target on failure.');
}

async function checkAssemblerSourceIncludes(serial) {
  const clean = readFileSync(disk);
  const entry = 'entry:\ncall helper\nret\n';
  const boundary = ';' + 'x'.repeat(507 - entry.length) + '\n';
  const sources = [
    ['include.s', entry + boundary + '%include "wide include.inc" ; body\n' +
      '%include "short.inc"\ndw 0xa55a'],
    ['wide include.inc', '; padding after the source line\n'.repeat(512) +
      '\t%include "constants.inc"\nhelper:\nmov ax, STATUS\nret\n'],
    ['constants.inc', 'STATUS equ 143'],
    ['short.inc', 'db 0x2a\n'],
    ['missing-include.s', '%include "not-present.inc"\nret\n'],
    ['cycle.inc', '%include "cycle.inc"\n'],
    ['many-includes.s', '%define BODY "short.inc"\n' + '%include BODY\n'.repeat(260) + 'ret\n'],
    ['include-path.s', '%include "value.inc"\nmov ax, STATUS\nadd ax, OFFSET\nret\nincbin "value.dat"\n'],
  ];
  for (let level = 0; level <= 9; level++) {
    const content = level === 9 ? 'mov ax, 144\nret\n' : `%include "level${level + 1}.s"\n`;
    sources.push([`level${level}.s`, content]);
  }
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'include-out.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, 'include.s'], { cwd: scratch });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o included include.s', 'as: wrote included');
    for (const name of ['missing-include.s', 'cycle.inc', 'level0.s']) {
      await command('as -o included ' + name, 'as: invalid include or include limit reached');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode included INCLUDED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'INCLUDED').subarray(8), readFileSync(expected));
    await command('./included', prompt);
    await command('echo $?', '\r\n143\r\n');
    await command('as -o included level1.s', 'as: wrote included');
    await command('./included', prompt);
    await command('echo $?', '\r\n144\r\n');
    await command('as -b -o /spool/many.bin many-includes.s', 'as: wrote /spool/many.bin');
    const repeated = await command('uuencode many.bin MANY', '\r\nend\r\n');
    assert.deepEqual(decodeUu(repeated, 'MANY'), Buffer.concat([Buffer.alloc(260, 0x2a), Buffer.of(0xc3)]));
    await command('mkdir -p "lib first" lib2', prompt);
    await command(`echo 'STATUS equ 44' > 'lib first/value.inc'`, prompt);
    await command(`echo 'STATUS equ 20' > lib2/value.inc`, prompt);
    await command(`echo -n one > 'lib first/value.dat'`, prompt);
    await command('echo -n two > lib2/value.dat', prompt);
    await command('as -Ilost -I "lib first/" -DOFFSET=9 -Ilib2 -o search include-path.s', 'as: wrote search');
    await command('./search', prompt);
    await command('echo $?', '\r\n53\r\n');
    const first = await command('uuencode search SEARCH', '\r\nend\r\n');
    assert.equal(decodeUu(first, 'SEARCH').subarray(-3).toString(), 'one');
    await command('as -DOFFSET=2 -Ilib2 -I"lib first" -o search include-path.s', 'as: wrote search');
    await command('./search', prompt);
    await command('echo $?', '\r\n22\r\n');
    const second = await command('uuencode search SEARCH', '\r\nend\r\n');
    assert.equal(decodeUu(second, 'SEARCH').subarray(-3).toString(), 'two');
    await command('as -DOFFSET=1 -o search include-path.s', 'as: invalid include or include limit reached');
    await command('as -Ione -Itwo -Ithree -Ifour -Ifive -o search include-path.s', 'usage: as');
    await command('write value.inc STATUS equ 100', prompt);
    await command('as -Ilib2 -DOFFSET=2 -o search include-path.s', 'as: wrote search');
    await command('./search', prompt);
    await command('echo $?', '\r\n102\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: %include handles 260 sequential includes and eight nested levels, resumes split lines, and preserves the target on missing or cyclic input.');
  console.log('Passed: as -I finds source and binary includes in quoted paths, gives the working directory precedence, and resets on each command.');
}

async function checkAssemblerConditionals(serial) {
  const clean = readFileSync(disk);
  const sources = new Map([
    ['conditional.s', [
      '%define\tDEBUG', '%define STATUS 1', 'entry:', '%ifdef DEBUG',
      '%include "conditional.inc"', '%elifdef DEBUG', 'invalid taken branch', '%endif',
      '%ifndef DEBUG', 'invalid first branch', '%elifdef DEBUG', 'nop',
      '%elifndef ABSENT', 'invalid already selected branch', '%endif',
      '%ifdef ABSENT', 'invalid first branch', '%elifdef ABSENT', 'invalid undefined branch',
      '%elifndef ABSENT', 'nop', '%else', 'invalid fallback', '%endif',
      ...Array(16).fill('%ifdef DEBUG'),
      'mov ax, STATUS+1', ...Array(16).fill('%endif'),
      'ret', '%ifndef SKIP', 'dw STATUS', '%endif', '',
    ].join('\n')],
    ['conditional.inc', [
      '%ifndef STATUS', '%define STATUS 0', '%include "nonexistent.inc"',
      '%ifdef DEBUG', 'invalid nested branch', '%else', 'other invalid branch', '%endif',
      '%else', '%define STATUS 142', '%endif',
      '%ifdef status', 'case-sensitive name matched', '%endif', '',
    ].join('\n')],
    ['pp-unclosed.s', 'ret\n%ifndef SKIP\ndb 42\n'],
    ['pp-double-else.s', '%ifdef SKIP\n%else\nret\n%else\n%endif\n'],
    ['pp-bad-elif.s', '%ifdef SKIP\n%else\nret\n%elifdef SKIP\n%endif\n'],
    ['pp-bad-name.s', '%define 9oops 1\nret\n'],
    ['pp-over-nest.s', '%ifndef SKIP\n'.repeat(17) + 'ret\n' + '%endif\n'.repeat(17)],
    ['pp-reset.s', '%ifdef DEBUG\ninvalid instruction\n%endif\nmov ax, 7\nret\n'],
  ]);
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'conditional.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, 'conditional.s'], { cwd: scratch });
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o conditional conditional.s', 'as: wrote conditional');
    await command('./conditional', prompt);
    await command('echo $?', '\r\n143\r\n');
    for (const name of [...sources.keys()].slice(2, -1)) {
      await command('as -o conditional ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode conditional CONDITIONAL', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'CONDITIONAL').subarray(8), readFileSync(expected));
    await command('as -o conditional pp-reset.s', 'as: wrote conditional');
    await command('./conditional', prompt);
    await command('echo $?', '\r\n7\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler conditionals match NASM across source includes and preserve the target on malformed directives.');
}

async function checkAssemblerDefinitions(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'configure.s');
  const invalid = join(scratch, 'elif-after-else.s');
  const guard = join(scratch, 'configuration-guard.s');
  writeFileSync(source, [
    '%ifdef FEATURE', '%if DEFAULT', 'mov ax, DEFAULT', '%endif',
    '%if MODE = 0x8000', 'add ax, 40', '%elif MODE < 0x8000', 'add ax, 16',
    '%else', 'add ax, 8', '%endif', '%define MODE 2',
    '%if MODE >= 3', 'add ax, 2', '%elif MODE != 2', 'add ax, 4',
    '%elif MODE <= 2', 'add ax, 1', '%elif MODE == 2', 'unexpected second branch',
    '%else', 'unexpected else', '%endif', '%else', 'mov ax, 17', '%endif', 'ret', '',
  ].join('\n'));
  writeFileSync(invalid, '%if 0\n%else\nret\n%elif 1\nret\n%endif\n');
  writeFileSync(guard, [
    '%ifdef BLOCKED', '%error This build requires BLOCKED to be unset', '%endif',
    '%if 0', '%error Indefinitely skipped message', '%endif', 'mov ax, STATUS', 'ret', '',
  ].join('\n'));
  for (const path of [source, invalid, guard]) {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, path.split('/').at(-1), path]);
  }
  const options = ['-DFEATURE', '-DDEFAULT=1', '-DMODE=0x8000'];
  const expected = join(scratch, 'configure.bin');
  // Keep NASM's accumulator-immediate form for matching instruction bytes.
  execFileSync('nasm', [...options, '-O0', '-f', 'bin', '-o', expected, source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as ' + options.join(' ') + ' -o configured configure.s', 'as: wrote configured');
    await command('./configured', prompt);
    await command('echo $?', '\r\n42\r\n');
    for (const option of ['-D', '-DFEATURE=', '-DDEFAULT=0x10000', '-D9bad=1']) {
      await command('as ' + option + ' -o configured configure.s', 'as: invalid -D definition');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('as -o configured elif-after-else.s', 'invalid instruction');
    await command('as -DSTATUS=42 -DBLOCKED -o configured configuration-guard.s',
      'as: %error This build requires BLOCKED to be unset');
    await command('echo $?', '\r\n1\r\n');
    const image = await command('uuencode configured CONFIGURED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'CONFIGURED').subarray(8), readFileSync(expected));
    await command('as -DBLOCKED -UMISSING -UBLOCKED -DSTATUS=42 -o guarded configuration-guard.s', 'as: wrote guarded');
    await command('./guarded', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('as -UBLOCKED -DBLOCKED -DSTATUS=42 -o guarded configuration-guard.s', 'as: %error');
    await command('as -UBLOCKED=1 -o guarded configuration-guard.s', 'usage: as');
    await command('as -DFEATURE -DDEFAULT=1 -DMODE=2 -o configured configure.s', 'as: wrote configured');
    await command('./configured', prompt);
    await command('echo $?', '\r\n18\r\n');
    await command('as -o configured configure.s', 'as: wrote configured');
    await command('./configured', prompt);
    await command('echo $?', '\r\n17\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler -D and numeric conditionals match NASM, replay on both passes, and reject malformed definitions.');
  console.log('Passed: assembler -U removes definitions in command order, and active %error preserves an existing output.');
}

async function checkAssemblerDefinitionCapacity(serial) {
  const clean = readFileSync(disk);
  const numbers = Array.from({ length: 130 }, (_, index) => `%define N${index} ${index + 7}`);
  const strings = Array.from({ length: 42 }, (_, index) => `%define T${index} "word${index}"`);
  const fullText = Array.from({ length: 16 }, (_, index) => '%define L' + index +
    ' "' + 'x'.repeat(45) + '"');
  const entries = numbers.concat(strings);
  const longName = 'DEFINITION_' + 'X'.repeat(20);
  const longOption = 'OPTION_' + 'Y'.repeat(24);
  const full = Array.from({ length: 36 }, (_, index) => '%define ' +
    ('A' + index).padEnd(31, '_') + ' ' + index);
  full.push('%define ' + 'B'.repeat(16) + ' 21', '%define ' + 'C'.repeat(12) + ' 41');
  const sources = [
    ['definitions.s', [...entries, '%define ' + longName + ' 19', '%include "def-data.inc"',
      '%undef N31', '%assign ' + longName + ' 20', '%assign BIGNUM ' + longName + '+' + longOption,
      '%ifdef N31', '%error removed definition is still present', '%endif',
      '%define N42 159', '%undef T12', '%define T5 "' + 'y'.repeat(75) + '"',
      '%define T17 49', 'dw N0, N42, N129, BIGNUM', 'db T5', 'db T0, T6, T17, T41']],
    ['def-data.inc', ['dw N6, N19, ' + longName, 'db T7']],
    ['exact-defs.s', [...full, '%undef ' + 'A1'.padEnd(31, '_'),
      '%define ' + 'B'.repeat(31) + ' 34', 'db ' + 'B'.repeat(31)]],
    ['definition-full.s', [...full, '%define EXTRA_BYTE 1', 'ret']],
    ['definition-long.s', ['%define ' + longName + 'Z 1', 'ret']],
    ['text-full.s', [...fullText, '%define TOO_MANY "extra"', 'ret']],
  ];
  for (const [name, lines] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, lines.join('\n') + '\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'definitions.bin');
  execFileSync('nasm', ['-D' + longOption + '=23', '-I', scratch + '/',
    '-f', 'bin', '-o', expected, join(scratch, 'definitions.s')]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cd /spool', prompt);
      await command('write keep-cc.c int main(void){return 38;}', prompt);
      await command('cc keep-cc.c', 'bytes of 80286 code');
      await command('as -D' + longOption + '=23 -b -o definitions.bin definitions.s', 'as: wrote definitions.bin');
      await command('as -b -o exact-defs.bin exact-defs.s', 'as: wrote exact-defs.bin');
      const exact = await command('uuencode exact-defs.bin EXACT', '\r\nend\r\n');
      assert.deepEqual(decodeUu(exact, 'EXACT'), Buffer.from([34]));
      for (const [name, message] of [
        ['definition-full.s', 'as: definition table full'],
        ['definition-long.s', 'invalid instruction'],
        ['text-full.s', 'as: definition text full'],
      ]) {
        const result = await command('as -b -o definitions.bin ' + name, message);
        if (name === 'definition-full.s') assert.ok(result.includes('\r\n%define EXTRA_BYTE 1\r\n'), result);
        await command('echo $?', '\r\n1\r\n');
      }
      const output = await command('uuencode definitions.bin DEFS', '\r\nend\r\n');
      assert.deepEqual(decodeUu(output, 'DEFS'), readFileSync(expected));
      await command('./a.out', prompt);
      await command('echo $?', '\r\n38\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: packed assembler definitions preserve 31-character names and 42 short text definitions, including after values move.');
  console.log('Passed: a full definition table and an overlong name preserve existing output and the previous C executable.');
}

async function checkAssemblerDiskDefinitions(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'as-large.s');
  const tooLarge = join(scratch, 'as-too-large.s');
  const expected = join(scratch, 'as-large.bin');
  const guard = join(scratch, 'as-guard.bin');
  const definitions = Array.from({ length: 2000 }, (_, index) =>
    `%define ITEM_${String(index).padStart(3, '0')} ${index}`);
  writeFileSync(source, [...definitions.slice(0, 510), '%assign ITEM_297 ITEM_297 + SEED',
    '%undef ITEM_288', '%ifdef ITEM_288', '%error stale value', '%endif',
    '%assign ITEM_288 42', '%undef ITEM_003', '%define ITEM_267 "disk and RAM"',
    '%if ITEM_301 != 301', '%error wrong value', '%endif',
    'dw ITEM_002, ITEM_071, ITEM_297, ITEM_288, ITEM_509', 'db ITEM_267',
    'times 6000 db 90', ''].join('\n'));
  writeFileSync(tooLarge, [...definitions, 'ret', ''].join('\n'));
  writeFileSync(guard, Buffer.alloc(2048, 0xa5));
  execFileSync('nasm', ['-DSEED=19', '-f', 'bin', '-o', expected, source]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'guard.bin', guard]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'as-large.s', source]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'as-too-large.s', tooLarge]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cd /spool', prompt);
      await command('write output.bin previous version', prompt);
      const baseline = await command('df /spool', prompt);
      const checksum = await command('cksum guard.bin', prompt);
      await command('as -DSEED=19 -L -b -o output.bin as-large.s', 'as: wrote output.bin');
      const assembled = await command('uuencode output.bin SPILL', '\r\nend\r\n');
      assert.deepEqual(decodeUu(assembled, 'SPILL'), readFileSync(expected));
      assert.equal(await command('df /spool', prompt), baseline);
      await command('as -L -b -o output.bin as-too-large.s', 'as: definition table full');
      assert.equal(await command('df /spool', prompt), baseline);
      await command('as -DSEED=19 -b -o output.bin as-large.s', 'as: definition table full');
      const previous = await command('uuencode output.bin SPILL', '\r\nend\r\n');
      assert.deepEqual(decodeUu(previous, 'SPILL'), readFileSync(expected));
      assert.equal(await command('cksum guard.bin', prompt), checksum);
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: as -L reads and changes 510 definitions across chained CF pages, stages output separately, and releases both extents on success and failure.');
}

async function checkAssemblerDiskLabels(serial) {
  const clean = readFileSync(disk);
  const names = Array.from({ length: 3000 }, (_, index) =>
    'a_global_test_identifier_' + String(index).padStart(4, '0'));
  const text = Array.from({ length: 17 }, (_, index) =>
    '%define TEXT_' + index + ' "' + String.fromCharCode(65 + index).repeat(70) + '"');
  const macros = Array.from({ length: 38 }, (_, index) =>
    ['%macro emit_' + index + ' 1', 'dw %1+' + index, '%endmacro']).flat();
  const sources = [
    ['labels.s', [
      ...text, '%define TEXT_12 "replacement"', '%undef TEXT_13', '%define TEXT_13 "new text"',
      ...macros, '%unmacro emit_5 1',
      '%macro emit_5 1', 'dw %1*2', '%endmacro',
      'org 256', 'dw ' + names.at(-1), 'dw ' + names[500],
      'dw sample.local, sample_value', '%include "a-labels.s"',
      '%include "b-labels.s"', '%include "c-labels.s"', 'sample:', '.local: db 73',
      '%if $-sample != 1', '%error wrong label distance', '%endif',
      'sample_value equ 12345', 'dw sample_value',
      'db TEXT_15', 'db TEXT_12', 'db TEXT_13', 'db TEXT_16',
      'emit_37 sample_value', 'emit_5 sample_value', 'emit_6 sample_value',
      'times 4096 db 0x90', '',
    ].join('\n')],
    ...[names.slice(0, 1000), names.slice(1000, 2000), names.slice(2000)].map((part, group) => [
      ['a-labels.s', 'b-labels.s', 'c-labels.s'][group],
      part.map((name, index) => name + ': db ' + (index % 256)).join('\n') + '\n',
    ]),
    ['dupe-labels.s', '%include "labels.s"\n' + names[500] + ': db 55\n'],
    ['label-forward-if.s', '%if $-later\n%endif\nlater: ret\n'],
  ];
  const expected = join(scratch, 'labels.bin');
  try {
    for (const [name, content] of sources) {
      const source = join(scratch, name);
      writeFileSync(source, content);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
    }
    execFileSync('nasm', ['-I', scratch + '/', '-f', 'bin', '-o', expected, join(scratch, 'labels.s')]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cd /spool', prompt);
      await command('write labels.bin guard', prompt);
      const before = await command('df /spool', prompt);
      await command('as -L -b -o labels.bin labels.s', 'as: wrote labels.bin');
      const assembled = await command('uuencode labels.bin LABELS', '\r\nend\r\n');
      assert.deepEqual(decodeUu(assembled, 'LABELS'), readFileSync(expected));
      assert.equal(await command('df /spool', prompt), before);
      await command('as -L -b -o labels.bin dupe-labels.s', 'invalid instruction');
      await command('as -L -b -o labels.bin label-forward-if.s', 'invalid instruction');
      assert.equal(await command('df /spool', prompt), before);
      const previous = await command('uuencode labels.bin LABELS', '\r\nend\r\n');
      assert.deepEqual(decodeUu(previous, 'LABELS'), readFileSync(expected));
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: 3,000 CF-backed labels span both work extents and match NASM, with workspace released after errors.');
}

async function checkAssemblerLongBranches(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'branches.s');
  const reference = join(scratch, 'branches-reference.s');
  const expected = join(scratch, 'branches-reference.bin');
  const branches = ['loop', 'loope', 'loopne', 'jcxz'];
  const prefix = ['bits 16', 'cpu 286', 'org 0x100', 'start: nop'];
  const suffix = ['close: times 160 db 0x90', 'distant:'];
  writeFileSync(source, [...prefix, 'jne distant',
    ...branches.map(name => name + ' distant'), 'je short close', 'jcxz short close',
    ...suffix, 'jne start', 'loop start', ''].join('\n'));
  writeFileSync(reference, [...prefix, 'je short first', 'jmp near distant', 'first:',
    ...branches.flatMap((name, index) => [
      name + ' taken_' + index, 'jmp short next_' + index, 'taken_' + index + ':',
      'jmp near distant', 'next_' + index + ':',
    ]), 'je short close', 'jcxz close', ...suffix,
    'je short last', 'jmp near start', 'last:', 'loop taken_back', 'jmp short done',
    'taken_back: jmp near start', 'done:', ''].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, reference]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'branches.s', source]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cd /spool', prompt);
      await command('as -L -b -o branches.bin branches.s', 'as: wrote branches.bin');
      const result = await command('uuencode branches.bin BRANCHES', '\r\nend\r\n');
      assert.deepEqual(decodeUu(result, 'BRANCHES'), readFileSync(expected));
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: as -L encodes forward and backward 286 branches and honors explicit short operands.');
}

async function checkAssemblerRelaxation(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'relax.s');
  const reference = join(scratch, 'relax-reference.s');
  const expected = join(scratch, 'relax-reference.bin');
  const bad = join(scratch, 'relax-short.s');
  // Stage a full sector before widening the first branch.
  const prefix = ['bits 16', 'cpu 286', 'org 0x100', 'times 544 db 144', 'start:'];
  const body = ['times 125 db 144', 'target: ret', 'times 769 db 144', 'distant:'];
  const tail = ['je short nearby', 'nearby: jcxz nearby', 'ret'];
  const arithmetic = ['mov word [bx], 5', 'add bx, 7', 'cmp word [bx-4], -128',
    'sub cx, strict word 3', 'imul ax, 7', 'imul bx, di, -128',
    'imul dx, word [0x1800], 127', 'imul ax, strict word 3', 'imul di, 128',
    'limit equ 4'];
  writeFileSync(source, [...prefix, 'jne target', 'jz distant', ...body, 'loop start',
    ...tail, 'jmp close', 'jmp near close', 'close: jmp start', ...arithmetic,
    'add bx, limit', 'imul si, limit', 'ret', ''].join('\n'));
  writeFileSync(reference, [...prefix, 'je short first', 'jmp near target', 'first:',
    'jne short second', 'jmp near distant', 'second:', ...body,
    'loop taken', 'jmp short done', 'taken: jmp near start', 'done:',
    ...tail, 'jmp short close', 'jmp near close', 'close: jmp near start', ...arithmetic,
    'add bx, strict word limit', 'imul si, strict word limit', 'ret', ''].join('\n'));
  writeFileSync(bad, 'times 544 db 0\njne short target\ntimes 256 db 0\ntarget: ret\n');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, reference]);
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'relax.s', source]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'relax-short.s', bad]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cd /spool', prompt);
      await command('as -O -b -o relax.bin relax.s', 'as: wrote relax.bin');
      const usage = await command('df /spool', prompt);
      await command('as -O -b -o relax.bin relax-short.s', 'invalid instruction');
      await command('as -O -o relax.bin relax.s', 'usage: as ');
      assert.equal(await command('df /spool', prompt), usage);
      const result = await command('uuencode relax.bin RELAX', '\r\nend\r\n');
      assert.deepEqual(decodeUu(result, 'RELAX'), readFileSync(expected));
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: as -O relaxes branches, compacts constant immediates, and preserves output on failure.');
}

const fullMacroName = index => 'long_macro_' + 'x'.repeat(18) + String(index).padStart(2, '0');

async function checkAssemblerBranchCapacity(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'many-branches.s');
  const tooMany = join(scratch, 'too-many-macros.s');
  const output = join(scratch, 'many-branches.bin');
  const expected = join(scratch, 'many-branches-nasm.bin');
  const macros = Array.from({ length: 60 }, (_, index) =>
    '%macro M' + index + ' 0\ndb ' + index + '\n%endmacro');
  writeFileSync(input, ['bits 16', 'cpu 286', ...macros,
    '%rep 4960', 'jmp $+2', '%endrep', 'M0', 'M17', 'M59',
    '%unmacro M17 0', '%macro replacement 0', 'db 75', '%endmacro', 'replacement', ''].join('\n'));
  const full = Array.from({ length: 40 }, (_, index) =>
    '%macro ' + fullMacroName(index) + ' 0\nnop\n%endmacro');
  writeFileSync(tooMany, full.join('\n') + '\n');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, input]);
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'many-branches.s', input]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'too-many-macros.s', tooMany]);
    await withGuest(serial, async (guest, expect, command) => {
      await expect(prompt);
      const assemble = 'as -p -O -b -o /spool/many-branches.bin /spool/many-branches.s';
      const progress = await command(assemble, 'as: wrote /spool/many-branches.bin');
      assert.match(progress, /as: layout pass\r\nas: processed another 2048 source lines/);
      assert.match(progress, /as: output pass\r\nas: processed another 2048 source lines/);
      await command(assemble, 'as: layout pass', false);
      guest.stdin.write('\x14');
      await expect('ttyv0 R', false);
      guest.stdin.write('\x03');
      await expect(prompt);
      await command('echo $?', '\r\n130\r\n');
      await command('write /spool/read-key.c int main(void){return getchar();}', prompt);
      await command('cc -o /spool/read-key /spool/read-key.c', 'cc: wrote /spool/read-key');
      await command('/spool/read-key', '/spool/read-key\r\n', false);
      guest.stdin.write('\x14');
      await expect(prompt);
      await command('echo $?', '\r\n20\r\n');
      const rejected = await command('as -O -b -o /spool/many-branches.bin /spool/too-many-macros.s',
        'as: definition table full at line');
      assert.ok(rejected.includes('\r\n%macro ' + fullMacroName(39) + ' 0\r\n'), rejected);
      await command('echo $?', '\r\n1\r\n');
    });
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'many-branches.bin', output]);
    assert.deepEqual(readFileSync(output), readFileSync(expected));
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: Ctrl-T reports an assembler pass, Ctrl-C preserves prior output, and native programs receive Ctrl-T as input.');
}

async function checkFstab(serial) {
  const clean = readFileSync(disk);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('write /tmp/fd original', prompt);
      await command('exec 9< /tmp/fd', prompt);
      await command('status=parent', prompt);
      await command('mount -a', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('read -u 9 saved', prompt);
      await command('echo "$status:$saved"', '\r\nparent:original\r\n');
      await command('exec 9<&-', prompt);
      await command('write /root/fstab rootfs / cfroot ro 1 1', prompt);
      await command('append /root/fstab tmp /tmp ramfs rw 0 0', prompt);
      await command('append /root/fstab skip /skip ufs rw,noauto', prompt);
      await command('append /root/fstab optional /missing ufs rw,failok', prompt);
      const optional = await command('mount -a', 'mount: optional on /missing failed (ufs)');
      assert.doesNotMatch(optional, /mount: skip/);
      await command('echo $?', '\r\n0\r\n');
      await command('append /root/fstab required /missing ufs rw', prompt);
      await command('mount -a', 'mount: required on /missing failed (ufs)');
      await command('echo $?', '\r\n1\r\n');
      await command('rm /root/fstab', prompt);
      await command('cat /etc/fstab', '/usr         usrfs');
      const mounts = await command('mount', 'srcfs on /usr/src (read-only)');
      assert.match(mounts, /\r\nusrfs on \/usr \(rw\)\r\n/);
      await command('mkdir /usr/work', prompt);
      await command('echo stored > /usr/work/bin', prompt);
      await command('cat /usr/work/bin', '\r\nstored\r\n');
      const entries = await command('ls -1 /usr', '\r\nwork\r\n');
      assert.match(entries, /\r\ninclude\r\n/);
      await command('find /usr -name bin -maxdepth 2', '/usr/work/bin');
      await command('df -k /usr/work/bin', 'usrfs');
      await command('test ! -w /usr/include && test -w /usr/work/bin && echo writable', '\r\nwritable\r\n');
    });
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cat /usr/work/bin', '\r\nstored\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: fstab reports required failures, preserves descriptors, and mounts writable /usr.');
}

async function checkNativeShell(serial) {
  const clean = readFileSync(disk);
  const stock = readFileSync(shell);
  const info = shellBinary(stock);
  const targets = [
    ['make.ovl', 'shell_build_overlay'],
    ['as-storage.ovl', 'shell_as_storage_overlay'],
    ['as.ovl', 'shell_assembler_overlay'],
    ['cc.ovl', 'shell_cc_overlay'],
    ['cc-lib.ovl', 'shell_cc_library_overlay'],
    ['files.ovl', 'shell_files_overlay'],
    ['editor.ovl', 'shell_editor_overlay'],
    ['filters.ovl', 'shell_filter_overlay'],
    ['admin.ovl', 'shell_admin_overlay'],
    ['language.ovl', 'shell_language_overlay'],
    ['pager.ovl', 'shell_pager_overlay'],
    ['pipeline.ovl', 'shell_pipeline_overlay'],
  ].map(([file, name]) => {
    const overlay = info.overlays.find(({ label }) => label === name);
    assert.ok(overlay, name);
    return { file, lba: overlay.lba, bytes: overlay.padded.subarray(0, info.values.get(name + '_size')) };
  });
  assert.deepEqual(targets.map(({ lba }) => lba).sort(), info.overlays.map(({ lba }) => lba).sort());
  targets.unshift({ file: 'shell.bin', lba: shellLba + 1, bytes: stock.subarray(0, info.bytes) });
  const entry = Buffer.from('entry\0\x34\x12', 'latin1');
  const filler = Buffer.from('filler\0\x01\0'.repeat(28), 'latin1');
  const buffered = Buffer.concat([filler, Buffer.from('x1\0\x34\x12', 'latin1')]);
  const symbolTables = [
    ['sym-cross-word.bin', sectorBytes - 7, entry, 'entry equ 4660'],
    ['sym-cross-footer.bin', sectorBytes - 10, entry, 'entry equ 4660'],
    ['sym-cross-buffer.bin', 0, buffered, 'x1 equ 4660'],
  ];
  try {
    for (const [file, offset, record] of symbolTables) {
      const footer = Buffer.alloc(4);
      footer.writeUInt16LE(offset);
      footer.writeUInt16LE(0x4d53, 2);
      const path = join(scratch, file);
      writeFileSync(path, Buffer.concat([Buffer.alloc(offset), record, footer]));
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, file, path]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      const result = await command('sh /usr/src/sys/kern/rebuild-shell.sh', prompt);
      assert.match(result, /as: wrote \/spool\/shell\.bin/);
      await command('echo $?', '\r\n0\r\n');
      await command('make -f /usr/src/sys/kern/Makefile.sh native-linked-kernel', 'as: wrote /spool/linked-kernel.com');
      await command('echo $?', '\r\n0\r\n');
      if (serverShell) {
        await command('make -f /usr/src/sys/kern/Makefile.sh native-admin-net', 'as: wrote /spool/admin-net.ovl');
        await command('echo $?', '\r\n0\r\n');
      }
      for (const [file, , , expected] of symbolTables) {
        await command(`/spool/symdefs /spool/${file}`, expected);
        await command('echo $?', '\r\n0\r\n');
      }
      await command('/spool/symdefs /spool/shell.bin', 'symdefs: cannot read symbol table');
      await command('echo $?', '\r\n1\r\n');
    }, 1200000);

    function checkLinkMap(file, prefix) {
      const definitions = join(scratch, file);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, file, definitions]);
      const actual = readFileSync(definitions, 'ascii').trim().split(/\r?\n/).map(line => {
        const match = line.match(/^(?:%define (\w+) |([\w.]+) equ )(-?\d+)$/);
        assert.ok(match, line);
        return `${match[1] ?? match[2]} ${Number(match[3]) & 0xffff}`;
      }).sort();
      const runtimeOrigin = info.imports.get(prefix + 'worker_image') ?? 0;
      const expected = [...info.imports].filter(([name]) => name.startsWith(prefix)).map(([label, address]) => {
        const name = label.slice(prefix.length);
        const origin = /^(lib|worker)_/.test(name) ? runtimeOrigin : 0;
        return `${name} ${(address - origin) & 0xffff}`;
      }).sort();
      assert.deepEqual(actual, expected, file);
    }
    checkLinkMap('cc-link.inc', 'compiler_');
    checkLinkMap('cc-library-link.inc', 'cc-library_');
    checkLinkMap('resident-link.inc', 'resident_');

    if (serverShell) {
      const server = shellBinary(readFileSync(serverShell));
      const admin = server.overlays.find(({ label }) => label === 'shell_admin_overlay');
      assert.ok(admin);
      const result = join(scratch, 'admin-net.ovl');
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'admin-net.ovl', result]);
      assert.deepEqual(readFileSync(result), admin.padded.subarray(0, server.values.get('shell_admin_overlay_size')));
    }

    const image = readFileSync(disk);
    for (const { file, lba, bytes } of targets) {
      const rebuiltFile = join(scratch, file);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, file, rebuiltFile]);
      const rebuilt = readFileSync(rebuiltFile);
      assert.deepEqual(rebuilt, bytes, file);
      const start = (image.readUInt32LE(454) + lba) * sectorBytes;
      assert.deepEqual(image.subarray(start, start + bytes.length), bytes, file);
    }
    const packed = join(scratch, 'rebuilt.img');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'pack', disk, packed]);
    assert.deepEqual(readFileSync(disk), image);
    writeFileSync(disk, readFileSync(packed));
    const input = join(scratch, 'native-cc-input');
    writeFileSync(input, 'a\tb\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'native-cc-input', input]);
    await withGuest(serial, async (guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('make -f /usr/src/sys/kern/Makefile.at native-runtime',
        'as: wrote /spool/runtime.bin');
      await command('echo $?', '\r\n0\r\n');
      await command('cc -o /spool/expand /usr/src/ports/extra/expand.c', 'cc: wrote /spool/expand');
      await command('/spool/expand -t 4 /spool/native-cc-input > /spool/expanded', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cp /spool/expanded /spool/expanded-copy', prompt);
      await command('touch -t 200002291318.58 /spool/expanded-copy', prompt);
      await command('ls -lT /spool/expanded-copy', 'Feb 29 13:18:58 2000 /spool/expanded-copy');
      await command('wc -c /spool/expanded-copy', '\r\n6 /spool/expanded-copy\r\n');
      const output = await command('uuencode /spool/expanded-copy EXPANDED', '\r\nend\r\n');
      assert.deepEqual(decodeUu(output, 'EXPANDED'), Buffer.from('a   b\n'));
      await command('ed /spool/expanded-copy', '* ', false);
      guest.stdin.write('$a\rnative editor\r.\rwq\r');
      await expect(prompt);
      await command('tail -n 1 /spool/expanded-copy', '\r\nnative editor\r\n');
      await command('strings -n 4 -- /spool/expanded-copy', '\r\nnative editor\r\n');
      await command('write /spool/strings-radix 0123456789abcdef', prompt);
      await command('append /spool/strings-radix native editor', prompt);
      await command('strings -8 -t x /spool/strings-radix', '\r\n12 native editor\r\n');
      await command('strings -to /spool/strings-radix', '\r\n22 native editor\r\n');
      await command('strings -o /spool/strings-radix', '\r\n18 native editor\r\n');
      const hash = createHash('md5').update('a\tb\n').digest('hex');
      await command('md5 -q /spool/native-cc-input', `\r\n${hash}\r\n`);
      await command('sh -c \'echo "${UNSET:-native shell}"\'', '\r\nnative shell\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: the guest rebuilds every workstation shell overlay, matches NASM, and boots them through the guest-built kernel.');
}

async function checkAssemblerRuntime(serial) {
  const clean = readFileSync(disk);
  const expected = join(scratch, 'runtime-reference.bin');
  execFileSync('nasm', ['-f', 'bin', '-I', 'src/', '-o', expected, 'src/assemble-runtime.s']);
  const ring = Buffer.from(Array.from({length: 256}, (_, byte) => byte));
  const input = Buffer.concat([ring, ring, ring.subarray(0, 90), Buffer.alloc(129, 0xff)]);
  const ringFile = join(scratch, 'packet-ring.bin');
  writeFileSync(ringFile, input);
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'packet-ring.bin', ringFile]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('make -f /usr/src/sys/kern/Makefile.at native-pack-runtime',
        'cc: wrote /spool/cfpack');
      await command('echo $?', '\r\n0\r\n');
      const result = await command('uuencode /spool/runtime.bin RUNTIME', '\r\nend\r\n');
      const runtime = decodeUu(result, 'RUNTIME');
      assert.deepEqual(runtime, readFileSync(expected));
      const archive = await command('uuencode /spool/runtime.pak PACKED', '\r\nend\r\n');
      checkCfPackets(decodeUu(archive, 'PACKED'), runtime);
      await command('cat /spool/packet-ring.bin | /spool/cfpack > /spool/ring.pak', prompt);
      await command('echo $?', '\r\n0\r\n');
      const ringArchive = await command('uuencode /spool/ring.pak PACKED', '\r\nend\r\n');
      checkCfPackets(decodeUu(ringArchive, 'PACKED'), input, 256);
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: native assembly and CF packet packing reproduce the worker startup image, extensions, and libc archive.');
}

function checkCfPackets(packed, source, matchDistance) {
  const decoded = [];
  let offset = 0;
  let found = false;
  assert.equal(packed.at(-1), 0);
  while (offset < packed.length - 1) {
    const control = packed[offset++];
    if (control > 0 && control < 32) {
      assert.ok(offset + control <= packed.length - 1);
      decoded.push(...packed.subarray(offset, offset + control));
      offset += control;
    } else {
      assert.ok(control >= 32 && control <= 63 && offset < packed.length - 1);
      const distance = packed[offset++] + 1;
      assert.ok(distance <= decoded.length);
      if (distance === matchDistance) found = true;
      for (let length = control - 32 + 3; length > 0; length--) {
        decoded.push(decoded[decoded.length - distance]);
      }
    }
  }
  assert.ok(packed.length < source.length);
  assert.deepEqual(Buffer.from(decoded), source);
  if (matchDistance) assert.ok(found, 'Missing a match at distance ' + matchDistance);
}

async function checkAssemblerAssignments(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'assign.s');
  const definitions = Array.from({ length: 40 }, (_, i) => '%assign F' + i + ' ' + (i + 1));
  const sources = [
    ['assign.s', [
      '%ifdef TOTAL', 'unexpected macro carried between passes', '%endif',
      ...definitions,
      '%undef F3', '%undef ABSENT', '%assign TOTAL F7 + F0 - 1',
      '%include "assign.inc"', '%ifdef F0', 'unexpected defined name', '%endif',
      '%if TOTAL + F2 - 1 = 19', 'mov ax, TOTAL', '%else', 'wrong sum', '%endif',
      '%assign RADIX 0o17+0b11+0x11+0D5',
      'ret', 'dw TOTAL, INSERT, F7, F31, RADIX, 0Q377, 0B1010', '',
    ].join('\n')],
    ['assign.inc', [
      '%if TOTAL - F6 = 2', 'wrong branch',
      '%elif TOTAL + 2 = F4 + 5', '%assign TOTAL TOTAL + F7 + 1',
      '%undef F0', '%assign INSERT F1 - 1', '%else', 'wrong arithmetic branch',
      '%endif', '',
    ].join('\n')],
    ['undefined-rhs.s', '%assign TOTAL TOTAL + 1\nret\n'],
    ['invalid-undef.s', '%undef NAME extra\nret\n'],
    ['bad-sum.s', '%assign NAME 2 +\nret\n'],
    ['bad-radix.s', '%assign NAME 0o8\nret\n'],
  ];
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'assign.bin');
  execFileSync('nasm', ['-I', scratch + '/', '-f', 'bin', '-o', expected, source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o totals assign.s', 'as: wrote totals');
    await command('./totals', prompt);
    await command('echo $?', '\r\n17\r\n');
    for (const [name] of sources.slice(2)) {
      await command('as -o totals ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode totals TOTALS', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'TOTALS').subarray(8), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler %assign and %undef update constants across includes and reuse space in the name table.');
}

async function checkAssemblerExpressionMacros(serial) {
  const clean = readFileSync(disk);
  const definitions = Array.from({ length: 16 }, (_, i) => `%define E${i} (BASE + ${i})`);
  const sources = [
    ['macro-expr.s', [
      ...definitions, '%define BASE 11', '%assign FIRST E0',
      '%undef E3', '%define FILL (E7 + 1)', '%define E4 (BASE + 40)',
      '%assign E5 6', '%define NEXT (E6)', '%define BASE 22',
      '%define LONG_SUM (E0+E1+E2+E4+E5+E6+E7+E8+E9+E10+E11+E12+E13+E14+E15)',
      '%if FILL = 30', 'mov ax, FILL+1', '%else', 'bad expression', '%endif',
      'ret', 'dw FIRST, E0, E4, E5, NEXT, E11, LONG_SUM', '',
    ].join('\n')],
    ['macro-bad.s', '%define A (4\nret\n'],
    ['macro-cycle.s', '%define A (B)\n%define B (A)\nmov ax, A\nret\n'],
  ];
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'macro-expr.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'macro-expr.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o macro-expr macro-expr.s', 'as: wrote macro-expr');
    await command('./macro-expr', prompt);
    await command('echo $?', '\r\n31\r\n');
    for (const [name] of sources.slice(1)) {
      await command('as -o macro-expr ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode macro-expr MACROEXPR', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'MACROEXPR').subarray(8), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler expression macros resolve at use, reuse slots on replacement or removal, and match NASM.');
}

async function checkAssemblerAliases(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['aliases.s', [
      '%define RESULT ax', '%define INS mov', '%define SLOT saved',
      '%define ADDEND VALUE', '%define VALUE 12',
      '%macro LOAD 1', 'INS RESULT, %1', '%endmacro', '%define CALL_LOAD LOAD',
      '%if ADDEND = 12', 'mov bx, SLOT', 'CALL_LOAD ADDEND', '%else', 'bad branch', '%endif',
      'ret', 'SLOT: dw ADDEND', 'db "SLOT INS"',
      '%undef SLOT', '%define SLOT second', 'SLOT: dw 15',
      '%define BANNER "AT ; CF"', '%define BANNER_ALIAS BANNER',
      'db BANNER_ALIAS, 0', "%define BANNER 'second'", 'db BANNER_ALIAS, 0',
      '%undef BANNER', '%define BANNER "last"', 'db BANNER_ALIAS, 0',
      '%define NEGATIVE -2', '%define POSITIVE +7', 'dw NEGATIVE, POSITIVE, CLI_VALUE', '',
    ].join('\n')],
    ['alias-cycle.s', '%define A B\n%define B A\nA ax, 7\nret\n'],
    ['alias-bad.s', '%define A bx cx\nret\n'],
    ['string-open.s', '%define A "unclosed\nret\n'],
    ['string-number.s', '%define A "words"\n%if A\nret\n%endif\n'],
  ];
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'aliases.bin');
  execFileSync('nasm', ['-DCLI_VALUE=-4', '-f', 'bin', '-o', expected, join(scratch, 'aliases.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -DCLI_VALUE=-4 -o aliases aliases.s', 'as: wrote aliases');
    await command('./aliases', prompt);
    await command('echo $?', '\r\n12\r\n');
    for (const [name] of sources.slice(1)) {
      await command('as -o aliases ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode aliases ALIASES', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'ALIASES').subarray(8), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler aliases match NASM for labels, macro calls, and operands, and preserve quoted bytes.');
  console.log('Passed: quoted macro values and signed source and command-line definitions match NASM.');
}

async function checkAssemblerRepeat(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['repeat.s', [
      '%define COUNT 3', '%assign VALUE 0x1234', '%rep COUNT + 1',
      ...Array(15).fill('; This body crosses a 512-byte source buffer on every pass.'),
      '%include "repeat-byte.inc"',
      '%if VALUE > 0x1233', 'dw VALUE', '%endif',
      '%assign VALUE VALUE+1', '%endrep',
      '%rep 0', 'unreachable instruction', '%rep 9', 'also unreachable',
      '%endrep', '%endrep', 'dw VALUE', '',
      '%assign OUTER 1', '%rep 2', '%rep OUTER', 'dw OUTER',
      '%rep 0', '%rep 3', 'unreachable nested instruction', '%endrep', '%endrep',
      '%include "repeat-inner.inc"', '%endrep',
      '%assign OUTER OUTER+1', '%endrep', '',
    ].join('\n')],
    ['repeat-byte.inc', 'db 0xa5\n'],
    ['repeat-inner.inc', '%rep 2\n%rep 1\ndb 0x5a\n%endrep\n%endrep\n'],
    ['rep-open.s', '%rep 3\ndb 1\n'],
    ['rep-skip-open.s', '%rep 0\ndb 1\n'],
    ['rep-close.s', '%endrep\ndb 1\n'],
    ['rep-nest.s', '%rep 1\n'.repeat(5) + 'db 3\n' + '%endrep\n'.repeat(5)],
    ['rep-if-open.s', '%rep 2\n%if 1\ndb 1\n%endrep\n%endif\n'],
    ['rep-negative.s', '%rep 0-1\ndb 1\n%endrep\n'],
    ['rep-include.s', '%include "rep-open.s"\n%endrep\n'],
    ['rep-foreign.s', '%rep 1\n%include "rep-close.s"\n%endrep\n'],
  ];
  for (const [name, contents] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'repeat.bin');
  execFileSync('nasm', ['-I', scratch + '/', '-f', 'bin', '-o', expected, join(scratch, 'repeat.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -b -o repeated repeat.s', 'as: wrote repeated');
    for (const [name] of sources.slice(3)) {
      const error = ['rep-open.s', 'rep-skip-open.s', 'rep-include.s'].includes(name) ?
        'as: unclosed %rep' : 'invalid instruction';
      await command('as -b -o repeated ' + name, error);
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode repeated REPEAT', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'REPEAT'), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: nested assembler %rep matches NASM across source blocks and includes, skips zero-count bodies, and preserves the target on errors.');
}

async function checkAssemblerFunctions(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['functions.s', [
      '%define CHANGE(x) EVAL(x)', '%define EVAL(value) (value+4)', '%define CALL_CHANGE(x) CHANGE(x)',
      '%define INNER(value) (value+4)',
      '%define TEXT(value) "value", value', '%define OFFSET(location) (location-entry)',
      '%define RAW(value) value', 'entry:', 'mov ax, CALL_CHANGE (INNER(1))', 'ret',
      'dw OFFSET(marker), (16/(marker-entry))', 'db TEXT(7), RAW("a,b"), EVAL((3+1))',
      'EVAL: dw 22', 'dw EVAL', 'marker: db 0', '',
    ].join('\n')],
    ['function-loop.s', '%define LOOP(x) LOOP(x)\nmov ax, LOOP(1)\nret\n'],
    ['function-args.s', '%define F(x) x\ndb F(1,2)\n'],
    ['function-many.s', '%define F(x,y) x\nret\n'],
    ['function-open.s', '%define F(x) x\ndb F((1+2)\n'],
    ['function-long.s', '%define F(x) x, x\ndb F("' + 'a'.repeat(60) + '")\n'],
    ['function-undefined.s', '%define ADDRESS(x) (x)\ndw ADDRESS(unknown)\n'],
  ];
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'functions.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'functions.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o functions functions.s', 'as: wrote functions');
    await command('./functions', prompt);
    await command('echo $?', '\r\n9\r\n');
    for (const [name] of sources.slice(1)) {
      await command('as -o functions ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode functions FUNCTIONS', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'FUNCTIONS').subarray(8), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: single-argument assembler macros, grouped operands, and forward references match NASM.');
}

async function checkAssemblerOperands(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['operands.s', [
      'org 511', '%define BASE 16', 'start:', 'mov ax, BASE*2 + (3 << 2) - 2',
      'jmp short finish+1', 'db 255', 'finish: inc ax', 'ret',
      'dw 0, $, $-$$, finish-start', 'times 2 dw $', 'dw 128/(marker-start)',
      'marker: dw -2+3*4, (3|8)^2, ~(0xffff^7)', 'jmp short $',
      'mov word [es:0x200+0x20*8], memory_target',
      'mov ax, [bp-2*3]', 'mov ax, [es:di+0x20*8]',
      'mov ax, [bx+(memory_target+4*2)]', 'mov ax, [si+(1<<7)]',
      "cmp byte [si], ';'", 'cmp word [si], "ab"', 'mov ax, "BA"',
      'PORT equ 0x60', 'in al, PORT+4', "in ax, 'A'", 'out (0x300 & 255), al', 'out PORT, ax',
      'in al, dx', 'in ax, dx', 'out dx, al', 'out dx, ax',
      'mov es, [bx+memory_target]', 'mov word [es:bp-2], cs', 'mov [di], ss',
      "EMPTY equ ''", 'PACKED equ "/B"',
      "%if ('ab' & 255) != 'a'", '%error wrong byte order', '%endif',
      'memory_target: dw EMPTY, PACKED', '',
    ].join('\n')],
    ['operand-undefined.s', 'mov ax, absent+4\nret\n'],
    ['operand-divzero.s', 'db 1\nmov ax, 1/(target-target)\ntarget: ret\n'],
    ['operand-broken.s', 'jmp short start+\nstart: ret\n'],
    ['operand-memory-divzero.s', 'mov ax, [bx+1/(target-target)]\ntarget: ret\n'],
    ['operand-memory-scale.s', 'mov ax, [bx*2]\nret\n'],
    ['operand-wide-character.s', "mov ax, 'abc'\nret\n"],
    ['operand-port-range.s', 'in al, 256\nret\n'],
    ['operand-port-register.s', 'out bx, ax\nret\n'],
    ['operand-seg-cs.s', 'mov cs, [si]\nret\n'],
    ['operand-seg-byte.s', 'mov byte [si], es\nret\n'],
    ['operand-seg-or.s', 'or [si], ds\nret\n'],
  ];
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'operands.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'operands.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o operands operands.s', 'as: wrote operands');
    await command('./operands', prompt);
    await command('echo $?', '\r\n42\r\n');
    for (const [name] of sources.slice(1)) {
      await command('as -o operands ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode operands OPERANDS', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'OPERANDS').subarray(8), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: operand expressions, I/O ports, segment moves, quoted constants, and line-relative data match NASM.');
}

async function checkAssemblerStrings(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['strlen.s', [
      '%define TEXT "a; b"', '%define ALIAS TEXT', '%strlen TEXT_SIZE ALIAS',
      '%strlen EMPTY_SIZE ""', '%if TEXT_SIZE != 4 || EMPTY_SIZE', '%error wrong length', '%endif',
      '%if 0', '%strlen deliberately-invalid', '%endif',
      'mov ax, (TEXT_SIZE+EMPTY_SIZE)', 'ret',
      '%macro string_field 1', '%strlen %%length %1', 'db %%length, %1', '%endmacro',
      "string_field 'three'", 'string_field "a,b"', 'string_field ""', '',
    ].join('\n')],
    ['strlen-missing.s', '%strlen SIZE MISSING\nret\n'],
    ['strlen-number.s', '%define VALUE 12\n%strlen SIZE VALUE\nret\n'],
    ['strlen-open.s', '%strlen SIZE "unclosed\nret\n'],
    ['strlen-extra.s', '%strlen SIZE "ok" other\nret\n'],
    ['defstr-long.s', '%defstr TOO_LONG ' + 'x'.repeat(46) + '\nret\n'],
  ];
  for (const [name, content] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, content);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'strlen.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'strlen.s')]);
  const stringified = join(scratch, 'defstr.s');
  const expectedStringified = join(scratch, 'defstr.bin');
  writeFileSync(stringified, [
    '%define PORT 23', '%define ALIAS PORT', '%assign MINIMUM -32768',
    '%defstr TCP_PORT ALIAS', '%defstr MIN_WORD MINIMUM', '%define USER root',
    '%defstr OWNER USER shell', '%defstr QUOTED "a; b"', '%defstr EMPTY',
    '%if 0', '%defstr deliberately-invalid', '%endif',
    '%defstr OWNER USER ttyv0', '%defstr INCLUDED extra.inc', '%include INCLUDED',
    'db TCP_PORT, 0, MIN_WORD, 0, OWNER, 0, QUOTED, 0, EMPTY, 0',
    '%macro name_field 1', '%defstr %%text %1', '%strlen %%size %%text',
    'db %%size, %%text', '%endmacro', 'name_field ttyv0', 'name_field at286', '',
  ].join('\n'));
  const extra = join(scratch, 'extra.inc');
  writeFileSync(extra, 'db "extra source", 0\n');
  execFileSync('nasm', ['-f', 'bin', '-o', expectedStringified, 'defstr.s'], { cwd: scratch });
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'defstr.s', stringified]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'extra.inc', extra]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o strlen strlen.s', 'as: wrote strlen');
    await command('./strlen', prompt);
    await command('echo $?', '\r\n4\r\n');
    for (const [name] of sources.slice(1)) {
      await command('as -o strlen ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode strlen STRLEN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'STRLEN').subarray(8), readFileSync(expected));
    await command('as -b -o defstr.bin defstr.s', 'as: wrote defstr.bin');
    const raw = await command('uuencode defstr.bin DEFSTR', '\r\nend\r\n');
    assert.deepEqual(decodeUu(raw, 'DEFSTR'), readFileSync(expectedStringified));
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler %strlen matches NASM for quoted and aliased strings and independent macro-local lengths.');
  console.log('Passed: assembler %defstr matches NASM for token text, decimal values, quoted text, macro-local names and generated include names.');
}

async function checkAssemblerMacros(serial) {
  const clean = readFileSync(disk);
  const nested = count => [...Array.from({ length: count }, (_, index) =>
    ['%macro D' + index + ' 0', index + 1 < count ? 'D' + (index + 1) : 'db 37',
      '%endmacro']).flat(), 'D0', ''].join('\n');
  const sources = [
    ['macros.s', [
      '%include "macro.inc"', '%macro emit_header 0',
      ...Array(12).fill('; Resume the macro body after reading the next source block.'),
      'emit_byte', '%rep 2', 'emit_word', '%endrep', '%endmacro',
      '%rep 2', 'emit_header', '%endrep',
      '%if 0', '%macro suppressed 0', 'unexpected instruction here', '%endmacro', '%endif',
      '%macro emit_pair 2', 'db %1, %2, %0', '%endmacro',
      '%macro wrap_value 1', 'emit_pair "%1", %1', '%endmacro',
      'emit_pair "a,b", 0x25', 'wrap_value 0x39',
      '%macro emit_jump 1', 'jmp short %%done', 'db %1', '%%done:', '%endmacro',
      'outside:', 'emit_jump 7', 'emit_jump 8', '.loop:', 'dw .loop, outside.loop',
      '%macro temp_a 0', 'db 0x13', '%endmacro', '%macro temp_b 0', 'db 0x57', '%endmacro',
      'temp_a', 'temp_b', '%unmacro temp_a 0', '%unmacro temp_b 0',
      '%unmacro emit_pair 1', 'emit_pair 6, 2', '%unmacro emit_pair 2',
      '%unmacro absent 0', '%macro emit_trip 1', 'db %1, %1, %1', '%endmacro', 'emit_trip 3',
      '%unmacro emit_trip 1', '%macro emit_nine 9', 'db %9,%1,%5,%0,%3',
      'emit_byte', 'db %4,%8,%2,%7,%6,%9', '%endmacro',
      'emit_nine 1,   2, "a,b", 4, 5, 6, 7, 8, "z"',
      '%unmacro emit_nine 9', '%macro record 2',
      '%{1}_start equ %2', '%1 %+ _size equ 2', 'db %{0}, "%{1}"',
      '%endmacro', 'record demo, 0x34', 'dw demo_start, demo_size',
      '%macro emit_opt 1-3 "a,b"', 'db %0, %1, %2', '%if %0 = 3',
      'db %3', '%endif', '%endmacro', 'emit_opt 1', 'emit_opt 2, 3',
      'emit_opt 4, 5, 6', '%unmacro emit_opt 1-3',
      '%macro zero_opt 0-1', 'db %0', '%if %0', 'db %1', '%endif',
      '%endmacro', 'zero_opt', 'zero_opt 0x71', '%unmacro zero_opt 0-1',
      '%macro emit_a_long_header_field_123456 1-2 8', 'db %1,%2', '%endmacro',
      'emit_a_long_header_field_123456 5', '%unmacro emit_a_long_header_field_123456 1-2',
      'db "' + 'x'.repeat(106) + '"',
      'dw 0x5aad', '',
    ].join('\n')],
    ['macro.inc', [
      '%macro emit_byte 0', 'db 0xa5', '%endmacro',
      '%macro emit_word 0', '%if 1', 'dw 0x286', '%endif', '%endmacro', '',
    ].join('\n')],
    ['macro-open.s', '%macro missing 0\ndb 1\n'],
    ['macro-arity.s', '%macro argument 10\ndb 1\n%endmacro\n'],
    ['macro-range.s', '%macro argument 3-2\ndb 1\n%endmacro\n'],
    ['macro-defaults.s', '%macro argument 1-3 2,3\ndb 1\n%endmacro\n'],
    ['macro-default-long.s', '%macro argument 1-2 "0123456789abcdef"\ndb 1\n%endmacro\n'],
    ['macro-range-short.s', '%macro argument 2-3 3\ndb %1\n%endmacro\nargument 1\n'],
    ['macro-close.s', '%endmacro\ndb 1\n'],
    ['macro-recur.s', '%macro recur 0\nrecur\n%endmacro\nrecur\n'],
    ['macro-if.s', '%macro unbalanced 0\n%if 0\ndb 1\n%endmacro\nunbalanced\n'],
    ['macro-short.s', '%macro pair 2\ndb %1, %2\n%endmacro\npair 7\n'],
    ['macro-empty.s', '%macro three 3\ndb %1, %2, %3\n%endmacro\nthree 5, , 4\n'],
    ['macro-long.s', '%macro one 1\ndb %1\n%endmacro\none 7, 8\n'],
    ['macro-badarg.s', '%macro one 1\ndb %2\n%endmacro\none 7\n'],
    ['macro-multidigit.s', '%macro nine 9\ndb %10\n%endmacro\nnine 1,2,3,4,5,6,7,8,9\n'],
    ['macro-capacity.s', Array.from({ length: 9 }, (_, i) => `%macro ${fullMacroName(i)} 0\ndb ${i}\n%endmacro\n`).join('')],
    ['macro-brace.s', '%macro one 1\ndb %{1\n%endmacro\none 7\n'],
    ['macro-join.s', '%macro one 1\ndb %1 %+\n%endmacro\none 7\n'],
    ['macro-overflow.s', '%macro one 1\ndb %1,%1\n%endmacro\none "' + 'x'.repeat(60) + '"\n'],
    ['macro-gone.s', '%macro gone 0\ndb 1\n%endmacro\n%unmacro gone 0\ngone\n'],
    ['macro-depth.s', nested(7)],
    ['macro-deep.s', nested(8)],
  ];
  for (const [name, contents] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'macros.bin');
  execFileSync('nasm', ['-I', scratch + '/', '-f', 'bin', '-o', expected, join(scratch, 'macros.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -b -o macros macros.s', 'as: wrote macros');
    for (const [name] of sources.slice(2)) {
      if (name === 'macro-depth.s') continue;
      const message = name === 'macro-open.s' ? 'as: unclosed %macro' :
        name === 'macro-capacity.s' ? 'as: definition table full at line 25' : 'invalid instruction';
      await command('as -b -o macros ' + name, message);
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode macros MACROS', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'MACROS'), readFileSync(expected));
    await command('as -b -o depth.bin macro-depth.s', 'as: wrote depth.bin');
    const depth = await command('uuencode depth.bin DEPTH', '\r\nend\r\n');
    assert.deepEqual(decodeUu(depth, 'DEPTH'), Buffer.from([37]));
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler macros match NASM with joined tokens, positional and optional arguments, local labels, and nested calls.');
}

async function checkAssemblerShifts(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'shifts.s');
  const expected = join(scratch, 'shifts.bin');
  writeFileSync(source, [
    'push bp', 'mov bp, sp', 'sub sp, strict byte 2',
    'mov bx, 0x8001', 'rol bx, 1', 'cmp bx, strict byte 3', 'jne failed',
    'ror bx, 1', 'clc', 'rcl bx, 1', 'rcr bx, 1',
    'sar bx, 1', 'cmp bx, strict word 0xc000', 'jne failed',
    'mov cx, 2', 'add cx, strict byte -128', 'cmp cx, strict byte -126', 'jne failed',
    'mov word [bp-2], strict word 10', 'sub word [bp-2], strict byte 1',
    'cmp word [bp-2], strict byte 9', 'jne failed',
    'mov ax, 41', 'add ax, strict byte 1', 'jmp short finish',
    'failed:', 'mov ax, 1', 'finish:', 'mov sp, bp', 'pop bp', 'ret',
    'ror ah, cl', 'rol dx, 7', 'rcl cl, 2', 'rcr ax, cl', 'sar dl, 1', '',
  ].join('\n'));
  execFileSync('nasm', ['-f', 'bin', '-o', expected, source]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'shifts.s', source]);
  const invalid = ['cmp bx, byte 128', 'sub word [bp-2], byte -129', 'mov ax, byte 2', 'rol ds, 1'];
  for (const [index, line] of invalid.entries()) {
    writeFileSync(source, line + '\nret\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'shift-bad-' + index + '.s', source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -o shifts shifts.s', 'as: wrote shifts');
    for (let index = 0; index < invalid.length; index++) {
      await command('as -o shifts shift-bad-' + index + '.s', 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('./shifts', prompt);
    await command('echo $?', '\r\n42\r\n');
    const image = await command('uuencode shifts SHIFTS', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'SHIFTS').subarray(8), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: native rotates, arithmetic shift and signed byte immediates match NASM and execute on the guest.');
}

async function checkAssemblerMath(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['math.s', [
      '%assign A 3 + 4 * 5', '%assign B (A-3) / (4+1)',
      '%assign C (B << 3 | 3) ^ 1', '%assign MASK (0x8000 >> 15) << 4 | 3',
      '%assign D ~(C & 7) & 15',
      '%if A % 5 = 3', '%assign Z -(-B) + !0 + +1', '%else', 'wrong remainder', '%endif',
      '%if 1 << 3 + 1 = 16', 'dw A, B, C, D, Z, MASK', '%endif',
      '%rep (Z/2) & 7', 'db 0x5a', '%endrep',
      'LIMIT equ (A + 1) * 2', 'OUTVAL equ LIMIT - 2',
      'whole:', '.step equ (OUTVAL >> 2) | 1', 'dw LIMIT, OUTVAL, whole.step',
      '%assign BOOL (0 || 2 && 4) + (3 ^^ 0)',
      '%if (BOOL == 2 && (2 | 4) == 6) && !(3 < 2)', 'db 0xa5',
      '%else', 'wrong conjunction', '%endif',
      '%if 1 ^^ 1 && 0', 'db 0x3c', '%else', 'wrong precedence', '%endif',
      '%if 3 <> 4 && 2 | 4 == 6', 'dw BOOL', '%endif',
      '%rep 1 && 5', 'db 0x5a', '%endrep',
      'times (1 == 1) db 0xca', 'DECISION equ 5 && 0 || 7', 'dw DECISION', '',
    ].join('\n')],
    ['math-zero.s', '%assign U 20/(4-4)\nret\n'],
    ['math-group.s', '%if 2*(3+4\nret\n%endif\n'],
    ['math-depth.s', '%assign V ' + '('.repeat(13) + '1' + ')'.repeat(13) + '\nret\n'],
    ['equ-divide.s', 'LIMIT equ 20 / (4 - 4)\nret\n'],
    ['equ-unknown.s', 'LIMIT equ MISSING + 5\nret\n'],
    ['math-logic.s', '%if 0 && 1/0\ndb 1\n%endif\n'],
  ];
  for (const [name, contents] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'math.bin');
  execFileSync('nasm', ['-f', 'bin', '-o', expected, join(scratch, 'math.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -b -o calculated math.s', 'as: wrote calculated');
    for (const [name] of sources.slice(1)) {
      await command('as -b -o calculated ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode calculated MATH', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'MATH'), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: assembler constant arithmetic, bitwise operations, and equ expressions match NASM and reject undefined names and invalid expressions.');
}

async function checkAssemblerLocalLabels(serial) {
  const clean = readFileSync(disk);
  const sources = [
    ['scope.s', [
      'bits 16', 'org 0x100', 'first: jmp short .done', '.loop: dw .done',
      '.done: call .loop', '.count equ $ - .loop', 'dw .count',
      'second: jmp short .done', '%include "scope.inc"',
      'dw .count, first.loop, first.count', 'ret', '',
    ].join('\n')],
    ['scope.inc', '.loop: dw .done\n.done: jnz .loop\n.count equ $ - .loop\n'],
    ['scope-dup.s', 'first:\n.loop: ret\n.loop: ret\n'],
    ['scope-missing.s', 'first:\n.done: ret\nsecond: jmp short .done\n'],
    ['scope-long.s', 'a'.repeat(46) + ':\n.x: ret\n'],
  ];
  for (const [name, contents] of sources) {
    const path = join(scratch, name);
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  const expected = join(scratch, 'scope.bin');
  execFileSync('nasm', ['-I', scratch + '/', '-f', 'bin', '-o', expected, join(scratch, 'scope.s')]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('as -b -o scoped scope.s', 'as: wrote scoped');
    for (const [name] of sources.slice(2)) {
      await command('as -b -o scoped ' + name, 'invalid instruction');
      await command('echo $?', '\r\n1\r\n');
    }
    const image = await command('uuencode scoped SCOPE', '\r\nend\r\n');
    assert.deepEqual(decodeUu(image, 'SCOPE'), readFileSync(expected));
  });
  writeFileSync(disk, clean);
  console.log('Passed: local assembler labels, inline instructions, and qualified references match NASM across an include.');
}

async function bootAssembledSector(sector, name, marker) {
  const boot = join(scratch, name + '.img');
  const floppy = Buffer.alloc(1440 * 1024);
  sector.copy(floppy);
  writeFileSync(boot, floppy);
  const guest = spawn(qemu, [
    '-machine', 'isapc', '-cpu', '486', '-m', '1M', '-boot', 'a', '-no-reboot',
    '-drive', 'file=' + boot + ',if=floppy,format=raw', '-display', 'none',
    '-monitor', 'none', '-serial', 'none', '-debugcon', 'stdio',
  ], { stdio: ['ignore', 'pipe', 'inherit'] });
  const closed = once(guest, 'close');
  let output = '';
  guest.stdout.setEncoding('ascii');
  guest.stdout.on('data', chunk => { output += chunk; });
  try {
    const deadline = Date.now() + 10000;
    while (!output.includes(marker) && guest.exitCode === null && Date.now() < deadline) await pause(20);
    assert.ok(output.includes(marker), name + ' did not execute: ' + JSON.stringify(output));
  } finally {
    guest.kill();
    await closed;
  }
  const dosbox = process.env.BSD286_BOOT_DOSBOX;
  if (name !== 'pmboot' || !dosbox) return;
  expectDosBox286(dosbox, name, ['imgmount a "' + boot + '" -t floppy', 'boot -l a'], marker);
  console.log('Passed: DOSBox-X with the 286 CPU enters protected mode and writes the guest-built message to COM1.');
}

function expectDosBox286(dosbox, name, commands, marker) {
  const serial = join(scratch, name + '-286.log');
  const trial = spawnSync(dosbox, [
    '-defaultconf', '-nogui', '-nomenu', '-fastlaunch', '-set', 'cputype=286',
    '-set', 'core=normal', '-set', 'cycles=fixed 18000', '-set', 'sbtype=none',
    '-set', 'mididevice=none', '-set', 'serial1=file file:' + serial,
    ...commands.flatMap((command) => ['-c', command]), '-time-limit', '12',
  ], { encoding: 'utf8', timeout: 25000, env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' } });
  assert.equal(trial.status, 0, trial.error?.message ?? trial.stderr);
  const output286 = readFileSync(serial, 'ascii');
  assert.ok(output286.includes(marker), '286 serial output: ' + JSON.stringify(output286));
}

async function checkNativeLibrary(serial) {
  const baseline = readFileSync(disk);
  const source = join(scratch, 'options.c');
  writeFileSync(source, [
    '#include <stdio.h>', '#include <unistd.h>',
    'int main(int argc, char **argv) {',
    '    int ch;',
    '    if (argc>1 && argv[1][1]==\'R\') {',
    '        optind=2;',
    '        if (getopt(argc, argv, "ab")!=\'a\') return 11;',
    '        optreset=1;',
    '        if (getopt(argc, argv, "ab")!=\'a\') return 12;',
    '        if (getopt(argc, argv, "ab")!=\'b\') return 13;',
    '        return optind;',
    '    }',
    '    if (argc>1 && argv[1][1]==\'Q\') {',
    '        optind=2;',
    '        ch=getopt(argc, argv, ":x:");',
    '        printf("%c:%c:%d\\n", ch, optopt, optind);',
    '        return 0;',
    '    }',
    '    while ((ch=getopt(argc, argv, "ab:o?"))!=-1) {',
    '        printf("%c", ch);',
    '        if (optarg) printf(":%s:%c", optarg, optarg[0]);',
    '        printf("\\n");',
    '    }',
    '    printf("index=%d\\n", optind);',
    '    if (optind<argc) printf("arg=%s\\n", argv[optind]);',
    '    return 0;',
    '}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'options.c', source]);
  writeFileSync(source, [
    '#include <stdio.h>', '#include <ctype.h>',
    'int main(void) {',
    '    int c, digit, upper, lower, space, hex, result;',
    '    for (c=0; c<256; c++) {',
    '        digit=(c>=\'0\' && c<=\'9\');',
    '        upper=(c>=\'A\' && c<=\'Z\');',
    '        lower=(c>=\'a\' && c<=\'z\');',
    '        space=(c==32 || (c>=9 && c<=13));',
    '        hex=(digit || (c>=\'A\' && c<=\'F\') || (c>=\'a\' && c<=\'f\'));',
    '        if (isdigit(c)!=digit || isupper(c)!=upper || islower(c)!=lower) return 1;',
    '        if (isalpha(c)!=(upper || lower) || isalnum(c)!=(upper || lower || digit)) return 2;',
    '        if (isspace(c)!=space || isxdigit(c)!=hex) return 3;',
    '        result=c; if (upper) result+=32;',
    '        if (tolower(c)!=result) return 4;',
    '        result=c; if (lower) result-=32;',
    '        if (toupper(c)!=result) return 5;',
    '    }',
    '    if (isalpha(EOF) || isdigit(EOF) || isspace(EOF)) return 6;',
    '    if (toupper(EOF)!=EOF || tolower(0x141)!=0x141) return 7;',
    '    printf("ASCII ctype verified: %c%c\\n", toupper(\'o\'), tolower(\'K\'));',
    '    return 0;',
    '}', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'ctype.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cc -o /spool/options /spool/options.c', 'cc: wrote /spool/options');
    await command('/spool/options -abone -o -- left -z', '\r\na\r\nb:one:o\r\no\r\nindex=4\r\narg=left\r\n');
    await command('/spool/options -b "two words" -?', '\r\nb:two words:t\r\n?\r\nindex=4\r\n');
    await command('/spool/options -xa operand', '\r\ngetopt: illegal option x\r\n?\r\na\r\nindex=2\r\narg=operand\r\n');
    await command('/spool/options -b', '\r\ngetopt: argument required for b\r\n?\r\nindex=2\r\n');
    await command('/spool/options -Q -x', '\r\n::x:3\r\n');
    await command('/spool/options -R -ab', prompt);
    await command('echo $?', '\r\n3\r\n');
    await command('/spool/options -', '\r\nindex=1\r\narg=-\r\n');
    await command('cc -o /spool/ctype /spool/ctype.c', 'cc: wrote /spool/ctype');
    await command('/spool/ctype', '\r\nASCII ctype verified: Ok\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('write /spool/call.c int main(void){char buf[4]; int off[2];', prompt);
    await command('append /spool/call.c if(lseek32(-1,off,0)!=-1) return 41;', prompt);
    await command('append /spool/call.c return strncmp(memcpy(buf,"286",4),"286",4);}', prompt);
    await command('cc -o /spool/fixed-call /spool/call.c', 'cc: wrote /spool/fixed-call');
    await command('/spool/fixed-call', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('write /spool/call.c int main(void){char buf[4]; return memcmp(buf,"x");}', prompt);
    await command('cc -o /spool/fixed-call /spool/call.c', 'cc: unsupported syntax or size');
    await command('echo $?', '\r\n1\r\n');
    await command('write /spool/call.c int main(void){char buf[4]; return strncmp(buf,"x",1,1);}', prompt);
    await command('cc -o /spool/fixed-call /spool/call.c', 'cc: unsupported syntax or size');
    await command('echo $?', '\r\n1\r\n');
    await command('/spool/fixed-call', prompt);
    await command('echo $?', '\r\n0\r\n');
  });
  writeFileSync(disk, baseline);
  console.log('Passed: native getopt parses grouped options, arguments, terminators and errors with per-run state.');
  console.log('Passed: native ctype classifications and case conversion cover every unsigned byte and EOF.');
  console.log('Passed: native builtin calls nest and reject missing or extra arguments without replacing output.');
}

async function checkExpand(serial) {
  const clean = readFileSync(disk);
  const fixture = join(scratch, 'tabs');
  const first = Buffer.from('A\t\0\xff\r\nabcd\b\tZ\n', 'latin1');
  const expanded = Buffer.from('A   \0\xff\r\nabcd\b Z\n', 'latin1');
  writeFileSync(fixture, first);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'tabs-one', fixture]);
  writeFileSync(fixture, 'q\t\n'.repeat(100));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'tabs-two', fixture]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/expand /usr/src/ports/extra/expand.c', 'cc: wrote /spool/expand');
    await command('/spool/expand -t 4 /spool/tabs-one /spool/tabs-two > /spool/expanded', prompt);
    const output = await command('uuencode /spool/expanded EXPANDED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(output, 'EXPANDED'), Buffer.concat([expanded, Buffer.from('q   \n'.repeat(100))]));
    await command('cat /spool/tabs-one | /spool/expand -t4 > /spool/expanded', prompt);
    const pipeline = await command('uuencode /spool/expanded EXPANDED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(pipeline, 'EXPANDED'), expanded);
    for (const options of ['-t 2,5', '-2,5']) {
      await command('/spool/expand ' + options + ' /spool/tabs-one > /spool/expanded', prompt);
      const result = await command('uuencode /spool/expanded EXPANDED', '\r\nend\r\n');
      assert.deepEqual(decodeUu(result, 'EXPANDED'), Buffer.from('A \0\xff\r\nabcd\b  Z\n', 'latin1'));
    }
    await command('/spool/expand -t 5,2 /spool/tabs-one', 'usage: expand');
    await command('echo $?', '\r\n2\r\n');
    await command('/spool/expand -t 32768', 'usage: expand');
    await command('echo $?', '\r\n2\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native expand uses getopt and ctype, converts tabs across buffered files and pipes, and preserves other bytes.');
}

async function checkUnexpand(serial) {
  const clean = readFileSync(disk);
  const fixture = join(scratch, 'tab-runs');
  const prefix = '0\n' + 'x'.repeat(125);
  const suffix = 'tail\r\nabcdefgh\b X\b\tZ\0\xff\r\n   ';
  const input = Buffer.from(prefix + '   X\r\n        lead      ' + suffix, 'latin1');
  const leading = Buffer.from(prefix + '   X\r\n\tlead      ' + suffix, 'latin1');
  const all = Buffer.from(prefix + '\tX\r\n\tlead\t  ' + suffix, 'latin1');
  writeFileSync(fixture, input);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'tab-runs', fixture]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/unexpand /usr/src/ports/extra/unexpand.c', 'cc: wrote /spool/unexpand');
    for (const [tool, expected] of [
      ['/spool/unexpand /spool/tab-runs', leading],
      ['cat /spool/tab-runs | /spool/unexpand -a -', all],
    ]) {
      await command(tool + ' > /spool/unexpanded', prompt);
      const output = await command('uuencode /spool/unexpanded UNEXPANDED', '\r\nend\r\n');
      assert.deepEqual(decodeUu(output, 'UNEXPANDED'), expected);
    }
    await command('/spool/unexpand -q', 'usage: unexpand');
    await command('echo $?', '\r\n2\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native unexpand converts leading or interior whitespace across reads and preserves CRLF, backspaces, and binary bytes.');
}

async function checkUudecode(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'uudecode-input');
  const bytes = Buffer.from(Array.from({ length: 4013 }, (_, i) => (i * 39) & 255));
  writeFileSync(input, bytes);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'uu-binary', input]);
  writeFileSync(input, 'preamble\nbegin 644 partial.bin\n#04)#\n!bad~\n`\nend\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'uu-bad', input]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/uudecode /usr/src/ports/extra/uudecode.c', 'cc: wrote /spool/uudecode');
    await command('cd /spool', prompt);
    await command('cp uu-binary "uu source"', prompt);
    const quoted = await command('uuencode "uu source" "remote file"', '\r\nend\r\n');
    assert.deepEqual(decodeUu(quoted, 'remote file'), bytes);
    await command('uuencode "uu source" ""', 'usage: uuencode');
    await command('echo $?', '\r\n1\r\n');
    await command('uuencode uu-binary ignored/decoded.bin > uu-text', prompt);
    await command('./uudecode uu-text', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('./uudecode uu-text', 'uudecode: cannot create output');
    await command('echo $?', '\r\n1\r\n');
    await command('cmp -s uu-binary decoded.bin', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cat uu-text | ./uudecode -p > uu-stdout', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cmp -s uu-binary uu-stdout', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('./uudecode -o "explicit name" < uu-text', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('wc -c "explicit name"', '\r\n' + bytes.length + ' explicit name\r\n');
    await command('./uudecode uu-bad', 'uudecode: invalid encoding or output error');
    await command('echo $?', '\r\n1\r\n');
    await command('cat partial.bin', 'No such file');
  });
  for (const name of ['decoded.bin', 'uu-stdout', 'explicit name']) {
    const output = join(scratch, 'uudecode-output-' + name);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, name, output]);
    assert.deepEqual(readFileSync(output), bytes);
  }
  writeFileSync(disk, clean);
  console.log('Passed: uuencode handles spaces in both the input path and the encoded name.');
  console.log('Passed: native uudecode streams binary files and pipelines, preserves existing output, and removes a malformed partial file.');
}

async function checkHexDump(serial) {
  const clean = readFileSync(disk);
  const input = join(scratch, 'hd-input');
  const bytes = Buffer.alloc(1537);
  bytes.set([0, 127, 128, 255, 32, 65]);
  bytes[1023] = 66;
  bytes[1536] = 90;
  writeFileSync(input, bytes);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'hd-input', input]);
  const octets = [0, 7, 8, 9, 10, 11, 12, 13, 27, 92, 127, 128, 255, 65, 122];
  writeFileSync(input, Buffer.from(octets));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'od-input', input]);
  const octal = octets.map(byte => byte.toString(8).padStart(3, '0')).join(' ');
  const characters = ['\\0', '\\a', '\\b', '\\t', '\\n', '\\v', '\\f', '\\r', '033',
    '\\', '177', '200', '377', 'A', 'z'].map(value => value.padStart(3)).join(' ');
  const expected = [
    '00000000  00 7f 80 ff 20 41 00 00  00 00 00 00 00 00 00 00  |.... A..........|',
    '00000010  00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00  |................|',
    '*',
    '000003f0  00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 42  |...............B|',
    '00000400  00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00  |................|',
    '*',
    '00000600  5a                                                |Z|',
    '00000601',
    '',
  ].join('\r\n');
  const odRow = offset => offset.toString(16).padStart(7, '0') + '  ' +
    Array.from(bytes.subarray(offset, offset + 16), byte => byte.toString(16).padStart(2, '0')).join(' ') + ' ';
  const compactOd = [odRow(0), odRow(16), '*', odRow(1008), odRow(1024), '*',
    odRow(1536), '0000601', ''].join('\r\n');
  const verboseOd = [odRow(16), odRow(32), odRow(48), '0000040', ''].join('\r\n');
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/hd /usr/src/ports/extra/hd.c', 'cc: wrote /spool/hd');
    await command('/spool/hd /spool/hd-input', expected);
    await command('cat /spool/hd-input | /spool/hd', expected);
    await command('od -b /spool/od-input', '\r\n' + octal + ' \r\n');
    await command('cat /spool/od-input | od -An -to1', '\r\n' + octal + ' \r\n');
    await command('od -c /spool/od-input', '\r\n' + characters + ' \r\n');
    await command('cat /spool/od-input | od -An -t c', '\r\n' + characters + ' \r\n');
    await command('od -Ax -tx1 /spool/hd-input', compactOd);
    await command('cat /spool/hd-input | od -Ax -tx1', compactOd);
    await command('od -Ax -tx1 -j16 -N48 /spool/hd-input', [odRow(16), '*', '0000040', ''].join('\r\n'));
    await command('od -v -Ax -tx1 -j16 -N48 /spool/hd-input', verboseOd);
    await command('od -Ax -tx1 -j16 -N65 /spool/hd-input',
      [odRow(16), '*', '0000050  00 ', '0000051', ''].join('\r\n'));
    await command('write /spool/od-asm.s mov ax, 4660', prompt);
    await command('append /spool/od-asm.s ret', prompt);
    await command('as /spool/od-asm.s', '\r\n4 bytes assembled\r\nb8 34 12 c3 \r\n');
    const all = await command('/spool/hd -vn48 /spool/hd-input', '\r\n00000030\r\n');
    assert.match(all, /\r\n00000010 .+\r\n00000020 .+\r\n/);
    assert.ok(!all.includes('\r\n*\r\n'), all);
    await command('/spool/hd -n1 /spool/hd-input', '|.|\r\n00000001\r\n');
    await command('/spool/hd -n513 /spool/hd-input', '|.|\r\n00000201\r\n');
    await command('cat /spool/hd-input | /spool/hd -n513', '|.|\r\n00000201\r\n');
    await command('/spool/hd -s 0x3ff -n 2 /spool/hd-input', '000003ff  42 00');
    await command('cat /spool/hd-input | /spool/hd -s1023 -n 2', '|B.|\r\n00000401\r\n');
    await command('echo -n abcdef | /spool/hd -s 2 -n 2', '|cd|\r\n00000004\r\n');
    await command('echo -n abc | /spool/hd -s 60000', '\r\n00000003\r\n');
    await command('/spool/hd -s 2147483647 /spool/hd-input', '\r\n00000601\r\n');
    await command('/spool/hd -s 1536 -n 3 /spool/hd-input /spool/od-input',
      '|Z..|\r\n00000603\r\n');
    await command('/spool/hd -s 1538 -n 1 /spool/hd-input /spool/od-input',
      '\r\n00000602  07 ');
    await command('echo -n hi | /spool/hd -n4 - /spool/od-input', '|hi..|\r\n00000004\r\n');
    await command('head -c 16 /dev/zero > /spool/hd-row', prompt);
    await command('/spool/hd /spool/hd-row /spool/hd-row', '\r\n*\r\n00000020\r\n');
    const missing = await command('/spool/hd -n1 /spool/hd-missing /spool/od-input', '|.|\r\n00000001\r\n');
    assert.match(missing, /hd: cannot read \/spool\/hd-missing/);
    await command('echo $?', '\r\n1\r\n');
    await command('export PATH=/spool', prompt);
    await command('hexdump -C -s 0x3ff -n 2 /spool/hd-input', '|B.|\r\n00000401\r\n');
    await command('cat /spool/hd-input | hexdump -C -s1023 -n 2', '|B.|\r\n00000401\r\n');
    await command('man hexdump | head -n 5', 'hexdump -C');
    const empty = await command('/spool/hd -n0 /spool/hd-input', prompt);
    assert.doesNotMatch(empty, /\r\n[0-9a-f]{8}/);
    await command('/spool/hd -n0 /spool/hd-missing', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('/spool/hd -n32768 /spool/hd-input', expected);
    await command('/spool/hd -n2147483648 /spool/hd-input', 'usage: hd');
    await command('echo $?', '\r\n2\r\n');
    await command('/spool/hd -s0x80000000 /spool/hd-input', 'usage: hd');
    await command('echo $?', '\r\n2\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: hd and hexdump -C carry rows, skips and byte limits across files and standard input.');
  console.log('Passed: od displays octal and escaped ASCII bytes from a file or pipe.');
  console.log('Passed: od collapses repeated full rows across reads and preserves offsets, partial rows, and verbose output.');
}

async function checkCompilerLimits(serial) {
  const clean = readFileSync(disk);
  const body = '*/\nint main(void){return 77;}\n';
  const sourceAtLimit = '/*'.padEnd(6383 - body.length) + body;
  const inputs = [
    ['full-source.c', sourceAtLimit],
    ['long-source.c', sourceAtLimit.replace('*/', ' */')],
    ['padded-source.c', ['#include <string.h>', '#define TOTAL (6+\\', '  9)', 'int main(void) {',
      ...Array.from({ length: 80 }, () => '\t' + ' '.repeat(120) + '/* padding */'),
      '  return TOTAL + (strcmp("one\\', '  two", "one  two") == 0);', '}', ''].join('\r\n')],
    ['multiply.c', 'int scale(int n) { int values[2] = {6, 11};\n' +
      'return n * 7 + n * 300 + n * values[0] + values[1]; }\n' +
      'int main(void) { return scale(2) == 637 ? 78 : 1; }\n'],
    ['long-code.c', 'int main(void){int n=1,m=3;\n' + 'n=n*m+1;\n'.repeat(340) + 'return n;}\n'],
  ];
  for (const [name, source] of inputs) {
    const path = join(scratch, name);
    writeFileSync(path, source);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('write /spool/limit-good.c int main(void) { return 76; }', prompt);
    await command('cc -o /spool/limit-out /spool/limit-good.c', 'cc: wrote /spool/limit-out');
    for (const [name, message] of [['long-source.c', 'cc: source too large'],
      ['long-code.c', 'cc: code too large'], ['missing.c', 'cc: unsupported syntax']]) {
      await command('cc -o /spool/limit-out /spool/' + name, message);
      await command('echo $?', '\r\n1\r\n');
    }
    await command('/spool/limit-out', prompt);
    await command('echo $?', '\r\n76\r\n');
    await command('cc -o /spool/limit-out /spool/full-source.c', 'cc: wrote /spool/limit-out');
    await command('/spool/limit-out', prompt);
    await command('echo $?', '\r\n77\r\n');
    await command('cc -o /spool/limit-out /spool/padded-source.c', 'cc: wrote /spool/limit-out');
    await command('/spool/limit-out', prompt);
    await command('echo $?', '\r\n16\r\n');
    await command('cc -o /spool/multiply /spool/multiply.c', 'cc: wrote /spool/multiply');
    await command('/spool/multiply', prompt);
    await command('echo $?', '\r\n78\r\n');
  });
  const output = join(scratch, 'multiply');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'multiply', output]);
  const image = readFileSync(output);
  assert.ok(image.includes(Buffer.from([0x6b, 0xc0, 7])));
  assert.ok(image.includes(Buffer.from([0x69, 0xc0, 0x2c, 1])));
  assert.ok(image.includes(Buffer.from([0xf7, 0xeb])));
  writeFileSync(disk, clean);
  console.log('Passed: cc compiles 6383 source bytes, identifies source and code limits, and preserves a previously built executable.');
  console.log('Passed: cc reads more than 8 KiB of indented source and preserves whitespace after spliced newlines.');
  console.log('Passed: cc uses immediate multiply for constants and runs variable multiplies and array access in a helper frame.');
}

async function checkSharedQuadPrintf(serial) {
  const clean = readFileSync(disk);
  const { values } = shellBinary(readFileSync(shell));
  const source = join(scratch, 'quad-printf.s');
  const program = join(scratch, 'quad-printf');
  const expected = '-9223372036854775808 0XFEDCBA9876543210\r\n';
  writeFileSync(source, [
    'bits 16', 'cpu 286', '%define CF_ROOT 1', '%define CF_SPLIT_SHELL 1',
    '%include "abi.inc"', '%include "cc-layout.inc"',
    'org ' + (values.get('worker_text') - 8),
    'dw 0x286c, code_end - entry, 0, ' + values.get('EXEC_TAG'),
    'entry:', 'push word format',
    'push word 0', 'push word 0', 'push word 0', 'push word 0x8000',
    'push word 0x3210', 'push word 0x7654', 'push word 0xba98', 'push word 0xfedc',
    'mov bx, 16', 'call WORKER_LIBRARY_SELECTOR:(3*(CC_PRINTF_TARGET-CC_DECIMAL_TARGET))',
    'add sp, 18', 'sub ax, ' + expected.length, 'ret',
    'format: db "%lld %#llX", 13, 10, 0', 'code_end:', '',
  ].join('\n'));
  execFileSync('nasm', ['-I', 'src/', '-f', 'bin', '-o', program, source]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'quad-printf', program]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('/spool/quad-printf', '\r\n' + expected);
      await command('echo $?', '\r\n0\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: shared printf renders two 64-bit integers and reports the full length.');
}

async function checkNativePrintfCommand(serial) {
  const clean = readFileSync(disk);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/printf /usr/src/ports/extra/printf.c', 'cc: wrote /spool/printf');
    await command('/spool/printf \'<%s>\\n\' alpha "two words"', '\r\n<alpha>\r\n<two words>\r\n');
    await command(String.raw`/spool/printf "<%s>\n" alpha "two words"`, '\r\n<alpha>\r\n<two words>\r\n');
    await command(String.raw`/spool/printf '%s\n' "a\ b" "\$HOME" "\\" "\""`,
      '\r\na\\ b\r\n$HOME\r\n\\\r\n"\r\n');
    await command("/spool/printf '[%-4s] [%04d] [%03X]\\n' ok -9 0xff", '\r\n[ok  ] [-009] [0FF]\r\n');
    await command("/spool/printf '[%*.*s][%.4d][%.0x]\\n' 6 3 abcdef -7 0", '\r\n[   abc][-0007][]\r\n');
    await command("/spool/printf '[%*.*s][%06.4d]\\n' -5 -1 abc -7", '\r\n[abc  ][ -0007]\r\n');
    await command("/spool/printf '[%.*s]\\n' 0 abc 2 def", '\r\n[]\r\n[de]\r\n');
    await command("/spool/printf '%.256s' text", prompt);
    await command('echo $?', '\r\n1\r\n');
    await command("/spool/printf '%i:%u:%o:%x\\n' -32768 65535 -1 017", '\r\n-32768:65535:177777:f\r\n');
    await command("/spool/printf '%s|%d|%c\\n'", '\r\n|0|\r\n');
    await command("/spool/printf '%c %%\\n' zebra", '\r\nz %\r\n');
    await command("/spool/printf 'one' ignored", '\r\none' + prompt);
    await command("/spool/printf '%d\\n' 32768", 'printf: invalid number\r\n0\r\n');
    await command('echo $?', '\r\n1\r\n');
    await command("/spool/printf '%o\\n' 08", 'printf: invalid number\r\n0\r\n');
    await command('echo $?', '\r\n1\r\n');
    await command("/spool/printf '%s %' broken", prompt);
    await command('echo $?', '\r\n1\r\n');
    await command("/spool/printf 'A\\000B\\377' | cat > /spool/printf-raw", prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(String.raw`/spool/printf '[%5b] [%-5b]\n' 'a\tb' 'c\141'`, '\r\n[  a\tb] [ca   ]\r\n');
    assert.equal(await command(String.raw`/spool/printf 'before %b never' 'stop\crest' also`, prompt),
      "/spool/printf 'before %b never' 'stop\\crest' also\r\nbefore stop" + prompt);
    await command(String.raw`/spool/printf '%b' 'A\0000B\0377' '%c' >> /spool/printf-raw`, prompt);
    await command('echo $?', '\r\n0\r\n');
    await command(String.raw`/spool/printf '%3.2b' 'A\0000BC' >> /spool/printf-raw`, prompt);
    await command('echo $?', '\r\n0\r\n');
  });
  const output = join(scratch, 'printf-raw');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'printf-raw', output]);
  assert.deepEqual(readFileSync(output), Buffer.from([65, 0, 66, 255, 65, 0, 66, 255, 37, 99, 32, 65, 0]));
  writeFileSync(disk, clean);
  console.log('Passed: native printf repeats formats, applies field width and precision, and writes exact binary escapes.');
}

async function checkCompilerMemoryOperands(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'local-rhs.c');
  writeFileSync(source, [
    'static int adjustment=11;',
    'int check(int x, int y) {',
    '    int answer=x+y; if(answer!=27) return 1;',
    '    answer=x-y; if(answer!=13 || x<y) return 2;',
    '    answer=x|y; if(answer!=23) return 3;',
    '    answer=x^y; if(answer!=19) return 4;',
    '    answer=x&y; if(answer!=4) return 5;',
    '    answer=(x=23)-x; if(answer) return 6;',
    '    answer=y-(x=8); if(answer!=-1 || x!=8) return 7;',
    '    answer=x+adjustment; if(answer!=19) return 8;',
    '    answer=-19; if(answer+~4!=-24) return 9;',
    '    answer=-(x=6); if(answer!=-6 || x!=6) return 10;',
    '    answer=x+1; if(answer!=7) return 11;',
    '    answer=x-1; if(answer!=5) return 12;',
    '    answer+=adjustment; if(answer!=16) return 13;',
    '    answer-=1; if(answer!=15) return 14;',
    '    answer=(x=12)*0; if(answer!=0 || x!=12) return 15;',
    '    if((x=13)*1!=13 || x!=13) return 16;',
    '    if(x*-1!=-13 || (x=-14)/1!=-14 || x!=-14) return 17;',
    '    if((x=-15)%1!=0 || x>=0 || x!=-15) return 18;',
    '    if((x+0)-(x|0)!=0 || (x^0)!=x || (x&0)!=0) return 19;',
    '    if(x/4!=-3 || x%4!=-3) return 20;',
    '    if(x*y!=-105 || x/y!=-2 || x%y!=-1) return 21;',
    '    if(x*adjustment!=-165 || x/adjustment!=-1 || x%adjustment!=-4) return 22;',
    '    return 42;',
    '}',
    'int main(void) { int left=20, right=7; return check(left, right); }', '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'local-rhs.c', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('cd /spool', prompt);
    await command('cc -o local-rhs local-rhs.c', 'cc: wrote local-rhs');
    await command('./local-rhs', prompt);
    await command('echo $?', '\r\n42\r\n');
    const output = await command('uuencode local-rhs LOCAL', '\r\nend\r\n');
    const image = decodeUu(output, 'LOCAL');
    const text = image.subarray(8, 8 + image.readUInt16LE(2));
    for (const opcode of [0x03, 0x2b, 0x0b, 0x33, 0x23, 0x3b]) {
      assert.ok(text.includes(Buffer.from([opcode, 0x46])),
        'missing local memory operand for opcode 0x' + opcode.toString(16));
    }
    assert.ok(text.includes(Buffer.from([0xff, 0x76])), 'missing push from a local stack slot');
    assert.ok(text.includes(Buffer.from([0x03, 0x06])), 'missing global memory operand');
    assert.ok(text.includes(Buffer.from([0xb8, 0xed, 0xff])), 'missing folded negative constant');
    assert.ok(text.includes(Buffer.from([0x05, 0xfb, 0xff])), 'missing folded complement in addition');
    assert.ok(text.includes(Buffer.from([0x85, 0xc0])), 'missing test against zero');
    assert.ok(!text.includes(Buffer.from([0x3d, 0, 0])), 'unexpected compare with immediate zero');
    for (const factor of [0, 1, 255]) {
      assert.ok(!text.includes(Buffer.from([0x6b, 0xc0, factor])), 'unfolded trivial multiply');
    }
    assert.equal(text.reduce((count, opcode, offset) =>
      count + (opcode === 0xf7 && text[offset + 1] === 0xfb ? 1 : 0), 0), 2);
    const constantDivide = Buffer.from([0xbb, 4, 0, 0x99, 0xf7, 0xfb]);
    const quotient = text.indexOf(constantDivide);
    assert.ok(quotient >= 0);
    assert.ok(text.indexOf(constantDivide, quotient + constantDivide.length) >= 0);
    for (const operand of [0x6e, 0x7e, 0x2e, 0x3e]) {
      assert.ok(text.includes(Buffer.from([0xf7, operand])), 'missing word operand for multiply or divide');
    }
    for (const step of [0x40, 0x48]) {
      assert.ok(text.some((opcode, offset) =>
        opcode === 0x8b && text[offset + 1] === 0x46 && text[offset + 3] === step),
      'missing accumulator step after a local load');
    }
    const disassembly = await command('objdump -d local-rhs', prompt);
    assert.match(disassembly, /sub ax, \[bp\+disp8\]/);
    assert.match(disassembly, /push word \[bp\+disp8\]/);
    assert.match(disassembly, /add ax, \[addr\]/);
  });
  writeFileSync(disk, clean);
  console.log('Passed: native C uses direct memory operands and folds unary constants while preserving expression side effects.');
  console.log('Passed: native C folds trivial arithmetic, uses TEST to compare with zero, and preserves assignments and signed division.');
}

async function checkNativeM4(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'template.m4');
  writeFileSync(source, [
    "define(`OS', `286BSD')dnl",
    "define(`greeting', `Welcome to OS')dnl",
    'greeting',
    "`greeting'",
    '# greeting remains inside a comment',
    "ifdef(`OS', `(i286, shell)', `missing')",
    "ifdef(`unknown', `missing', `kept')",
    "ifelse(`abc', `abc', `OS', `wrong')",
    "ifelse(`abc', `def', `wrong', `x,y')",
    "ifelse(`abc', `def', `wrong')dnl",
    "ifelse(`', `', `empty equal')",
    "define(`OS', `AT')dnl",
    'greeting',
    "`inner `OS' stays quoted'",
    "define(`tuple', ``$0'($#:$1/$2/$3/$4/$9)')dnl",
    'tuple',
    'tuple()',
    "tuple(`a,b', `(nested)', `third')",
    "tuple(`a', `b', `c', `d')",
    "define(`money', `$$1/$x')dnl",
    "money(`7')",
    "define(`show', `[$1]')dnl",
    "show(`OS')",
    "undefine(`greeting')undefine(`OS')undefine(`missing')dnl",
    'greeting OS',
    "ifdef(`OS', `wrong', `removed')",
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'template.m4', source]);
  writeFileSync(source, "define(`loop', `loop')dnl\nloop\n");
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'loop.m4', source]);
  writeFileSync(source, "define(`tuple', `$4')dnl\ntuple(a,b,c,d,e)\n");
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'arity.m4', source]);
  writeFileSync(source, "define(`repeat_text', `$1$1$1')dnl\nrepeat_text(`" + 'x'.repeat(100) + "')\n");
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'oversized.m4', source]);
  const includePadding = '# This included line crosses an input buffer boundary.\n'.repeat(6);
  const included = [
    ['template-include.m4', [
      "define(`read_part', `before;include(/spool/part1.m4)after')dnl",
      'read_part', 'read_part', 'INCLUDED', "sinclude(`/spool/m4-missing')quietly continued",
    ].join('\n')],
    ['part1.m4', "one;include(`/spool/part2.m4')two;"],
    ['part2.m4', "include(`/spool/part3.m4')included;define(`INCLUDED', `shared definitions')dnl\n"],
    ['part3.m4', "include(`/spool/part4.m4')" + includePadding],
    ['part4.m4', includePadding],
    ['include-missing.m4', "include(`/spool/m4-missing')"],
    ['include-loop.m4', "include(`/spool/include-loop.m4')"],
    ['template-quotes.m4', [
      'changequote([,])dnl',
      'define([SYSTEM], [286BSD])dnl',
      'define([say], [hello $1 from SYSTEM])dnl',
      'say([a,b])',
      '[bracket [SYSTEM]]',
      'changequote([|],[|])dnl',
      '|SYSTEM| SYSTEM',
      'changequote(,)dnl',
      '|SYSTEM| SYSTEM',
      'changequote()dnl',
      "`SYSTEM' SYSTEM",
      'changequote`\'dnl',
      "`SYSTEM' SYSTEM",
      '',
    ].join('\n')],
    ['quote-long.m4', 'changequote(ab, ])'],
    ['quote-unclosed.m4', 'changequote([,])dnl\n[unterminated'],
  ];
  for (const [name, text] of included) {
    writeFileSync(source, text);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, source]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/m4 /usr/src/ports/extra/m4.c', 'cc: wrote /spool/m4');
    await command('/spool/m4 /spool/template.m4 > /spool/m4-output', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cat /spool/template.m4 | /spool/m4 > /spool/m4-pipe', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('/spool/m4 /spool/template-include.m4 > /spool/m4-included', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('/spool/m4 /spool/template-quotes.m4 > /spool/m4-quoted', prompt);
    await command('echo $?', '\r\n0\r\n');
    for (const name of ['include-missing.m4', 'include-loop.m4', 'quote-long.m4', 'quote-unclosed.m4']) {
      await command('/spool/m4 /spool/' + name, 'm4: input, expansion or output error');
      await command('echo $?', '\r\n1\r\n');
    }
    await command('/spool/m4 /spool/loop.m4', 'm4: input, expansion or output error');
    await command('echo $?', '\r\n1\r\n');
    await command('/spool/m4 /spool/arity.m4', 'm4: input, expansion or output error');
    await command('echo $?', '\r\n1\r\n');
    await command('/spool/m4 /spool/oversized.m4', 'm4: input, expansion or output error');
    await command('echo $?', '\r\n1\r\n');
  });
  const expected = "Welcome to 286BSD\ngreeting\n# greeting remains inside a comment\n" +
    "(i286, shell)\nkept\n286BSD\nx,y\nempty equal\nWelcome to AT\ninner `OS' stays quoted\n" +
    'tuple(0:////)\ntuple(1:////)\ntuple(3:a,b/(nested)/third//)\ntuple(4:a/b/c/d/)\n$7/$x\n[AT]\ngreeting OS\nremoved\n';
  for (const name of ['m4-output', 'm4-pipe']) {
    const output = join(scratch, name);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, name, output]);
    assert.equal(readFileSync(output, 'utf8'), expected);
  }
  const output = join(scratch, 'm4-included');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'm4-included', output]);
  assert.equal(readFileSync(output, 'utf8'), ('before;one;' + includePadding.repeat(2) + 'included;two;after\n').repeat(2) +
    'shared definitions\nquietly continued');
  const quoted = join(scratch, 'm4-quoted');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'm4-quoted', quoted]);
  assert.equal(readFileSync(quoted, 'utf8'), 'hello a,b from 286BSD\nbracket [SYSTEM]\n' +
    'SYSTEM 286BSD\n|286BSD| 286BSD\n`286BSD\' 286BSD\nSYSTEM 286BSD\n');
  writeFileSync(disk, clean);
  console.log('Passed: native m4 expands file and pipe input, resolves nested includes, changes quote delimiters, and bounds expansion.');
}

async function checkZRunStack(serial) {
  const clean = readFileSync(disk);
  const original = makeZStory();
  const entry = original.readUInt16BE(6);
  const underflow = Buffer.from(original);
  Buffer.of(0xe6, 0xbf, 0).copy(underflow, entry);
  const overflow = Buffer.from(original);
  for (let index = 0; index < 33; index++) {
    Buffer.of(0xe8, 0x7f, index).copy(overflow, entry + 3 * index);
  }
  const invalid = Buffer.from(original);
  invalid.writeUInt16BE(invalid.readUInt16BE(14) - 1, 12);
  const local = Buffer.from(original);
  Buffer.of(0x0d, 1, 7).copy(local, entry);
  const wrapped = Buffer.from(original);
  Buffer.of(0xe8, 0x3f, 0x7f, 0xff, 0xe8, 0x7f, 1, 0x74, 0, 0, 0,
    0xe6, 0xbf, 0, 0xbb, 0xba).copy(wrapped, entry);
  const comparisons = Buffer.from(original);
  Buffer.of(
    0x01, 7, 8, 0x43, 0xb0,              // Branch on unequal small constants.
    0x0d, 16, 7, 0x41, 16, 7, 0xc3, 0xb0, // Branch when a global equals 7.
    0xe8, 0x3f, 0xff, 0xfb, 0x42, 0, 1, 0xc3, 0xb0, // Signed -5 < 1.
    0xe8, 0x3f, 0x80, 0, 0x23, 5, 0, 0xc3, 0xb0,    // Signed 5 > -32768.
    0xc1, 0x0f, 0x80, 0, 0x80, 0, 0xc3, 0xb0,        // Equal large operands.
    0xc2, 0x1f, 0xff, 0xff, 0, 0xc3, 0xb0,           // Large -1 < small 0.
    0xc3, 0x8f, 16, 0xff, 0xff, 0xc3, 0xb0,          // Global 7 > large -1.
    0xe8, 0x7f, 41, 0xe8, 0x7f, 8,                  // Leave 41 below two comparisons' operands.
    0xc1, 0x6b, 7, 16, 0, 0xc3, 0xb0,               // Match the second operand and still pop the third.
    0xe8, 0x7f, 7, 0xe8, 0x7f, 8,
    0xc1, 0x6a, 7, 18, 0, 0, 0xc3, 0xb0,            // Match the fourth operand.
    0xe6, 0xbf, 0, 0xbb,                            // Both comparisons leave 41 on top.
    0xcd, 0x4f, 17, 0xff, 0xff,                     // Store -1 in global 17.
    0xd4, 0x8f, 17, 0, 43, 0,                       // Add 43 and push 42.
    0xe6, 0xbf, 0, 0xbb, 0xba,
  ).copy(comparisons, entry);
  const truncated = Buffer.from(original.subarray(0, entry + 2));
  Buffer.of(0x43, 16).copy(truncated, entry);
  const missingOperand = Buffer.from(original);
  Buffer.of(0xc1, 0x7f, 7, 0xc3).copy(missingOperand, entry);
  const operandGap = Buffer.from(original);
  Buffer.of(0xc1, 0x5d, 7, 7, 8, 0xc3, 0xba).copy(operandGap, entry);
  const excessOperands = Buffer.from(original);
  Buffer.of(0xd4, 0x55, 1, 2, 3, 4, 16, 0xba).copy(excessOperands, entry);
  const shortExtra = Buffer.from(original.subarray(0, entry + 4));
  Buffer.of(0xc1, 0x57, 7, 7).copy(shortExtra, entry);
  const path = join(scratch, 'fixture.z3');
  for (const [name, contents] of [
    ['signals.z3', original], ['under.z3', underflow], ['over.z3', overflow],
    ['global.z3', invalid], ['local.z3', local], ['wrapped.z3', wrapped],
    ['compare.z3', comparisons], ['short-cmp.z3', truncated],
    ['missing-op.z3', missingOperand], ['operand-gap.z3', operandGap],
    ['excess-op.z3', excessOperands], ['short-extra.z3', shortExtra],
  ]) {
    writeFileSync(path, contents);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
  }
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('cc -o /spool/zrun /usr/src/ports/games/zrun.c', 'cc: wrote /spool/zrun');
      const checksum = await command('cksum /spool/signals.z3', ' /spool/signals.z3');
      await command('/spool/zrun /spool/signals.z3', storySignal);
      await command('echo $?', '\r\n0\r\n');
      assert.equal(await command('cksum /spool/signals.z3', ' /spool/signals.z3'), checksum);
      await command('/spool/zrun /spool/wrapped.z3', '\r\n-32768\r\n');
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/zrun /spool/compare.z3', '\r\n41\r\n42\r\n');
      await command('echo $?', '\r\n0\r\n');
      for (const name of ['under.z3', 'over.z3', 'global.z3', 'local.z3', 'short-cmp.z3',
        'missing-op.z3', 'operand-gap.z3', 'excess-op.z3', 'short-extra.z3']) {
        await command('/spool/zrun /spool/' + name, 'zrun: incomplete or invalid story data');
        await command('echo $?', '\r\n1\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: zrun handles both encodings of two-operand operations and all four equality operands, consumes stack operands, and rejects malformed encodings.');
}

async function checkNativeLook(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'look-words');
  const words = Array.from({ length: 2400 }, (_, index) => `word${String(index).padStart(4, '0')}\r\n`);
  writeFileSync(source, words.join('') + 'Z-app\nZAPPLE');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'look-words', source]);
  try {
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await command('cc -o /spool/look /usr/src/ports/extra/look.c', 'cc: wrote /spool/look');
      await command('/spool/look CON', '\r\nconsole\r\n');
      await command('/spool/look -t 2 word1942tail /spool/look-words', '\r\nword1942\r\n');
      await command('/spool/look -df "z-app" /spool/look-words', '\r\nZ-app\r\nZAPPLE\r\n');
      await command('/spool/look -df word2400 /spool/look-words', prompt);
      await command('echo $?', '\r\n1\r\n');
      await command('/spool/look x /spool/missing-dictionary', 'cannot read file');
      await command('echo $?', '\r\n2\r\n');
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: native look finds prefixes across CF blocks, honors dictionary flags, and handles a final line without LF.');
}

async function checkNativeInstall(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'install-input');
  const bytes = Buffer.from(Array.from({ length: 1409 }, (_, pos) => pos & 255));
  writeFileSync(source, bytes);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'payload', source]);
  const changed = Buffer.from(bytes);
  changed[changed.length - 1] ^= 255;
  writeFileSync(source, changed);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'altered', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/install /usr/src/ports/extra/install.c', 'cc: wrote /spool/install');
    await command('/spool/install -d /spool/stage/bin "/spool/stage/share docs"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('/spool/install -d /spool/stage/bin', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('write /spool/probe.c int main(void) { return 41; }', prompt);
    await command('cc -o /spool/probe /spool/probe.c', 'cc: wrote /spool/probe');
    await command('/spool/install -cv /spool/probe /spool/stage/bin', '\r\n/spool/stage/bin/probe\r\n');
    await command('/spool/stage/bin/probe', prompt);
    await command('echo $?', '\r\n41\r\n');
    await command('/spool/install -Cm 644 /spool/probe /spool/stage/bin/probe', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('test -x /spool/stage/bin/probe', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('/spool/install -m 0755 /spool/probe /spool/stage/bin/probe', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('test -x /spool/stage/bin/probe && /spool/stage/bin/probe', prompt);
    await command('echo $?', '\r\n41\r\n');
    await command('/spool/install -c /spool/payload /dev/null "/spool/stage/share docs"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('wc -c "/spool/stage/share docs/null"', '\r\n0 /spool/stage/share docs/null\r\n');
    await command('write /spool/stage/result old contents', prompt);
    await command('date 2402291234.00', '2024-02-29 12:34:');
    await command('/spool/install -c /spool/payload /spool/stage/result', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('date 2402291240.00', '2024-02-29 12:40:');
    const compared = await command('/spool/install -Cv /spool/payload /spool/stage/result', prompt);
    assert.doesNotMatch(compared, /\r\n\/spool\/stage\/result\r\n/);
    await command('echo $?', '\r\n0\r\n');
    await command('ls -lT /spool/stage/result', 'Feb 29 12:34:');
    await command('/spool/install -c /usr/src/sys/kern/kernel.asm /spool/stage/kernel.copy', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('cmp -s /usr/src/sys/kern/kernel.asm /spool/stage/kernel.copy', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('rm /spool/stage/kernel.copy', prompt);
    await command('/spool/install -c /spool/absent /spool/stage/result', 'install: cannot read /spool/absent');
    await command('echo $?', '\r\n1\r\n');
    const saved = await command('uuencode /spool/stage/result RESULT', '\r\nend\r\n');
    assert.deepEqual(decodeUu(saved, 'RESULT'), bytes);
    await command('/spool/install -Cv /spool/altered /spool/stage/result', '\r\n/spool/stage/result\r\n');
    const replaced = await command('uuencode /spool/stage/result REPLACED', '\r\nend\r\n');
    assert.deepEqual(decodeUu(replaced, 'REPLACED'), changed);
    await command('/spool/install -Cv /dev/null /spool/stage/result', '\r\n/spool/stage/result\r\n');
    await command('wc -c /spool/stage/result', '\r\n0 /spool/stage/result\r\n');
    const entries = await command('ls -1a /spool/stage', prompt);
    assert.doesNotMatch(entries, /\r\n\.i[0-9a-f]{5}\r\n/);
    await command('/spool/install -d /spool/stage/result/child', 'install: cannot create directory');
    await command('echo $?', '\r\n1\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: install builds directories, copies native programs and files, and preserves the destination on a failed copy.');
  console.log('Passed: install -C preserves the time of identical files and replaces changed files from byte zero.');
}

async function checkNativeSplit(serial) {
  const clean = readFileSync(disk);
  const first = Buffer.from('x'.repeat(511) + '\r\nsecond\r\n');
  const last = Buffer.from('final line');
  const source = join(scratch, 'split-input');
  writeFileSync(source, Buffer.concat([first, last]));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'split-input', source]);
  const wide = Buffer.alloc(65535);
  for (let i = 0; i < wide.length; i++) wide[i] = i & 255;
  writeFileSync(source, wide);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'split-wide', source]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/split /usr/src/ports/extra/split.c', 'cc: wrote /spool/split');
    await command('cd /spool', prompt);
    await command('cat split-input | ./split -l2 -', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('./split -b1 split-input', 'split: cannot create output file');
    await command('echo $?', '\r\n1\r\n');
    await command('./split -b65536 split-input', 'usage: split');
    await command('echo $?', '\r\n2\r\n');
    await command('./split -b2 -l1 split-input', 'usage: split');
    await command('./split -a1 -l2 split-input alpha-', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('./split -d -a3 -b512 split-input chunk-', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('./split -b65535 split-wide full-', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('test -f full-ab', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('./split -b40k split-wide wide-', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('./split -a0 split-input', 'usage: split');
    await command('./split /dev/null empty-', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('test -f empty-aa', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('man 1 split', 'SPLIT(1)');
  });
  const all = Buffer.concat([first, last]);
  for (const [name, bytes] of [
    ['xaa', first], ['xab', last], ['alpha-a', first], ['alpha-b', last],
    ['chunk-000', all.subarray(0, 512)], ['chunk-001', all.subarray(512)],
    ['full-aa', wide], ['wide-aa', wide.subarray(0, 40960)], ['wide-ab', wide.subarray(40960)],
  ]) {
    const output = join(scratch, name);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, name, output]);
    assert.deepEqual(readFileSync(output), bytes);
  }
  writeFileSync(disk, clean);
  console.log('Passed: native split keeps line endings and a final partial line, handles empty input, and preserves existing pieces.');
  console.log('Passed: native split accepts alphabetic and decimal suffixes and writes a full 65,535-byte CF piece.');
}

async function checkWideDiff(serial) {
  const clean = readFileSync(disk);
  const oldText = join(scratch, 'diff-wide-old');
  const newText = join(scratch, 'diff-wide-new');
  const prefix = '\n'.repeat(65533);
  writeFileSync(oldText, prefix + 'x\n');
  writeFileSync(newText, prefix + 'y\n');
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'diff-wide-old', oldText]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'diff-wide-new', newText]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      for (const name of ['diff', 'patch'])
        await command(`cc -o /spool/${name} /usr/src/ports/extra/${name}.c`, 'cc: wrote /spool/' + name);
      for (const [flag, header] of [['', '65534c65534'], ['-u ', '@@ -65531,4 +65531,4 @@']]) {
        await command('/spool/diff ' + flag + '/spool/diff-wide-old /spool/diff-wide-new > /spool/diff-wide-delta', prompt);
        await command('echo $?', '\r\n1\r\n');
        await command('head -n 3 /spool/diff-wide-delta', header);
        await command('/spool/patch /spool/diff-wide-old /spool/diff-wide-delta > /spool/diff-wide-result', prompt);
        await command('echo $?', '\r\n0\r\n');
        await command('cmp -s /spool/diff-wide-result /spool/diff-wide-new; echo $?', '\r\n0\r\n');
      }
      await command('write /spool/diff-wide-delta 65536c65536', prompt);
      await command('/spool/patch /spool/diff-wide-old /spool/diff-wide-delta > /dev/null', 'patch: invalid delta');
      await command('echo $?', '\r\n1\r\n');
    }, 20000);
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: native diff and patch round trip a change on line 65,534 of a full CF file.');
}

async function checkNativeXargs(serial) {
  const clean = readFileSync(disk);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    for (const name of ['xargs', 'printf']) {
      await command(`cc -o /spool/${name} /usr/src/ports/extra/${name}.c`, 'cc: wrote /spool/' + name);
    }
    await command('export PATH=/spool', prompt);
    await command('echo alpha beta | xargs -n1', '\r\nalpha\r\nbeta\r\n');
    await command('echo 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 | xargs',
      '\r\n1 2 3 4 5 6 7 8 9 10 11 12 13 14 15\r\n16\r\n');
    await command('echo aa bb c | xargs -s11', '\r\naa bb\r\nc\r\n');
    await command('echo aa bb c | xargs -x -n2 -s11', '\r\naa bb\r\nc\r\n');
    const split = await command('echo aa bb | xargs -x -n2 -s10', 'xargs: batch does not fit');
    assert.doesNotMatch(split, /\r\n(?:aa|bb)\r\n/);
    await command('echo $?', '\r\n1\r\n');
    await command('echo x | xargs -I@ -s9 echo "[@]"', '\r\n[x]\r\n');
    await command('echo xy | xargs -I@ -s9 echo "[@]"', 'replaced arguments exceed the batch limit');
    await command("echo 'one \"two words\"' | xargs -tn1 >/spool/xout 2>/spool/xtrace", prompt);
    await command('cat /spool/xout', '\r\none\r\ntwo words\r\n');
    await command('cat /spool/xtrace', '\r\necho one\r\necho two words\r\n');
    await command('echo x | xargs -x', 'usage: xargs');
    await command('echo $?', '\r\n2\r\n');
    await command('echo x | xargs -s161', 'usage: xargs');
    await command('echo $?', '\r\n2\r\n');
    await command("printf 'alpha\\013beta\\014gamma' | xargs -n1", '\r\nalpha\r\nbeta\r\ngamma\r\n');
    await command(`echo 'one "two words" three' | xargs -n1 printf '[%s]\\n'`, '\r\n[one]\r\n[two words]\r\n[three]\r\n');
    await command("printf '%s\\000' 'a b' c | xargs -0 -n1 /spool/printf '<%s>\\n'", '\r\n<a b>\r\n<c>\r\n');
    await command("printf '%s\\n' 'a b' c | xargs -I@ printf '[%s]\\n' '@:@'", '\r\n[a b:a b]\r\n[c:c]\r\n');
    await command("printf '%s\\000' 'a b' '' | xargs -0 -I@ echo '[@]'", '\r\n[a b]\r\n[]\r\n');
    await command("printf '%125s%s' '' '\"across reads\" next' | xargs -n1", '\r\nacross reads\r\nnext\r\n');
    await command("echo '" + 'x'.repeat(83) + "' | xargs -I@ echo '@@'", 'replaced arguments exceed the batch limit');
    await command('echo $?', '\r\n1\r\n');
    await command('echo x | xargs -n1 -I@ echo @', 'usage: xargs');
    await command('echo $?', '\r\n2\r\n');
    await command('write /spool/xreader.c int main(int argc,char **argv){char b[1]; if(read(0,b,1)!=0)return 44; puts(argv[1]); return 0;}', prompt);
    await command('cc -o /spool/xreader /spool/xreader.c', 'cc: wrote /spool/xreader');
    await command('echo alpha beta | xargs -n1 xreader', '\r\nalpha\r\nbeta\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command(`echo '"open' | xargs`, 'xargs: invalid input');
    await command('echo $?', '\r\n1\r\n');
    await command('echo data | xargs missing', 'xargs: cannot execute command');
    await command('echo $?', '\r\n127\r\n');
    await command('mkdir -p "/spool/files to send"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('echo data > "/spool/files to send/a b.txt"', prompt);
    await command('echo data > "/spool/files to send/skip.bin"', prompt);
    const names = await command(`find "/spool/files to send" -name '*.txt' -print0 | xargs -0 printf '<%s>\\n'`,
      '\r\n</spool/files to send/a b.txt>\r\n');
    assert.doesNotMatch(names, /skip\.bin/);
    await command('find "/spool/files to send" -print0 -print', 'usage: find');
    await command('ls -1 "/spool/files to send"', '\r\na b.txt\r\nskip.bin\r\n');
    await command('man 1 xargs | head -n 1', 'XARGS(1)');
  });
  writeFileSync(disk, clean);
  console.log('Passed: xargs batches and substitutes quoted or NUL-delimited records, enforces byte limits, traces on stderr, and keeps stdin private from children.');
}

async function checkCutFields(serial) {
  const clean = readFileSync(disk);
  for (const [name, data] of [['field input', 'a:b:c\r\nunbroken\r\n:a::d\r\nlast:end'], ['tab-fields', 'first\tlast\r\n']]) {
    const input = join(scratch, name);
    writeFileSync(input, data);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, input]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command(`cut -d ':' -f 2 "/spool/field input"`, '\r\nb\r\nunbroken\r\na\r\nend\r\n');
    await command(`cat < "/spool/field input" | cut -f2-3 -d: -s`, '\r\nb:c\r\na:\r\nend\r\n');
    await command(`cut -s -d: -f4 < "/spool/field input"`, '\r\n\r\nd\r\n\r\n');
    await command('cut -f2 /spool/tab-fields', '\r\nlast\r\n');
    await command(`cut -d ':' -f 4-,2,2-3 "/spool/field input"`, '\r\nb:c\r\nunbroken\r\na::d\r\nend\r\n');
    await command('echo abcdefgh | cut -c 7-,3,1-2,2', '\r\nabcgh\r\n');
    await command(`echo abcdef | cut -b '-2,4-5'`, '\r\nabde\r\n');
    await command('echo abc | cut -c 1,65536', 'usage: cut');
    await command('cut -s -c1 /spool/tab-fields', 'usage: cut');
    await command('echo $?', '\r\n1\r\n');
  });
  writeFileSync(disk, clean);
  console.log('Passed: cut selects fields and ranges from quoted files and pipes, preserves empty fields, and handles undelimited lines.');
}

async function checkNativeExpr(serial) {
  const clean = readFileSync(disk);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/expr /usr/src/ports/extra/expr.c', 'cc: wrote /spool/expr');
    await command('cc -o /spool/expr-match /usr/src/ports/extra/expr-match.c', 'cc: wrote /spool/expr-match');
    await command('export PATH=/spool:$PATH', prompt);
    for (const [expression, expected, status] of [
      ["'(' 2 + 3 ')' '*' 4", '\r\n20\r\n', 0],
      ["2 + 3 '*' 4", '\r\n14\r\n', 0],
      ["word '<' zebra", '\r\n1\r\n', 0],
      ["'(' 9 + 1 ')' '<' a", '\r\n1\r\n', 0],
      ["65536 '>' 9999", '\r\n1\r\n', 0],
      ["-2147483648 '<' -65536", '\r\n1\r\n', 0],
      ["-0000 = 00000", '\r\n1\r\n', 0],
      ["0004294967296 = 4294967296", '\r\n1\r\n', 0],
      ["4294967297 '<' 4294967296", '\r\n0\r\n', 1],
      ["0 '|' 'two words'", '\r\ntwo words\r\n', 0],
      ["left '&' ''", '\r\n0\r\n', 1],
      ['-32768', '\r\n-32768\r\n', 0],
      ['-32768 % -1', '\r\n0\r\n', 1],
      ['32767 + 1', 'expr: arithmetic out of range', 2],
      ['-32768 / -1', 'expr: arithmetic out of range', 2],
      ["400 '*' 400", 'expr: arithmetic out of range', 2],
      ['word + 1', 'expr: integer operands required', 2],
      ["'(' 2 + 3", 'expr: invalid expression', 2],
      [String.raw`'X--srcdir=/usr/probe' : '[^=]*=\(.*\)'`, '\r\n/usr/probe\r\n', 0],
      [String.raw`00123 : '[0-9]*' + 1`, '\r\n6\r\n', 0],
      [String.raw`x123 : '[0-9]*'`, '\r\n0\r\n', 1],
      [String.raw`abc : '\(z.*\)' '|' fallback`, '\r\nfallback\r\n', 0],
      [String.raw`aaabc : '\(a*\)abc$'`, '\r\naa\r\n', 0],
      [String.raw`word : '\(bad'`, 'expr: invalid or complex regular expression', 2],
    ]) {
      await command('/spool/expr ' + expression, expected);
      await command('echo $?', `\r\n${status}\r\n`);
    }
    const lines = [
      'int main(void){int r[1];',
      'if(!__builtin_add_overflow(32767,1,r) || r[0]!=-32768) return 1;',
      'if(!__builtin_sub_overflow(-32768,1,r) || r[0]!=32767) return 2;',
      'if(!__builtin_mul_overflow(200,200,r) || r[0]!=-25536) return 3;',
      'if(__builtin_mul_overflow(-120,10,r) || r[0]!=-1200) return 4; return 42;}',
    ];
    for (const [index, line] of lines.entries()) {
      await command((index ? 'append ' : 'write ') + '/spool/checked.c ' + line, prompt);
    }
    await command('cc -o /spool/checked /spool/checked.c', 'cc: wrote /spool/checked');
    await command('/spool/checked', prompt);
    await command('echo $?', '\r\n42\r\n');
    await command('man 1 expr | head -n 4', 'EXPR(1)');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native expr evaluates grouping, arithmetic, comparisons and anchored matches. Signed overflow intrinsics store the wrapped result.');
}

async function checkWcOptions(command) {
  await command('echo alpha beta > "/spool/wc one"', prompt);
  await command('echo solo > /spool/wc-two', prompt);
  const different = await command('wc -clw "/spool/wc one" /spool/wc-two', '\r\n2 3 16 total\r\n');
  assert.ok(different.includes('\r\n1 2 11 /spool/wc one\r\n1 1 5 /spool/wc-two\r\n'), different);
  await command('wc -c /spool/wc one', '\r\n11 /spool/wc one\r\n');
  await command('wc -- /spool/wc-two', '\r\n1 1 5 /spool/wc-two\r\n');
  const input = await command('echo pipe words | wc -lc - /spool/wc-two -', '\r\n2 16 total\r\n');
  assert.ok(input.includes('\r\n1 11 -\r\n1 5 /spool/wc-two\r\n0 0 -\r\n'), input);
  const longest = await command('wc -mlL "/spool/wc one" /spool/wc-two', '\r\n2 16 10 total\r\n');
  assert.ok(longest.includes('\r\n1 11 10 /spool/wc one\r\n1 5 4 /spool/wc-two\r\n'), longest);
  await command('head -c 1400 /dev/zero > /spool/wc-width', prompt);
  await command('echo | cat >> /spool/wc-width', prompt);
  await command('head -c 1600 /dev/zero >> /spool/wc-width', prompt);
  await command('wc -lLc < /spool/wc-width', '\r\n1 3001 1400\r\n');
  await command('echo piped | wc -L', '\r\n5\r\n');
  const missing = await command('wc -wc /spool/nonexistent /spool/wc-two', '\r\n1 5 total\r\n');
  assert.ok(missing.includes('No such file') && missing.includes('\r\n1 5 /spool/wc-two\r\n'), missing);
  await command('echo $?', '\r\n1\r\n');
  await command('wc -q /spool/wc-two', 'usage: wc');
  await command('echo $?', '\r\n2\r\n');
  await command('rm "/spool/wc one"', prompt);
  await command('rm /spool/wc-two /spool/wc-width', prompt);
  console.log('Passed: wc combines count flags and reports the longest complete line across reads, files, and pipes.');
}

async function checkCmpPaths(command) {
  await command('echo x > "/spool/cmp one"', prompt);
  await command('echo x > "/spool/cmp two"', prompt);
  await command('echo abcdef >> "/spool/cmp one"', prompt);
  await command('echo abXdeY >> "/spool/cmp two"', prompt);
  await command('cmp -- "/spool/cmp one" \'/spool/cmp two\'',
    '\r\n/spool/cmp one /spool/cmp two differ: byte 5, line 2\r\n');
  await command('echo $?', '\r\n1\r\n');
  await command('cmp -l "/spool/cmp one" "/spool/cmp two"', '\r\n5 143 130\r\n8 146 131\r\n');
  await command('echo $?', '\r\n1\r\n');
  await command('cmp "/spool/cmp one" "/spool/cmp two" 2 2',
    '\r\n/spool/cmp one /spool/cmp two differ: byte 3, line 1\r\n');
  await command('cmp -l "/spool/cmp one" "/spool/cmp two" "02" 0x2', '\r\n3 143 130\r\n6 146 131\r\n');
  await command('echo abcdef > /spool/cmp-tail', prompt);
  await command('cmp -s "/spool/cmp one" /spool/cmp-tail 2', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cmp -s "/spool/cmp one" "/spool/cmp two" 9 9', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('cmp "/spool/cmp one" "/spool/cmp two" 9 10', '\r\ncmp: EOF on /spool/cmp two\r\n');
  await command('echo $?', '\r\n1\r\n');
  await command('cat "/spool/cmp one" | cmp -s - "/spool/cmp one" 2 2', prompt);
  await command('echo $?', '\r\n0\r\n');
  for (const invalid of ['09', '0x', '-1', '4294967296', '0x100000000', '2 2 2']) {
    await command('cmp "/spool/cmp one" "/spool/cmp two" ' + invalid, 'usage: cmp');
    await command('echo $?', '\r\n2\r\n');
  }
  const quiet = await command('cmp -s "/spool/cmp one" "/spool/cmp two"', prompt);
  assert.doesNotMatch(quiet, /differ:|EOF/);
  await command('echo $?', '\r\n1\r\n');
  await command('echo x > /spool/cmp-short', prompt);
  await command('cmp "/spool/cmp one" /spool/cmp-short', '\r\ncmp: EOF on /spool/cmp-short\r\n');
  await command('cmp /spool/cmp-short "/spool/cmp one"', '\r\ncmp: EOF on /spool/cmp-short\r\n');
  await command('cmp -s "/spool/cmp one" "/spool/cmp one"', prompt);
  await command('echo $?', '\r\n0\r\n');
  const identical = await command('cmp -l "/spool/cmp one" "/spool/cmp one"', prompt);
  assert.doesNotMatch(identical, /\r\n\d/);
  await command('echo $?', '\r\n0\r\n');
  await command('rm "/spool/cmp one"', prompt);
  await command('rm "/spool/cmp two"', prompt);
  await command('rm /spool/cmp-short /spool/cmp-tail', prompt);
  console.log('Passed: cmp opens quoted paths, reports first or all differences, names the shorter file, and supports silent status.');
}

async function checkCmpSpans(serial) {
  const clean = readFileSync(disk);
  const original = Buffer.from(('x'.repeat(63) + '\n').repeat(1016));
  const changed = Buffer.from(original);
  const mismatch = changed.length - 512;
  changed[mismatch] = 10;
  try {
    for (const [name, bytes] of [['cmp-span-one', original], ['cmp-span-two', changed]]) {
      const path = join(scratch, name);
      writeFileSync(path, bytes);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
    }
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const one = '/spool/cmp-span-one';
      const two = '/spool/cmp-span-two';
      const position = 'byte ' + (mismatch + 1) + ', line ' + (mismatch / 64 + 1);
      await command(`cmp ${one} ${two}`, `${one} ${two} differ: ${position}\r\n`);
      await command(`cmp ${two} ${one}`, `${two} ${one} differ: ${position}\r\n`);
      await command(`cmp ${one} ${two} ${mismatch - 2} ${mismatch - 2}`,
        `${one} ${two} differ: byte 3, line 2\r\n`);
      await command(`cmp -s ${one} ${two} ${mismatch + 1} ${mismatch + 1}`, prompt);
      await command('echo $?', '\r\n0\r\n');
      await command(`cmp ${one} ${one}`, prompt);
      await command('echo $?', '\r\n0\r\n');
      const archive = '/lib/libc.a';
      const copy = '/spool/cmp-libc.a';
      await command(`cp ${archive} ${copy}`, prompt);
      await command('echo $?', '\r\n0\r\n');
      for (const [left, right] of [[archive, copy], [copy, archive], [archive, archive]]) {
        await command(`cmp ${left} ${right}`, prompt);
        await command('echo $?', '\r\n0\r\n');
      }
    });
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: cmp counts bytes and lines across sectors and starts its counters after each input offset.');
}

async function checkShellWait(serial) {
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    await command('man -w kill', '\r\n/usr/share/man/man1/kill.1\r\n');
    await command('man -w wait', '\r\n/usr/share/man/man1/wait.1\r\n');
    async function sleeper(duration) {
      const started = await command('sleep ' + duration + ' &', 'started PID ');
      return started.match(/started PID (\d+)/)[1];
    }
    const first = await sleeper(1);
    const second = await sleeper(2);
    const borrowed = await sleeper(2);
    assert.notEqual(first, second);
    assert.notEqual(borrowed, first);
    assert.notEqual(borrowed, second);
    await command('wait; echo $?', '\r\n0\r\n');
    assert.doesNotMatch(await command('jobs', prompt), /\r\n\d+ ttyv0 /);
    await command('wait ' + first + '; echo $?', '\r\n127\r\n');
    await command('write /tmp/wait-fork.c int main(void){int p,s[1]; sleep(2); p=fork();', prompt);
    await command('append /tmp/wait-fork.c if(p==-1){puts("worker slot still occupied"); return 1;}', prompt);
    await command('append /tmp/wait-fork.c if(!p) return 0;', prompt);
    await command('append /tmp/wait-fork.c if(waitpid(p,s,0)!=p || s[0]) return 2;', prompt);
    await command('append /tmp/wait-fork.c puts("reused completed job slot"); return 0;}', prompt);
    await command('cc -o /tmp/wait-fork /tmp/wait-fork.c', 'cc: wrote /tmp/wait-fork');
    await command('/tmp/wait-fork &', 'started PID ');
    await sleeper(1);
    await command('wait', '\r\nreused completed job slot\r\n');
    await command('rm /tmp/wait-fork.c /tmp/wait-fork', prompt);
    const stopped = await sleeper(30);
    await command('stop ' + stopped, prompt);
    await sleeper(1);
    await command('wait; echo $?', '\r\n148\r\n');
    const jobs = await command('jobs', prompt);
    assert.match(jobs, new RegExp('\\r\\n' + stopped + ' ttyv0 [TSW] '));
    assert.equal((jobs.match(/\r\n\d+ ttyv0 /g) ?? []).length, 1);
    await command('kill ' + stopped, prompt);
    await command('wait ' + stopped + '; echo $?', '\r\n143\r\n');
    const continuing = await sleeper(30);
    const alsoRunning = await sleeper(30);
    const waiting = 'wait ' + continuing + ' ' + alsoRunning;
    await command(waiting, waiting, false);
    guest.stdin.write('\x03');
    await expect(prompt);
    await command('echo $?', '\r\n130\r\n');
    const remaining = await command('jobs', prompt);
    for (const pid of [continuing, alsoRunning])
      assert.match(remaining, new RegExp('\\r\\n' + pid + ' ttyv0 [RSW] '));
    await command('kill ' + continuing + ' ' + alsoRunning, prompt);
    await command(waiting, prompt);
    assert.doesNotMatch(await command('jobs', prompt), /\r\n\d+ ttyv0 /);
    await command('kill -l', '\r\nINT KILL TERM STOP CONT\r\n');
    await command('kill -l 137', '\r\nKILL\r\n');
    await command('kill -l 19', '\r\nCONT\r\n');
    const signalled = await sleeper(30);
    await command('kill -0 ' + signalled + '; echo $?', '\r\n0\r\n');
    await command('kill -0 1; echo $?', '\r\n1\r\n');
    await command('kill -s STOP ' + signalled + '; echo $?', '\r\n0\r\n');
    assert.match(await command('jobs', prompt), new RegExp('\\r\\n' + signalled + ' ttyv0 [TSW] '));
    await command('kill -19 ' + signalled + '; echo $?', '\r\n0\r\n');
    await command('kill -s sigint ' + signalled + '; echo $?', '\r\n0\r\n');
    await command('wait ' + signalled + '; echo $?', '\r\n130\r\n');
    const killed = await sleeper(30);
    await command('kill -9 ' + killed + '; echo $?', '\r\n0\r\n');
    await command('wait ' + killed + '; echo $?', '\r\n137\r\n');
    await command('kill -s unknown 1', 'usage: kill');
    await command('echo $?', '\r\n2\r\n');
    await command('kill -l 65545', 'usage: kill');
    await command('echo $?', '\r\n2\r\n');
    const batchFirst = await sleeper(30);
    const batchSecond = await sleeper(30);
    const partialKill = await command('kill -s TERM "%' + batchFirst + '" 1 ' + batchSecond + '; echo $?', '\r\n1\r\n');
    assert.match(partialKill, /\r\nkill: cannot signal PID 1\r\n/);
    await command('wait 1 ' + batchFirst + ' ' + batchSecond + '; echo $?', '\r\n143\r\n');
    assert.doesNotMatch(await command('jobs', prompt), /\r\n\d+ ttyv0 /);
    const interruptedChild = await sleeper(30);
    const terminatedChild = await sleeper(30);
    await command('kill -INT ' + interruptedChild, prompt);
    await command('kill ' + terminatedChild, prompt);
    await command('wait ' + interruptedChild + ' ' + terminatedChild + '; echo $?', '\r\n143\r\n');
    assert.doesNotMatch(await command('jobs', prompt), /\r\n\d+ ttyv0 /);
    const buffered = await sleeper(2);
    await command('wait ' + buffered, 'wait ' + buffered, false);
    guest.stdin.write('echo buffered input\r');
    await expect('\r\nbuffered input\r\n');
  });
  console.log('Passed: wait collects borrowed worker slots, preserves stopped jobs, and handles Ctrl-C without killing a child.');
  console.log('Passed: kill resolves BSD signal names and numbers, checks job ownership, and records INT and KILL statuses.');
  console.log('Passed: kill and wait accept PID lists, and wait returns the last child status.');
}

async function checkShellParameters(serial) {
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const process = await command('echo "shell=$$"', prompt);
    const pid = process.match(/\r\nshell=([1-9][0-9]*)\r\n/)[1];
    await command('echo "shell=${$} last=$!"', '\r\nshell=' + pid + ' last=\r\n');
    await command('sh -c \'echo "$$ $#: ${#0} ${#1} ${#2} ${#3}"\' demo "two words" ""',
      '\r\n' + pid + ' 2: 4 9 0 0\r\n');
    await command('VALUE="a b c"', prompt);
    await command('echo "${#VALUE} ${#MISSING} ${MISSING:-${#VALUE}} ${#}"', '\r\n5 0 5 0\r\n');
    await command('${MISSING+false} echo leading-expansion', '\r\nleading-expansion\r\n');
    await command('${VALUE+false} echo suppressed', prompt);
    await command('echo $?', '\r\n1\r\n');
    await command('${MISSING}', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('PAIR="QUOTED=space and = equals"', prompt);
    await command('export "$PAIR" "EMPTY="', prompt);
    await command('printenv QUOTED', '\r\nspace and = equals\r\n');
    await command('echo "${EMPTY-unset}:${#EMPTY}"', '\r\n:0\r\n');
    await command('export "NEW=good" "invalid:name"', 'sh: expected NAME or NAME=value');
    await command('echo "${NEW-unset}"', '\r\nunset\r\n');
    await command('unset "QUOTED" "EMPTY"', prompt);
    await command('echo "${QUOTED-unset}:${EMPTY-unset}"', '\r\nunset:unset\r\n');
    await command('false', prompt);
    await command('echo "${?}"', '\r\n1\r\n');
    const job = await command('sleep 1 &', 'started PID ');
    const worker = job.match(/started PID ([1-9][0-9]*)/)[1];
    assert.notEqual(worker, pid);
    await command('echo "last=$! braced=${!}"', '\r\nlast=' + worker + ' braced=' + worker + '\r\n');
    await command('wait "$!"', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('echo "last=$!"', '\r\nlast=' + worker + '\r\n');
    await command('echo "${#VALUE:-bad}"', 'sh: invalid or long parameter expansion');
    await command('echo $?', '\r\n2\r\n');
  });
  console.log('Passed: shell and background PIDs, braced special parameters, and lengths of variables and positional arguments.');
}

async function checkShellFunctions(serial) {
  const clean = readFileSync(disk);
  const script = join(scratch, 'functions.sh');
  const broken = join(scratch, 'bad-function.sh');
  const large = join(scratch, 'large-function.sh');
  const extended = join(scratch, 'extended-function.sh');
  const excessive = join(scratch, 'excess-function.sh');
  writeFileSync(script, [
    'step () { shift; echo "step:$#:$1"; return 7; }',
    'work ()', '{',
    '  echo "inside:$#:$1:$0"',
    '  step one two', '  echo "step-exit:$?:$1"',
    '  result=kept', '  return 17', '}',
    'if false; then', '  skipped () { echo unreachable; }', 'fi',
    'type work', 'command -v work',
    'work "two words" next', 'echo "outer:$?:$#:$1:$result"',
    'type skipped', 'echo "skipped-status:$?"',
    'if true; then', '  false', '  branch () { :; }', 'fi', 'echo "branch-result:$?"',
    "sh -c 'command -v work'", 'echo "child-result:$?"',
    'command -v work', 'echo "parent-result:$?"',
    'reader () { cat; }', 'producer () { echo inside pipe; }',
    'document () {', "  cat <<'STOP'", '}', '$1', 'STOP', '}',
    'echo piped | reader', 'producer | grep pipe', 'document literal',
    'document literal | cat',
    'case yes in',
    '  no) unused ()', '  {', '    echo unreachable', '  } ;;',
    '  yes) selected ()', '  {', '    command echo "case:$1"', '  } ;;',
    '  *) unused_again () { echo unreachable; } ;;',
    'esac',
    'selected two',
    'type unused unused_again',
    'case inline in inline) inline () { :; command echo inline-case; } ;; esac',
    'inline',
    'case last in last) last ()', '{', '  command echo last-case', '} ;; esac',
    'last',
    'set -e',
    'case yes in', '  yes) false && echo unreachable ;;',
    '  no) skipped_failure () { echo unreachable; } ;;', 'esac',
    'set +e',
    'echo () { command echo "shadow:$1"; }',
    'echo one', 'command echo builtin', 'command echo functions-done', '',
  ].join('\n'));
  writeFileSync(broken, 'bad () {\necho unreachable\n');
  function paddedBody(length, message) {
    const marker = 'echo ' + message + '\n';
    const comments = ('# ' + 'a'.repeat(97) + '\n').repeat(Math.floor((length - marker.length - 2) / 100));
    const finalComment = '#'.padEnd(length - comments.length - marker.length - 1, 'b');
    const body = comments + finalComment + '\n' + marker;
    assert.equal(Buffer.byteLength(body), length);
    return body;
  }
  const body = paddedBody(2047, 'extended-function-ran');
  writeFileSync(large, 'body () {\n' + paddedBody(1023, 'long-function-ran') + '}\nbody\n');
  writeFileSync(extended, 'body () {\n' + body + '}\nbody\n');
  writeFileSync(excessive, 'body () {\n' + body.slice(0, -1) + ' \n}\nbody\n');
  try {
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'functions.sh', script]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad-function.sh', broken]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'large-function.sh', large]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'extended-function.sh', extended]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'excess-function.sh', excessive]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const output = await command('sh /usr/functions.sh caller', '\r\nfunctions-done\r\n');
      for (const line of ['work is a shell function', 'work', 'inside:2:two words:/usr/functions.sh',
        'step:1:two', 'step-exit:7:two words', 'outer:17:1:caller:kept', 'skipped-status:1',
        'branch-result:0', 'child-result:1', 'parent-result:0',
        'piped', 'inside pipe', '$1', 'case:two', 'unused: not found',
        'unused_again: not found', 'inline-case', 'last-case', 'shadow:one', 'builtin']) {
        assert.ok(output.includes('\r\n' + line + '\r\n'), output);
      }
      assert.equal(output.split('\r\n$1\r\n').length, 2, output);
      assert.match(output, /sh: invalid, incomplete, or oversized here-document/);
      assert.doesNotMatch(output, /unreachable|No such file/);
      const malformed = await command('sh /usr/bad-function.sh', 'sh: invalid function body');
      assert.doesNotMatch(malformed, /unreachable/);
      await command('echo $?', '\r\n2\r\n');
      await command('sh /usr/large-function.sh', '\r\nlong-function-ran\r\n');
      await command('type work', 'work: not found');
    });
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('sh /usr/extended-function.sh', '\r\nextended-function-ran\r\n');
      const overflow = await command('sh /usr/excess-function.sh', 'sh: invalid function body or over 2047 bytes');
      assert.doesNotMatch(overflow, /extended-function-ran/);
      await command('echo $?', '\r\n2\r\n');
    }, 10000, '8M');
  } finally {
    writeFileSync(disk, clean);
  }
  console.log('Passed: shell functions preserve caller arguments, inherit pipeline input, and can be bypassed with command.');
}

async function checkNativeTr(serial) {
  const clean = readFileSync(disk);
  const path = join(scratch, 'tr-input');
  const row = Buffer.from(Array.from({ length: 256 }, (_, i) => i));
  const input = Buffer.concat([Buffer.alloc(130, 97), row, row, Buffer.alloc(370, 97)]);
  writeFileSync(path, input);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'tr-input', path]);
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    await command('echo hello | tr a-z A-Z', '\r\nHELLO\r\n');
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await command('mkdir -p /spool/bin', prompt);
    await command('cc -o /spool/bin/tr /usr/src/ports/extra/tr.c', 'cc: wrote /spool/bin/tr');
    await command('export PATH=/spool/bin:/bin:/usr/bin', prompt);
    await command("echo MacBSD286 | tr '[:upper:]' '[:lower:]'", '\r\nmacbsd286\r\n');
    await command('echo aaabbbccc | tr -ds b ac', '\r\nac\r\n');
    await command('echo abc | tr a-c x', '\r\nxxx\r\n');
    await command("echo 'AB 302 cd' | tr -cs '[:alpha:]' '\\012'", '\r\nAB\r\ncd\r\n');
    await command("echo 'a b-c' | tr 'a [:lower:]' '__[:upper:]'", '\r\nA_B-C\r\n');
    await command("echo a | tr '[:nonesuch:]' A", 'tr: invalid character set');
    await command('echo $?', '\r\n1\r\n');
    await command('write /tmp/tr-text classic', prompt);
    await command('tr a-z A-Z /tmp/tr-text', '\r\nCLASSIC\r\n');
    const translated = input.map(byte => byte === 0 ? 65 : byte === 255 ? 66 : byte);
    const printable = input.filter(byte => 32 <= byte && byte <= 126);
    for (const [options, expected] of [
      ["-s '\\000\\377' 'AB'", translated],
      ["-s a", input.filter((byte, i) => byte !== 97 || !i || input[i - 1] !== 97)],
      ["-cd '[:print:]'", printable],
      ["-Cdu '[:print:]'", printable],
    ]) {
      await command(`tr ${options} < /spool/tr-input > /spool/tr-output`, prompt);
      await command('echo $?', '\r\n0\r\n');
      const encoded = await command('uuencode /spool/tr-output TR.BIN', '\r\nend\r\n');
      assert.deepEqual(decodeUu(encoded, 'TR.BIN'), expected);
    }
    await command('man 1 tr', 'TR(1)');
  });
  writeFileSync(disk, clean);
  console.log('Passed: native tr translates ASCII classes and all byte values, squeezes across reads, and keeps the legacy file operand.');
}

async function checkShellRead(serial) {
  const clean = readFileSync(disk);
  const source = join(scratch, 'read-input');
  writeFileSync(source, '  first input line  \r\n' + 'second line\n'.repeat(100));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'read-input', source]);
  writeFileSync(source, 'x'.repeat(160) + '\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'read-long', source]);
  writeFileSync(source, 'left\\\r\nright\\ word\r\n' + 'ignored\n'.repeat(200));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'read-escaped', source]);
  writeFileSync(source, 'alpha be\\\r\nta\r\n  one two three\nback\\slash\nfinal');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'read-descriptor', source]);
  writeFileSync(source, 'first\nsecond\nthird\n');
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'read-redirect', source]);
  writeFileSync(source, [
    '#include <unistd.h>',
    'int main(void) { char buf[2];',
    'return read(0, buf, 2) != 2 || buf[0] != 115 || buf[1] != 101; }',
    '',
  ].join('\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'read-redirect.c', source]);
  await withGuest(serial, async (guest, expect, command) => {
    await expect(prompt);
    const redirected = await command('read -p "unused prompt" R < /spool/read-input', prompt);
    assert.doesNotMatch(redirected, /\r\nunused prompt/);
    await command('echo "$? [$R]"', '\r\n0 [first input line]\r\n');
    await command("echo '  alpha  beta   gamma  delta ' | read FIRST SECOND TAIL", prompt);
    await command('echo "$? [$FIRST] [$SECOND] [$TAIL]"', '\r\n0 [alpha] [beta] [gamma  delta]\r\n');
    await command('echo solo | read FIRST SECOND TAIL', prompt);
    await command('echo "$? [$FIRST] [$SECOND] [$TAIL]"', '\r\n0 [solo] [] []\r\n');
    await command('echo next | read FIRST HOME', 'sh: read-only variable');
    await command('echo "$? [$FIRST]"', '\r\n1 [solo]\r\n');
    await command('echo next | read FIRST bad-name', 'usage: read');
    await command('echo "$? [$FIRST]"', '\r\n2 [solo]\r\n');
    await command('read FIRST TAIL < /spool/read-input', prompt);
    await command('echo "$? [$FIRST] [$TAIL]"', '\r\n0 [first] [input line]\r\n');
    await command('read R < /spool/read-long', 'read: line too long');
    await command('echo "$? [$R]"', '\r\n1 [first input line]\r\n');
    await command("echo '   literal \\backslash  ' | read -r R", prompt);
    await command('echo "$? [$R]"', '\r\n0 [literal \\backslash]\r\n');
    await command("echo '\\ left\\ space\\ ' | read R", prompt);
    await command('echo "$? [$R]"', '\r\n0 [ left space ]\r\n');
    await command('read R < /spool/read-escaped', prompt);
    await command('echo "$? [$R]"', '\r\n0 [leftright word]\r\n');
    await command('read -r R < /spool/read-escaped', prompt);
    await command('echo "$? [$R]"', '\r\n0 [left\\]\r\n');
    await command('exec 3< /spool/read-descriptor', prompt);
    await command('exec 4<&3', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('read -u 3 R', prompt);
    await command('echo "$? [$R]"', '\r\n0 [alpha beta]\r\n');
    await command('read -r -u 4 FIRST TAIL', prompt);
    await command('echo "$? [$FIRST] [$TAIL]"', '\r\n0 [one] [two three]\r\n');
    await command('read -r -u 3 R', prompt);
    await command('echo "$? [$R]"', '\r\n0 [back\\slash]\r\n');
    await command('read -u 4 R', prompt);
    await command('echo "$? [$R]"', '\r\n1 [final]\r\n');
    await command('exec 3<&-', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('read -u 3 R', 'No such file');
    await command('echo "$? [$R]"', '\r\n1 [final]\r\n');
    await command('read -u 10 R', 'usage: read');
    await command('echo "$? [$R]"', '\r\n2 [final]\r\n');
    await command('exec 4<&-', prompt);
    await command('cc -o /spool/read-one /spool/read-redirect.c', 'cc: wrote /spool/read-one');
    await command('exec 3< /spool/read-redirect', prompt);
    await command('read FDLINE<&3', prompt);
    await command('echo "$? [$FDLINE]"', '\r\n0 [first]\r\n');
    await command('/spool/read-one <&3', prompt);
    await command('echo $?', '\r\n0\r\n');
    await command('read FDLINE <&3', prompt);
    await command('echo "$? [$FDLINE]"', '\r\n0 [cond]\r\n');
    await command('cat<&3 | cksum', '\r\n451243482 6\r\n');
    for (const head of ['head -n 1', 'head -c 6']) {
      await command('exec 3< /spool/read-redirect', prompt);
      await command(head + ' <&3', 'first\r\n');
      await command('read FDLINE <&3', prompt);
      await command('echo "$? [$FDLINE]"', '\r\n0 [second]\r\n');
    }
    await command('exec 3< /spool/read-redirect', prompt);
    await command('tail -n 2 <&3', 'second\r\nthird\r\n');
    await command('exec 3<&-', prompt);
    await command('cat <&3', 'sh: bad file descriptor');
    await command('echo $?', '\r\n1\r\n');
    await command("echo -n 'one:two:tail' > /spool/read-parts", prompt);
    await command('exec 4< /spool/read-parts', prompt);
    await command('read -r -d : -u 4 FIRST', prompt);
    await command('read -r -d : -u 4 SECOND', prompt);
    await command('read -r -d : -u 4 TAIL', prompt);
    await command('echo "$? [$FIRST] [$SECOND] [$TAIL]"', '\r\n1 [one] [two] [tail]\r\n');
    await command('exec 4<&-', prompt);
    await command(String.raw`echo -n 'left\:right:' | read -d : RECORD`, prompt);
    await command('echo "$? [$RECORD]"', '\r\n0 [left:right]\r\n');
    await command('mkdir -p /spool/read-items', prompt);
    await command('write "/spool/read-items/space name" demo', prompt);
    await command('find "/spool/read-items/space name" -print0 | read -r -d "" RECORD', prompt);
    await command('echo "$? [$RECORD]"', '\r\n0 [/spool/read-items/space name]\r\n');
    await command('exec 5< /dev/tty', prompt);
    const fdBefore = performance.now();
    await command('read -u 5 -t 1 R', prompt);
    assert.ok(performance.now() - fdBefore >= 700, 'read from a descriptor timed out early');
    await command('echo "$? [$R]"', '\r\n1 [final]\r\n');
    await command('exec 5<&-', prompt);
    await command('IFS=" :"', prompt);
    await command("echo '  first : : tail  : more : ' | read FIRST SECOND TAIL", prompt);
    await command('echo "$? [$FIRST] [$SECOND] [$TAIL]"', '\r\n0 [first] [] [tail  : more :]\r\n');
    await command("echo 'first : second :' | read FIRST SECOND", prompt);
    await command('echo "$? [$FIRST] [$SECOND]"', '\r\n0 [first] [second]\r\n');
    await command('IFS=""', prompt);
    await command("echo ' left : right  ' | read FIRST SECOND", prompt);
    await command('echo "$? [$FIRST] [$SECOND]"', '\r\n0 [ left : right  ] []\r\n');
    await command('IFS=:', prompt);
    await command("echo 'first\\:second:third\\:' | read FIRST TAIL", prompt);
    await command('echo "$? [$FIRST] [$TAIL]"', '\r\n0 [first:second] [third:]\r\n');
    await command("echo 'left:next:tail' | read IFS SECOND TAIL", prompt);
    await command('echo "$? [$IFS] [$SECOND] [$TAIL]"', '\r\n0 [left] [next] [tail]\r\n');
    await command('unset IFS', prompt);
    await command('echo -n no-newline > /tmp/read-noeol', prompt);
    await command('read R < /tmp/read-noeol', prompt);
    await command('echo "$? [$R]"', '\r\n1 [no-newline]\r\n');
    await command('read -d : -p "Delimited? " R', '\r\nDelimited? ', false);
    guest.stdin.write('one\r\ntwo:');
    await expect(prompt);
    await command('echo "$? [$R]"', '\r\n0 [one\r\ntwo]\r\n');
    await command('read -p "Value? " R', '\r\nValue? ', false);
    guest.stdin.write('  alpha betz\x08a \r');
    await expect(prompt);
    await command('echo "$? [$R]"', '\r\n0 [alpha beta]\r\n');
    await command('read -p "Join? " R', '\r\nJoin? ', false);
    guest.stdin.write('part\\\r\nrest\r');
    await expect(prompt);
    await command('echo "$? [$R]"', '\r\n0 [partrest]\r\n');
    await command('read -p "Cancel? " R', '\r\nCancel? ', false);
    guest.stdin.write('\x03');
    await expect(prompt);
    await command('echo "$? [$R]"', '\r\n130 [partrest]\r\n');
    await command('read -t 328 R', 'usage: read');
    await command('echo "$? [$R]"', '\r\n2 [partrest]\r\n');
    const before = performance.now();
    await command('read -t 1 -p "Wait? " R', '\r\nWait? \r\n');
    assert.ok(performance.now() - before >= 700, 'read timed out before its deadline');
    await command('echo "$? [$R]"', '\r\n1 [partrest]\r\n');
    await command('read -t 1 -p "Start? " R', '\r\nStart? ', false);
    guest.stdin.write('b');
    await expect('\r\nStart? b', false);
    await pause(1200);
    guest.stdin.write('eyond\r');
    await expect(prompt);
    await command('echo "$? [$R]"', '\r\n0 [beyond]\r\n');
    await command('read -p "EOF? " R', '\r\nEOF? ', false);
    guest.stdin.write('\x04');
    await expect(prompt);
    await command('echo "$? [$R]"', '\r\n1 []\r\n');
  }, 12000, '6M');
  writeFileSync(disk, clean);
  console.log('Passed: read assigns lines or fields from CF, pipes, and the console and handles EOF, limits, and interrupts.');
  console.log('Passed: read -u shares descriptor positions and honors EOF and the initial timeout.');
  console.log('Passed: read honors custom and empty IFS, preserves empty fields and the final remainder, and can assign IFS itself.');
  console.log('Passed: read protects escaped separators and joins continued DOS and terminal lines, while read -r keeps backslashes.');
  console.log('Passed: read -t bounds the initial wait for terminal input and leaves the variable unchanged on timeout.');
}

async function checkHistory(serial) {
  function entries(output) {
    return output.split('\r\n').flatMap(line => {
      const match = /^(\d+) (.*)$/.exec(line);
      return match ? [[Number(match[1]), match[2]]] : [];
    });
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect(prompt);
    const short = Array.from({ length: 17 }, (_, index) => 'echo short-' + (index + 1));
    for (const line of short) await command(line, '\r\n' + line.slice(5) + '\r\n');
    const available = entries(await command('history', '\r\n18 history\r\n'));
    assert.deepEqual(available.map(([, line]) => line), [...short.slice(2), 'history']);
    assert.deepEqual(available.map(([number]) => number), Array.from({ length: 16 }, (_, index) => index + 3));

    const long = Array.from({ length: 7 }, (_, index) => 'echo long-' + (index + 1) + ' ' + 'x'.repeat(133));
    for (const line of long) await command(line, '\r\n' + line.slice(5) + '\r\n');
    const bounded = entries(await command('history', '\r\n26 history\r\n'));
    assert.deepEqual(bounded.map(([, line]) => line), [...long.slice(4), 'history']);
    const limited = entries(await command('history 2', '\r\n27 history 2\r\n'));
    assert.deepEqual(limited, [[26, 'history'], [27, 'history 2']]);
    await command('history bad', 'usage: history');
    await command('echo $?', '\r\n2\r\n');
    await command('export PATH=/spool:/bin:/sbin', prompt);
    for (const line of long) await command(line, '\r\n' + line.slice(5) + '\r\n');
    await command('echo "$PATH"', '\r\n/spool:/bin:/sbin\r\n');
  });
  console.log('Passed: history retains sixteen short entries or the newest long entries that fit, and honors a count.');
}

async function checkShutdown(serial) {
  const clean = readFileSync(disk);
  try {
    await withGuest(serial, async (guest, expect, command) => {
      await expect(prompt);
      await command('which shutdown', '\r\n/sbin/shutdown\r\n');
      await command('shutdown -r +1', 'System will reboot after a 1 minute wait.', false);
      await pause(200);
      guest.stdin.write('\x03');
      await expect(prompt);
      await command('echo $?', '\r\n130\r\n');
      await command('shutdown -h now', 'System halted', false);
    });
  } finally {
    // Halt saves login history. Later tests need the original log banks.
    writeFileSync(disk, clean);
  }
  console.log('Passed: shutdown warns users, cancels a countdown on Ctrl-C, and halts from the console.');
}

try {
  // Keep the boot fixtures and later native comparisons on the same build.
  copyFileSync(kernelInput, kernel);
  copyFileSync(listingInput, listing);
  copyFileSync('build/cf-mbr.bin', mbr);
  if (shell) copyFileSync(shellInput, shell);
  if (serverShell) copyFileSync(serverShellInput, serverShell);
  const diskLayout = wide ? '--cf-wide' : directories ? '--cf-dirs' : '--cf';
  execFileSync(process.execPath, ['tools/mkbuilddisk.mjs', diskLayout, partition,
    kernel, listing, ...[shell, serverShell].filter(Boolean)], { stdio: 'inherit' });
  const fromHost = join(scratch, 'host.bin');
  const toHost = join(scratch, 'guest.bin');
  const editorInput = join(scratch, 'editor-in.txt');
  const editorOutput = join(scratch, 'editor-out.txt');
  const sourceFile = join(scratch, 'source.c');
  const scriptFile = join(scratch, 'startup.sh');
  const badScript = join(scratch, 'bad-script.sh');
  const flowScript = join(scratch, 'flow.sh');
  const hereScript = join(scratch, 'here.sh');
  const hereBad = join(scratch, 'here-bad.sh');
  const caseBad = join(scratch, 'case-bad.sh');
  const argsScript = join(scratch, 'args.sh');
  const shiftScript = join(scratch, 'shift.sh');
  const wrongScript = join(scratch, 'wrong.sh');
  const hereSource = [
    '#include <stdio.h>', '/*',
    ...Array.from({ length: 17 }, () => 'Source text carried in a here-document. '.repeat(3)),
    '', '*/', 'int main(void) { puts("literal $VALUE"); return 54; }',
  ];
  const hereChunk = 'text expanded inside the document '.repeat(3);
  const hereExpandedSource = '[' + hereChunk.repeat(9) + ']\n';
  const fixture = Buffer.from(Array.from({ length: maxFileBytes }, (_, offset) => (offset * 23) & 255));
  const editorLines = shell ? 122 : 62;
  let editorText = Array.from({ length: editorLines }, (_, line) =>
    `Line ${line + 1} from a file on the CF partition.\r\n`).join('');
  if (shell) editorText = editorText.slice(0, -2).padEnd(5935, 'x') + '\r\n';
  assert.ok(editorText.length > 1288 && editorText.length + 14 <= (shell ? 5951 : 2815));
  writeFileSync(fromHost, fixture);
  writeFileSync(editorInput, editorText);
  writeFileSync(sourceFile, '/* ' + 'comment '.repeat(200) + '*/\r\nint main(void){return 53;}\r\n');
  writeFileSync(scriptFile, [
    'echo first line', 'wc -l /spool/editor.txt',
    ...Array.from({ length: 13 }, () => '# ' + 'comment '.repeat(10)),
    'echo survived a disk refill', 'exit', 'echo skipped after exit',
  ].join('\r\n'));
  writeFileSync(badScript, 'echo ' + 'x'.repeat(159) + '\n');
  writeFileSync(flowScript, [
    'if test -f /spool/source.c', 'then', 'echo outer selected',
    'if false', 'then', 'echo skipped inner', 'else', 'echo inner else selected', 'fi',
    'else', 'echo skipped outer else', 'fi',
    'if false', 'then', 'if true', 'then', 'echo skipped nested', 'else',
    'echo skipped nested else', 'fi', 'fi', 'echo $?',
    'false', 'echo $?',
    ...(shell ? [
      'CC=${CC:-cc}',
      'if [ -x /missing-compiler ]; then', 'echo skipped missing compiler',
      'elif [ "semi;colon" = \'semi;colon\' ]; then', '$CC /spool/source.c', './a.out',
      'elif no-such-command; then', 'echo skipped later compiler',
      'else', 'echo skipped fallback', 'fi', 'echo "compiler-status=$?"',
      'if true; then', 'false', 'elif no-such-command; then', 'echo skipped later arm',
      'fi', 'echo "branch-status=$?"', 'unset CC',
    ] : []),
  ].join('\r\n'));
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', partition, 'host.bin', fromHost]);
  execFileSync(process.execPath, ['tools/mkcfboot.mjs', disk,
    mbr, partition], { stdio: 'inherit' });
  assert.match(execFileSync(process.execPath, ['tools/cfspool.mjs', 'check', disk], { encoding: 'utf8' }),
    /Verified \d+ kernel sectors, \d+ spool groups, and \d+ spool entries/);
  const names = execFileSync(process.execPath, ['tools/cfspool.mjs', 'ls', disk], { encoding: 'utf8' });
  assert.equal(names, maxFileBytes + '\thost.bin\n');
  const duplicate = spawnSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'host.bin', fromHost]);
  assert.equal(duplicate.status, 1);
  assert.match(duplicate.stderr.toString(), /File exists: host\.bin/);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'editor.txt', editorInput]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'source.c', sourceFile]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'run.sh', scriptFile]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad.sh', badScript]);
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'flow.sh', flowScript]);
  if (shell) {
    writeFileSync(hereScript, [
      'if false; then', 'cat << SKIP > /spool/skip-here', 'fi', 'else', 'SKIP', 'fi',
      "cat >/spool/config-probe.c <<'SOURCE'", ...hereSource, 'SOURCE',
      'CC=${CC:-cc}', '$CC -o /spool/config-probe /spool/config-probe.c',
      '/spool/config-probe', 'echo "probe-status=$?"',
      'cat << MATCH | grep literal', 'other line', 'literal match', 'MATCH',
      'HERE_NAME=moon', 'cat <<EXPAND', '"$HERE_NAME" $((6*7))',
      'literal \\$HERE_NAME \\x \\\\', 'joined \\', 'line', 'EXPAND',
      "cat <<E''OF", '$HERE_NAME', 'EOF',
      'cat <<-TABS', '\t\t$HERE_NAME tabs', '\tTABS',
      "HERE_CHUNK='" + hereChunk + "'",
      'cat > /spool/here-expanded << EXPANDED',
      '[' + '${HERE_CHUNK}'.repeat(9) + ']', 'EXPANDED',
      'unset CC HERE_CHUNK', '',
    ].join('\r\n'));
    writeFileSync(hereBad, 'cat > /spool/here-partial << STOP\nnever complete\n');
    writeFileSync(caseBad, [
      'case example in', 'example)', "VALUE='", 'x'.repeat(120), 'y'.repeat(120), "'",
      'echo unreachable', ';;', 'esac', '',
    ].join('\n'));
    writeFileSync(argsScript, [
      '#!/bin/sh', ...Array.from({ length: 40 }, () => '# ' + 'comment '.repeat(12)),
      'echo "name=$0 first=[$1] second=[$2] count=$#"',
      'echo "${2:-empty} ${3-default}"', 'exit "${3:-7}"', 'echo unreachable after exit', '',
    ].join('\n'));
    writeFileSync(shiftScript, [
      'shift 0', 'echo "zero $?: [$1] count=$#"',
      'shift 9', 'echo "range $?: [$1] count=$#"',
      'shift invalid', 'echo "invalid $?: [$1] count=$#"',
      'shift', 'echo "one $?: [$1] [$2] count=$#"',
      'shift "2"', 'echo "two $?: [$1] count=$#"',
      'shift', 'echo "empty $?: [$1] count=$# script=$0"',
      'set -- "new words" "" -dash', 'echo "set $?: [$1] [$2] [$3] count=$#"',
      'set -- 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16', 'echo "set error $?: [$1] count=$#"',
      'shift', 'echo "set shifted $?: [$1] [$2] count=$#"',
      'set --', 'echo "cleared $?: [$1] count=$# script=$0"', '',
      'set dummy gcc "two words"', 'echo "plain set $?: [$2] [$3] count=$#"',
      'set -- "new words" "" \'x|y;z\\w"\'',
      '/spool/arg-probe "$@"', 'echo "forward $?: count=$#"',
      'shift 3', '/spool/arg-probe "$@"', 'echo "forward empty $?: count=$#"',
      'set -- 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15',
      'echo "wide set: $#:${10}:${15}"', 'shift 9', 'echo "wide shift: $#:$1:$6"',
      "echo '$@'", '',
    ].join('\n'));
    writeFileSync(wrongScript, '#!/bin/false\necho unsupported interpreter ran\n');
  }
  const checksum = execFileSync('cksum', [fromHost], { encoding: 'utf8' })
    .trim().split(/\s+/, 2).join(' ');
  const serial = ['-monitor', 'none', '-serial', 'stdio'];
  if (shell) {
    await checkFstab(serial);
    if (wide) await checkCatalogTextSwap(serial, diskLayout);
    await checkWorkerHeap(serial);
    await checkOrphanWorkers(serial);
    await checkLargeExecStaging(serial);
    await checkAllocator(serial);
    await checkResize(serial);
    await checkNativeStreams(serial);
    await checkNativeFdopen(serial);
    await checkFileno(serial);
    await checkNativeFormatting(serial);
    await checkNativeBlockIO(serial);
    await checkNativeStreamStatus(serial);
    await checkNativePushback(serial);
    await checkNativeStreamSeek(serial);
    await checkNativeRev(serial);
    await checkAwkHeap(serial);
    await checkTimePipeline(serial);
    await checkCrossGroupMove(serial);
    await checkHeadTailFiles(serial);
    await checkCmpSpans(serial);
    await checkCksumModes(serial);
    await checkIostat(serial);
    await checkVmstatActivity(serial);
    await checkMd5(serial, fixture);
    await checkSpoolExecMode(serial);
    await checkCEscapes(serial);
    await checkViYank(serial);
    await checkViFind(serial);
    await checkViRead(serial);
    await checkViNumbers(serial);
    await checkViSubstitute(serial);
    await checkIdentity(serial);
    await checkCompactArgs(serial);
    await checkSedAddresses(serial);
    await checkStringMacros(serial);
    await checkStringRoutines(serial);
    await checkSortUnique(serial);
    await checkUnsignedBytes(serial);
    await checkPreprocessor(serial);
    await checkCompilerSourceLines(serial);
    await checkMacroExpressions(serial);
    await checkMakeRecipePrefixes(serial);
    await checkMakeSyntax(serial);
    await checkRecursiveMake(serial);
    await checkBsdProgMake(serial);
    await checkBsdSubdirMake(serial);
    await checkMakeModifiers(serial);
    await checkMakePathModifiers(serial);
    await checkMakeSubstitution(serial);
    await checkMakeIncludes(serial);
    await checkMakeConditionals(serial);
    await checkConfigureProbe(serial);
    await checkDotCommand(serial);
    await checkShellFunctions(serial);
    await checkPathScripts(serial);
    await checkNestedScripts(serial);
    await checkCaseScripts(serial);
    await checkWordSubstitution(serial);
    await checkScriptComments(serial);
    await checkSubshellGroups(serial);
    await checkForScripts(serial);
    await checkForFields(serial);
    await checkNestedControlBlocks(serial);
    await checkRedirectedScript(serial);
    await checkScriptTrace(serial);
    await checkRequiredParameters(serial);
    await checkScriptErrexit(serial);
    await checkScriptNounset(serial);
    await checkNamedScriptOptions(serial);
    await checkNoclobber(serial);
    await checkExitTraps(serial);
    await checkVariableListing(serial);
    await checkExtendedShellVariables(serial);
    await checkWideAssembler(serial);
    await checkRawAssembler(serial);
    await checkAssemblerWideData(serial);
    await checkArMembers(serial);
    await checkAssemblerAbsolute(serial);
    await checkRawAssemblerSymbols(serial);
    await checkCal(serial);
    await checkCalendar(serial);
    await checkDosAssembler(serial);
    await checkCfAssembler(serial);
    await checkFloppyAssembler(serial);
    await checkAssemblerIncludes(serial);
    await checkNativeAbiVersions(serial);
    await checkLargerNativeCode(serial);
    await checkExtendedNativeText(serial);
    await checkExtendedBinaryTools(serial);
    await checkAssemblerSourceIncludes(serial);
    await checkAssemblerConditionals(serial);
    await checkAssemblerDefinitions(serial);
    await checkAssemblerDefinitionCapacity(serial);
    await checkAssemblerDiskDefinitions(serial);
    await checkAssemblerLongBranches(serial);
    await checkAssemblerRelaxation(serial);
    await checkAssemblerBranchCapacity(serial);
    await checkNativeShell(serial);
    await checkAssemblerRuntime(serial);
    await checkAssemblerDiskLabels(serial);
    await checkAssemblerAssignments(serial);
    await checkAssemblerExpressionMacros(serial);
    await checkAssemblerAliases(serial);
    await checkAssemblerFunctions(serial);
    await checkAssemblerOperands(serial);
    await checkAssemblerStrings(serial);
    await checkAssemblerRepeat(serial);
    await checkAssemblerMacros(serial);
    await checkAssemblerShifts(serial);
    await checkAssemblerMath(serial);
    await checkAssemblerLocalLabels(serial);
    await checkNativeLibrary(serial);
    await checkExpand(serial);
    await checkUnexpand(serial);
    await checkUudecode(serial);
    await checkHexDump(serial);
    await checkCompilerLimits(serial);
    await checkSharedQuadPrintf(serial);
    await checkNativePrintfCommand(serial);
    await checkNativeM4(serial);
    await checkZRunStack(serial);
    await checkNativeLook(serial);
    await checkCompilerMemoryOperands(serial);
    await checkNativeInstall(serial);
    await checkNativeSplit(serial);
    await checkNativeXargs(serial);
    if (wide) await checkWideDiff(serial);
    await checkCutFields(serial);
    await checkNativeExpr(serial);
    await checkNativeTr(serial);
    await checkShellRead(serial);
    await checkShellParameters(serial);
    await checkShellWait(serial);
    await checkHistory(serial);
    await checkShutdown(serial);
    await checkPagerStart(serial);
    await checkSpoolMtime(serial);
    await checkDfInodes(serial);
    await checkWhoStamp(serial);
    await checkLastStamps(serial);
    await checkLsHumanSizes(serial);
    await checkLsBlocks(serial);
    await checkLsTimestampAge(serial);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await checkFindDepth(command);
      await checkRemoveOperands(command);
      await checkCompoundTest(command);
    });
    await checkShellGetopts(serial);
    await checkExpandedShellVars(serial);
    await checkLoadAverages(serial);
    await checkShellArithmetic(serial);
    const clean = readFileSync(disk);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'here.sh', hereScript]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'here-bad.sh', hereBad]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'case-bad.sh', caseBad]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'args script', argsScript]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'shift script', shiftScript]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'wrong-script', wrongScript]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const configured = await command('sh /spool/here.sh', '\r\nliteral match\r\n');
      assert.match(configured, /\r\nliteral \$VALUE\r\nprobe-status=54\r\n/);
      assert.ok(configured.includes('\r\n"moon" 42\r\nliteral $HERE_NAME \\x \\\r\njoined line\r\n$HERE_NAME\r\nmoon tabs\r\n'), configured);
      const source = await command('uuencode /spool/config-probe.c SOURCE.C', '\r\nend\r\n');
      assert.deepEqual(decodeUu(source, 'SOURCE.C'), Buffer.from(hereSource.join('\n') + '\n'));
      const expandedSource = await command('uuencode /spool/here-expanded EXPANDED.TXT', '\r\nend\r\n');
      assert.deepEqual(decodeUu(expandedSource, 'EXPANDED.TXT'), Buffer.from(hereExpandedSource));
      await command('cat /spool/skip-here', 'No such file');
      await command('sh /spool/here-bad.sh', 'sh: invalid, incomplete, or oversized here-document');
      await command('echo $?', '\r\n2\r\n');
      await command('cat /spool/here-partial', 'No such file');
      await command('CASE_PARENT=preserved', prompt);
      const malformedCase = await command('sh /spool/case-bad.sh', 'sh: invalid or incomplete if block, case or for');
      assert.doesNotMatch(malformedCase, /faulted|unreachable/);
      await command('echo "$?:$CASE_PARENT"', '\r\n2:preserved\r\n');
      await command('unset CASE_PARENT', prompt);
      for (const prefix of ['', 'sh ']) {
        const script = await command(prefix + '"/spool/args script" "two words" ""', '\r\nempty default\r\n');
        assert.match(script, /\r\nname=\/spool\/args script first=\[two words\] second=\[\] count=2\r\n/);
        assert.doesNotMatch(script, /unreachable/);
        await command('echo $?', '\r\n7\r\n');
      }
      await command('"/spool/args script" "two words" "" 9', '\r\nempty 9\r\n');
      await command('echo $?', '\r\n9\r\n');
      await command("sh -c 'echo \"[$0] [$1] [$2] count=$#\"' \"build probe\" \"two words\" \"\"",
        '\r\n[build probe] [two words] [] count=2\r\n');
      await command("sh -c 'echo \"[$0] count=$#\"'", '\r\n[sh] count=0\r\n');
      await command("sh -c 'echo \"[$0] [$1] count=$#\"' '' word", '\r\n[] [word] count=1\r\n');
      const inline = await command("sh -c 'echo \"$1\" ; exit 13 ; echo inline-unreachable' build started", '\r\nstarted\r\n');
      assert.doesNotMatch(inline, /\r\ninline-unreachable/);
      await command('echo $?', '\r\n13\r\n');
      await command("sh -c ''", prompt);
      await command('echo $?', '\r\n0\r\n');
      await command("sh -c 'echo \"$#:$10:${10}:${#15}:${16:-unset}:${65536:-overflow}\"' sh one 2 3 4 5 6 7 8 9 ten 11 12 13 14 'fifteen words'",
        '\r\n15:one0:ten:13:unset:overflow\r\n');
      await command("sh -c 'true' sh 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16", 'sh: bad argument list');
      await command('echo $?', '\r\n2\r\n');
      await command('echo "count=$#"', '\r\ncount=0\r\n');
      await command('"/spool/args script" 1 2 0 4 5 6 7 8 9 10 11 12 13 14 15',
        '\r\nname=/spool/args script first=[1] second=[2] count=15\r\n2 0\r\n');
      await command('echo $?', '\r\n0\r\n');
      await command('"/spool/args script" 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16', 'sh: bad argument list');
      await command('echo $?', '\r\n2\r\n');
      await command('write /spool/arg-probe.c int main(int argc,char **argv){', prompt);
      await command('append /spool/arg-probe.c if(argc==1) return 71;', prompt);
      await command('append /spool/arg-probe.c if(argc!=4 || strcmp(argv[1],"new words") || argv[2][0]) return 2;', prompt);
      await command('append /spool/arg-probe.c if(strcmp(argv[3],"x|y;z\\\\w\\\"")) return 3; return 72;}', prompt);
      await command('cc -o /spool/arg-probe /spool/arg-probe.c', 'cc: wrote /spool/arg-probe');
      const shifted = await command('sh "/spool/shift script" "first value" "" third fourth',
        '\r\n$@\r\n');
      for (const line of ['zero 0: [first value] count=4', 'range 1: [first value] count=4',
        'invalid 2: [first value] count=4', 'one 0: [] [third] count=3', 'two 0: [fourth] count=1',
        'empty 0: [] count=0 script=/spool/shift script', 'set 0: [new words] [] [-dash] count=3',
        'set error 2: [new words] count=3', 'set shifted 0: [] [-dash] count=2',
        'cleared 0: [] count=0 script=/spool/shift script', 'plain set 0: [gcc] [two words] count=3',
        'forward 72: count=3', 'forward empty 71: count=0', 'wide set: 15:10:15', 'wide shift: 6:10:15']) {
        assert.ok(shifted.includes('\r\n' + line + '\r\n'), shifted);
      }
      const refused = await command('/spool/wrong-script', 'No such file');
      assert.doesNotMatch(refused, /interpreter ran/);
    });
    writeFileSync(disk, clean);
    console.log('Passed: disk here-documents stream exact literal source into the native compiler, support pipes, and discard incomplete input.');
    console.log('Passed: direct shebang and sh stream a large script, preserve quoted arguments, and return its exit status.');
    console.log('Passed: quoted sh -c accepts its own $0 and arguments, runs a command list, and returns the selected exit status.');
    console.log('Passed: shift and set preserve the script name, quoted arguments, and argument state after invalid input.');
    console.log('Passed: quoted $@ forwards separate words with empty arguments and literal punctuation, and forwards no words when empty.');
  }
  if (shell) {
    const clean = readFileSync(disk);
    const loggerInput = join(scratch, 'logger-input');
    const prefix = 'long log ';
    writeFileSync(loggerInput, 'file log\r\n' + prefix + 'x'.repeat(600) +
      '\ncontrol\x1blog\ntail without newline');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'logger input', loggerInput]);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('echo pipe log | logger', prompt);
      await command('logger -f "/spool/logger input"', prompt);
      const log = await command('cat /var/log/messages', 'tail without newline\r\n');
      assert.ok(log.includes('pipe log\r\n') && log.includes('file log\r\n'), log);
      assert.ok(log.includes(prefix + 'x'.repeat(72 - prefix.length) + '\r\n'), log);
      assert.ok(log.includes('control?log\r\n'), log);
      await command('logger < "/spool/logger input"', prompt);
      const redirected = await command('cat /var/log/messages', 'tail without newline\r\n');
      assert.equal([...redirected.matchAll(/tail without newline\r\n/g)].length, 2, redirected);
      await command('logger -f /spool/no-logger-input', 'No such file');
      await command('echo $?', '\r\n1\r\n');
      await command('logger -t backup snapshot complete', prompt);
      await command('echo pipe log | logger -t "job queue"', prompt);
      await command('logger -t file -f "/spool/logger input"', prompt);
      const tagged = await command('cat /var/log/messages', 'file: tail without newline\r\n');
      for (const line of ['backup: snapshot complete', 'job queue: pipe log', 'file: file log', 'file: control?log',
        'file: ' + prefix + 'x'.repeat(72 - 'file: '.length - prefix.length)]) {
        assert.ok(tagged.includes(line + '\r\n'), tagged);
      }
      for (const tag of ['""', 'x'.repeat(32)]) {
        await command('logger -t ' + tag + ' invalid log entry', 'usage: logger');
        await command('echo $?', '\r\n1\r\n');
      }
      const after = await command('cat /var/log/messages', 'file: tail without newline\r\n');
      assert.doesNotMatch(after, /invalid log entry/);
      const quiet = await command('logger -f "/spool/logger input" -s -t build 2> /usr/logger.err', prompt);
      assert.doesNotMatch(quiet, /\r\nbuild: /);
      const mirrored = await command('cat /usr/logger.err', 'build: tail without newline\r\n');
      for (const line of ['build: file log', 'build: control?log',
        'build: ' + prefix + 'x'.repeat(72 - 'build: '.length - prefix.length)]) {
        assert.ok(mirrored.includes(line + '\r\n'), mirrored);
      }
      await command('echo piped-message | logger -s -t pipe', '\r\npipe: piped-message\r\n');
      await command('logger -t options -s -- -f', '\r\noptions: -f\r\n');
      const muted = await command('logger -s -t muted quiet-message 2>/dev/null', prompt);
      assert.doesNotMatch(muted, /\r\nmuted: quiet-message/);
      await command('echo $?', '\r\n0\r\n');
      const logged = await command('cat /var/log/messages', 'muted: quiet-message\r\n');
      for (const line of ['build: file log', 'pipe: piped-message', 'options: -f']) {
        assert.ok(logged.includes(line + '\r\n'), logged);
      }
    });
    writeFileSync(disk, clean);
    console.log('Passed: logger reads files and pipelines, tags bounded records, and mirrors messages on stderr.');
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('logger first saved log', prompt);
      await command('sync', prompt);
      await command('echo $?', '\r\n0\r\n');
    });
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const history = await command('last', 'previous boot');
      assert.match(history, /root\tttyv0\t\d{4}-\d{2}-\d{2} \d{2}:\d{2} - previous boot/);
      for (let index = 2; index <= 9; index++) await command('logger saved log ' + index, prompt);
      await command('halt', 'System halted', false);
    });
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const log = await command('cat /var/log/messages', 'saved log 9\r\n');
      assert.doesNotMatch(log, /first saved log/);
      assert.deepEqual([...log.matchAll(/saved log (\d+)\r\n/g)].map((match) => Number(match[1])),
        [2, 3, 4, 5, 6, 7, 8, 9]);
      const history = await command('last', 'still logged in');
      assert.equal([...history.matchAll(/root\tttyv0\t[^\r\n]+ - previous boot/g)].length, 2, history);
      const limited = await command('last -n 2', 'still logged in');
      assert.equal([...limited.matchAll(/root\tttyv0\t[^\r\n]+ - previous boot/g)].length, 1, limited);
    });
    const saved = readFileSync(disk);
    const start = saved.readUInt32LE(454);
    assert.equal(saved.readUInt16LE((start + logLbaA) * sectorBytes + 16), 1);
    assert.equal(saved.readUInt16LE((start + logLbaB) * sectorBytes + 16), 2);
    const damagedHistory = Buffer.from(saved);
    damagedHistory[(start + logLbaB + 1) * sectorBytes + logPayloadBytes] ^= 1;
    writeFileSync(disk, damagedHistory);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cat /var/log/messages', 'saved log 9\r\n');
      const history = await command('last', 'still logged in');
      assert.equal([...history.matchAll(/root\tttyv0\t[^\r\n]+ - previous boot/g)].length, 1, history);
    });
    console.log('Passed: login history survives reboot and falls back independently of the local log.');
    saved[(start + logLbaB + 1) * sectorBytes + 6] ^= 1;
    writeFileSync(disk, saved);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      const previous = await command('cat /var/log/messages', 'first saved log\r\n');
      assert.doesNotMatch(previous, /saved log \d/);
    });
    writeFileSync(disk, clean);
    console.log('Passed: the local log survives sync and halt, and a damaged update falls back to the older CF snapshot.');
    if (wide) {
      await withGuest([...serial, '-icount', 'shift=9,sleep=off'], async (_guest, expect, command) => {
        await expect(prompt);
        await command('logger saved by the idle syncer', prompt);
        await command('sleep 31', prompt);
      });
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('cat /var/log/messages', 'saved by the idle syncer\r\n');
      });
      writeFileSync(disk, clean);
      console.log('Passed: the idle syncer commits a dirty local log without another filesystem change.');
    }
  }
  await withGuest(serial, async (guest, expect, command) => {
    await expect('rootfs: CF partition, read-only files loaded on demand');
    if (shell) {
      await expect('Terminal: /dev/ttyv0');
      const summary = await command('meminfo -s  ', 'Memory:');
      assert.match(summary, /\r\nroot@at286\r\nOS: +286BSD \d+\.\d+\r\n/);
      assert.match(summary, /Storage: +cfroot at \/\r\n/);
      await command('meminfo -s extra', 'usage: meminfo');
      await command('meminfo', 'Conventional memory:');
    }
    await command('man intro', 'INTRO(1)  286BSD General Commands');
    if (shell) {
      const sectors = statSync(disk).size / sectorBytes;
      const hardware = await command('dmesg', 'wdc0: ATA PIO at 0x1f0, <QEMU HARDDISK>, ' + sectors + ' sectors (LBA28)');
      assert.match(hardware, /\r\nvm0: process arenas in conventional memory\r\n/);
      assert.doesNotMatch(hardware, /\r\na20:/);
      await command('ifconfig lo0', 'lo0: flags=9<UP,LOOPBACK>');
      await command('ping -c 1 localhost', '16 bytes from localhost: icmp_seq=1');
      await command('host', 'usage: host NAME [SERVER]');
      await command('tftp', 'tftp: no network interface');
      await checkPreviousDirectory(command);
      await command('test -d /usr/tmp', prompt);
      await command('echo $?', '\r\n0\r\n');
      const blocks = await command('df -k', '1K-blocks');
      assert.match(blocks, /\r\nramfs +6 +0 +6 +0% {2}\/tmp\r\n/);
      assert.match(blocks, wide ? /\r\nusrfs +7168 +448 +6720 +7% {2}\/usr\r\n/ :
        /\r\nusrfs +3584 +448 +3136 +13% {2}\/usr\r\n/);
    }
    if (wide) {
      if (shell) {
        assert.match(await command('df -i', prompt), /\r\nusrfs +14336 +896 +13440 +7% +7 +105 +7% {2}\/usr\r\n/);
      } else await command('df', '/spool                6           106');
      // The split-shell startup occupies one entry with /usr/tmp.
      const fillerFiles = shell ? 103 : 104;
      for (let file = 0; file < fillerFiles; file++) await command('touch /spool/f' + file, prompt);
      if (shell) {
        await command('browse /spool', 'Enter Open', false);
        guest.stdin.write('\x1b[6~');
        await expect('> f14\r\n', false);
        guest.stdin.write('\x1b[5~\x1b[B\r');
        await expect('Line 1 from a file on the CF partition.', false);
        guest.stdin.write('\x18');
        await expect(prompt);
        console.log('Passed: the file browser pages through a long CF directory and opens the selected file.');
      }
      await command('mkdir /spool/high', prompt);
      await command('echo last sector range > /spool/high/payload', prompt);
      await command('cat /spool/high/payload', '\r\nlast sector range\r\n');
      if (shell) {
        assert.match(await command('df -i', prompt), /\r\nusrfs +14336 +14336 +0 +100% +112 +0 +100% {2}\/usr\r\n/);
      } else await command('df', '/spool                112           0');
      await command('touch /spool/full', 'Read-only, bad path, or full');
      await command('mv /spool/high /spool/renamed-high', prompt);
      for (let file = 0; file < 25; file++) await command('rm /spool/f' + file, prompt);
    }
    await command('cksum /spool/host.bin', checksum + ' /spool/host.bin');
    await command('test -f /spool/host.bin', prompt);
    await command('echo $?', '\r\n0\r\n');
    const encoded = await command('uuencode /spool/host.bin HOST.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(encoded, 'HOST.BIN'), fixture);
    await command('mv /spool/host.bin /spool/guest.bin', prompt);
    await command('cat /spool/host.bin', 'No such file');
    await command('grep -ic line /spool/editor.txt', '\r\n' + editorLines + '\r\n');
    await command('echo $?', '\r\n0\r\n');
    await command('grep -c missing /spool/editor.txt', '\r\n0\r\n');
    await command('echo $?', '\r\n1\r\n');
    for (const [word, status] of [['Line', 0], ['missing', 1]]) {
      const query = 'grep -qc ' + word + ' /spool/editor.txt';
      assert.equal(await command(query, prompt), query + '\r\n' + prompt);
      await command('echo $?', '\r\n' + status + '\r\n');
    }
    await command('echo hello | grep -c hello', '\r\n1\r\n');
    if (shell) {
      await checkQuotedArguments(command);
      await checkRecursiveCopy(command);
      await checkCopyPrompt(guest, expect, command);
      await checkBackgroundArguments(command);
      await checkStderrRedirect(command);
      await checkNumberedOutput(command);
      await checkGroupedOutput(command);
      await checkContinuedPipes(command);
      await checkPreprocessorOutput(command);
      await checkStdioInput(command);
      await checkNativeShifts(command);
      await checkRegexGrep(command);
      await checkCfCache(command);
      await command('write /spool/search.txt alpha target one', prompt);
      await command('append /spool/search.txt beta target two', prompt);
      await command('edit /spool/search.txt', 'Ctrl-F Find  Ctrl-N Next', false);
      guest.stdin.write('\x06targeX\x7ft\r');
      await expect('Found\x1b[K', false);
      guest.stdin.write('X\x0eY\x0eZ');
      guest.stdin.write('\x06absent\r');
      await expect('No match\x1b[K', false);
      guest.stdin.write('\x06unused\x1b');
      await pause(120);
      guest.stdin.write('\x07' + '20\x7f\r');
      await expect('Line selected\x1b[K', false);
      guest.stdin.write('L\x07' + '88\r');
      await expect('No such line\x1b[K', false);
      guest.stdin.write('\x17\x18');
      await expect(prompt);
      await command('cat /spool/search.txt', '\r\nalpha XZtarget one\r\nLbeta Ytarget two\r\n');
      await command('rm /spool/search.txt', prompt);
      console.log('Passed: the screen editor finds text, wraps, and jumps to a line without moving on invalid input.');
      await command('write /spool/undo.txt alpha', prompt);
      await command('append /spool/undo.txt beta', prompt);
      await command('edit /spool/undo.txt', 'Ctrl-W Save  Ctrl-X Exit', false);
      guest.stdin.write('Z\x1a\x18');
      await expect(prompt);
      await command('edit /spool/undo.txt', 'Ctrl-W Save  Ctrl-X Exit', false);
      guest.stdin.write('\x1b[F\x1b[3~\x1a\x1a\x1a\x17\x18');
      await expect(prompt);
      await command('cat /spool/undo.txt', '\r\nalpha\r\nbeta\r\n');
      await command('edit /spool/undo.txt', 'Ctrl-W Save  Ctrl-X Exit', false);
      guest.stdin.write('Z\x17\x1a\x18');
      await expect('Ctrl-X Discard unsaved changes', false);
      guest.stdin.write('\x18');
      await expect(prompt);
      await command('cat /spool/undo.txt', '\r\nZalpha\r\nbeta\r\n');
      await command('rm /spool/undo.txt', prompt);
      console.log('Passed: undo and redo restore CRLF and keep the saved-file state accurate.');
      await command('write "/spool/modal file.txt" alpha', prompt);
      await command('append "/spool/modal file.txt" beta', prompt);
      await command('append "/spool/modal file.txt" target', prompt);
      await command('vi "/spool/modal file.txt"', 'Normal  i Insert', false);
      guest.stdin.write('Istart-\x1bA-end\x1bjdduu');
      guest.stdin.write('/target\r');
      await expect('Found\x1b[K', false);
      guest.stdin.write('iX\x1b:wq\r');
      await expect(prompt);
      await command('cat "/spool/modal file.txt"', '\r\nstart-alpha-end\r\nXtarget\r\n');
      await command('vi /spool/modal file.txt', 'Normal  i Insert', false);
      guest.stdin.write(':1\rx:q\r');
      await expect('Unsaved changes  :wq Save  :q! Discard', false);
      guest.stdin.write(':q!\r');
      await expect(prompt);
      await command('cat "/spool/modal file.txt"', '\r\nstart-alpha-end\r\nXtarget\r\n');
      await command('rm "/spool/modal file.txt"', prompt);
      console.log('Passed: vi inserts, removes and restores lines, searches, saves, and protects dirty files on quit.');
      await command('write /spool/motion.txt target first', prompt);
      await command('append /spool/motion.txt anchor', prompt);
      await command('append /spool/motion.txt target last', prompt);
      await command("echo '  footer' >> /spool/motion.txt", prompt);
      await command('vi /spool/motion.txt', 'Normal  i Insert', false);
      guest.stdin.write('GiE-\x1b0^iG-\x1b?target\riL-\x1bniF-\x1bjNiR-\x1b:wq\r');
      await expect(prompt);
      await command('cat /spool/motion.txt', '\r\nF-target first\r\nanchor\r\nL-R-target last\r\n  G-E-footer\r\n');
      await command('rm /spool/motion.txt', prompt);
      console.log('Passed: vi jumps to the last line and first nonblank byte, searches backwards, and repeats in either direction.');
      await command('write /spool/word.txt alpha-beta gamma', prompt);
      await command("echo '  delta' >> /spool/word.txt", prompt);
      await command('vi /spool/word.txt', 'Normal  i Insert', false);
      guest.stdin.write('wr=wrBerAwrGwrDbrQuuur\x1b');
      await pause(250);
      guest.stdin.write(':wq\r');
      await expect(prompt);
      await command('cat /spool/word.txt', '\r\nalpha=BetA Gamma\r\n  Delta\r\n');
      await command('rm /spool/word.txt', prompt);
      console.log('Passed: vi moves by words across punctuation and CRLF, replaces bytes, and undoes or redoes a replacement.');
    }
    await command('edit /spool/guest.bin', '? buffer full');
    await command('edit /spool/editor.txt', 'Ctrl-W Save  Ctrl-X Exit', false);
    if (shell) guest.stdin.write('\x1b[6~P\x1b[5~');
    guest.stdin.write('Z\x17');
    await expect('Saved\x1b[K', false);
    guest.stdin.write('\x18');
    await expect(prompt);
    await command('ed /spool/editor.txt', '* ', false);
    guest.stdin.write('$a\rend marker\r.\rwq\r');
    await expect(prompt);
    await command('tail -n 1 /spool/editor.txt', '\r\nend marker\r\n');
    await command('cc -o /spool/source /spool/source.c', 'cc: wrote /spool/source');
    await command('/spool/source', prompt);
    await command('echo $?', '\r\n53\r\n');
    await command('write /root/array.c int main(void){int a[256]; int i=255; a[0]=-123; a[i]=0x4142;', prompt);
    await command('append /root/array.c if(a[0]!=-123 || a[i]!=0x4142) return 1;', prompt);
    await command('append /root/array.c write(1,&a[i],2); return 74;}', prompt);
    await command('cc /root/array.c', 'bytes of 80286 code');
    await command('./a.out', '\r\nBA' + prompt);
    await command('echo $?', '\r\n74\r\n');
    await command('write /root/array.c int main(void){int a[2]; a[2]=99; return 1;}', prompt);
    await command('cc /root/array.c', 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n126\r\n');
    await command('rm /root/array.c', prompt);
    if (shell) {
      await checkLocalArrays(command);
      await checkFileArrays(command);
      await checkPointerHelpers(command);
      await checkPrototypes(command);
      await checkGlobalState(command);
      await checkSizeof(command);
      await checkArrayInitializers(command);
      await checkSignedTypes(command);
      await checkLegacyParameters(command);
      await checkTypedefs(command);
      await checkEnums(command);
      if (directories) await checkBuildPaths(command);
      await checkLongIdentifiers(command);
      await checkCompoundAssignments(command);
      await checkAssignmentValues(command);
      await checkNativePrintf(command);
      await checkHistoricalStrcmp(command);
      await checkNpx(command);
      await checkMakeParents(command);
      await checkShellEval(command);
      await checkCommandLists(command);
      if (directories) {
        await checkPathnameTools(command);
        await checkLsOptions(command);
        await checkLsEscapes(command);
      }
      await checkRamRename(command);
      await checkExecl(command);
      await checkExecv(command);
      await checkExecArgumentBounds(command);
      if (directories) {
        await checkShellSearchPath(command);
        await checkShellGlobs(command);
        await checkCatOperands(command);
      }
      await checkDup(command);
      await checkFork(guest, expect, command);
      await checkWorkerEnvironment(command);
      await checkNativePipe(guest, expect, command);
      await checkStdioRedirect(command);
      await checkWcOptions(command);
      await checkCmpPaths(command);
    }
    await checkForLoops(command, Boolean(shell));
    if (shell) {
      await checkDoWhile(command);
      await checkPrefixBumps(command);
      await checkTernary(command);
      await checkVoidHelpers(command);
    }
    await checkNameMutation(command, directories);
    await command('sh /spool/bad.sh', 'sh: bad script line or disk read');
    const ran = await command('sh /spool/run.sh', '\r\nsurvived a disk refill\r\n');
    assert.ok(ran.includes('\r\nfirst line\r\n') && ran.includes('\r\n' + (editorLines + 1) + ' /spool/editor.txt\r\n'));
    assert.ok(!ran.includes('skipped after exit'));
    const flow = await command('sh /spool/flow.sh', '\r\ninner else selected\r\n');
    assert.ok(flow.includes('\r\nouter selected\r\n') && flow.includes('\r\n0\r\n1\r\n'));
    assert.ok(!flow.includes('skipped'));
    if (shell) {
      assert.match(flow, /compiler-status=53\r\nbranch-status=1\r\n/);
      assert.doesNotMatch(flow, /command not found/);
      await command('write /root/incomplete if true; else', prompt);
      await command('append /root/incomplete echo unreachable', prompt);
      const invalid = await command('sh /root/incomplete', 'sh: invalid or incomplete if block');
      assert.doesNotMatch(invalid, /unreachable/);
      await command('echo $?', '\r\n2\r\n');
      console.log('Passed: configure-style if and elif compile a native probe, respect quoted semicolons, and preserve the selected status.');
    }
    await command('write /root/incomplete if true', prompt);
    await command('sh /root/incomplete', 'sh: invalid or incomplete if block');
    await command('echo $?', '\r\n2\r\n');
    await command('rm /root/incomplete', prompt);
    if (directories) {
      if (shell) await checkBrowseRename(guest, expect, command);
      await command('mkdir /spool/projects', prompt);
      await command('mkdir /spool/projects/notes', prompt);
      await command('write /spool/projects/guide nearby', prompt);
      await command('write /spool/projects/notes/guide nested', prompt);
      await command('write /spool/projects/notes/guide2 second', prompt);
      const completed = await command('ca\t/spool/proj\tno\tgu\t2\t', '\r\nsecond\r\n');
      assert.match(completed, /cat \/spool\/projects\/notes\/guide2\r\n/);
      if (shell) {
        await command('mkdir /usr/tab-commands', prompt);
        await command('write /tmp/tab-command.c int main(void){puts("completed a local command");return 17;}', prompt);
        await command('cc -o /usr/tab-commands/site-tool /tmp/tab-command.c', 'cc: wrote /usr/tab-commands/site-tool');
        await command('write /usr/tab-commands/site-topic text file', prompt);
        await command('cp /usr/tab-commands/site-tool "/usr/tab-commands/site-tool;notes"', prompt);
        await command('chmod +x "/usr/tab-commands/site-tool;notes"', prompt);
        await command('TAB_PATH=$PATH; cd /usr', prompt);
        await command('export PATH=missing:tab-commands:tab-commands:/usr/bin', prompt);
        await command('site-to\toperand', '\r\ncompleted a local command\r\n');
        await command('echo $?', '\r\n17\r\n');
        await command('echo "$PATH"', '\r\nmissing:tab-commands:tab-commands:/usr/bin\r\n');
        await command('cd tab-commands; export PATH=:/usr/bin', prompt);
        await command('site-to\toperand', '\r\ncompleted a local command\r\n');
        await command('cd /root; PATH=$TAB_PATH; unset TAB_PATH', prompt);
        await command('rm -r /usr/tab-commands /tmp/tab-command.c', prompt);
        console.log('Passed: Tab completes executable names on PATH, including relative and repeated entries.');
      }
      await command('rm /spool/projects/notes/guide2', prompt);
      await command('browse /spool/projects', 'Enter Open', false);
      await command('', '\x1b[H/spool/projects/notes\r\n', false);
      await command('', 'Ctrl-W Save  Ctrl-X Exit', false);
      guest.stdin.write('Z\x17');
      await expect('Saved\x1b[K', false);
      guest.stdin.write('\x18');
      await expect(prompt);
      await command('cat /spool/projects/notes/guide', '\r\nZnested\r\n');
      await command('write /spool/projects/notes/guide nested', prompt);
      await command('browse /spool/projects/notes', 'Enter Open', false);
      await command('\x1b[Dc', prompt);
      await command('pwd', '\r\n/spool/projects\r\n');
      console.log('Passed: browsed CF directories, opened and saved a file in the editor, and changed directory.');
      await command('mkdir /spool/runner', prompt);
      await command("write /root/browse-run.c int main(int argc,char **argv){if(argc!=1 || argv[0][18]!=' ') return 1;", prompt);
      await command('append /root/browse-run.c puts("browser program"); return 79;}', prompt);
      await command('cc -o /spool/runner/demo /root/browse-run.c', 'cc: wrote /spool/runner/demo');
      await command(shell ? 'mv /spool/runner/demo "/spool/runner/demo name"' : 'mv /spool/runner/demo /spool/runner/demo name', prompt);
      await command('browse /spool/runner', 'X Run', false);
      guest.stdin.write('x');
      await expect('\x1b[Hbrowser program\r\n');
      await command('echo $?', '\r\n79\r\n');
      await command('rm /spool/runner/demo name', prompt);
      await command('rmdir /spool/runner', prompt);
      await command('rm /root/browse-run.c', prompt);
      console.log('Passed: launched a native executable with spaces in its filename from the CF browser.');
      await command('cp /spool/editor.txt /spool/projects/notes', prompt);
      await command('cd /spool/projects/notes', prompt);
      await command('pwd', '\r\n/spool/projects/notes\r\n');
      await command('cat guide', '\r\nnested\r\n');
      await command('cat ../guide', '\r\nnearby\r\n');
      await command('mv editor.txt ../saved.txt', prompt);
      await command('cat editor.txt', 'No such file');
      await command('wc -l ../saved.txt', '\r\n' + (editorLines + 1) + ' ../saved.txt\r\n');
      await command('rmdir /spool/projects', 'Read-only, bad path, or full');
      await command('rm /spool/projects/notes', 'Read-only, bad path, or full');
      await command('mv /spool/projects /spool/projects/notes', 'Read-only, bad path, or full');
      await command('mv /spool/projects/notes /spool/projects/guide', 'Read-only, bad path, or full');
      await command('mv /spool/projects/notes /spool/projects/moved', prompt);
      await command('cat /spool/projects/moved/guide', '\r\nnested\r\n');
      await command('cat /spool/projects/notes/guide', 'No such file');
      await command('mv /spool/projects/moved /spool/projects/notes', prompt);
      await command('cc -o /spool/projects/bin /spool/source.c', 'cc: wrote /spool/projects/bin');
      await command('/spool/projects/bin', prompt);
      await command('echo $?', '\r\n53\r\n');
      await command('write /spool/projects/notes/bin plain text', prompt);
      if (!shell) await command('export PATH=relative', 'usage: export PATH=');
      await command('export PATH=/spool/projects/notes:/spool/projects', prompt);
      await command('env', '\r\nPATH=/spool/projects/notes:/spool/projects\r\n');
      await command('which bin', '\r\n/spool/projects/bin\r\n');
      await command('bin', prompt);
      await command('echo $?', '\r\n53\r\n');
      await command('rm /spool/projects/notes/bin', prompt);
      await command('export PATH=', prompt);
      await command('bin', 'sh: command not found');
      const guides = await command('find /spool/projects -name guide', '\r\n/spool/projects/notes/guide\r\n');
      assert.ok(guides.includes('\r\n/spool/projects/guide\r\n') && !guides.includes('saved.txt'));
      if (shell) {
        await command('mkdir /spool/find lab', prompt);
        await command('echo test > "/spool/find lab/a notes.txt"', prompt);
        await command('mkdir /spool/find lab/a directory', prompt);
        const regular = await command('find "/spool/find lab" -type f -name "a *" -print', '\r\n/spool/find lab/a notes.txt\r\n');
        assert.ok(!regular.includes('/spool/find lab/a directory'), regular);
        const folders = await command('find "/spool/find lab" -name "a *" -type d', '\r\n/spool/find lab/a directory\r\n');
        assert.ok(!folders.includes('/spool/find lab/a notes.txt'), folders);
        const devices = await command('find /dev -type c -name "tty*"', '\r\n/dev/ttyv0\r\n');
        assert.ok(!devices.includes('/dev/null'), devices);
        assert.ok(devices.includes('\r\n/dev/tty\r\n'), devices);
        await command('rm /spool/find lab/a notes.txt', prompt);
        await command('rmdir /spool/find lab/a directory', prompt);
        await command('rmdir /spool/find lab', prompt);
        console.log('Passed: find combines a quoted pathname and name pattern with regular, directory, and terminal types.');
        const formatted = await command("date '+%F %R %% %y'", prompt);
        assert.match(formatted, /\r\n\d{2}(\d{2})-\d{2}-\d{2} \d{2}:\d{2} % \1\r\nat286% $/);
        const emptyDate = 'date +';
        assert.equal(await command(emptyDate, prompt), emptyDate + '\r\n\r\n' + prompt);
        await command('date +%Q', 'usage: date [-u]');
        await command('echo $?', '\r\n1\r\n');
        console.log('Passed: date formats RTC fields, quoted spaces, and a literal percent sign.');
      }
      await command('mkdir /spool/projects/empty', prompt);
      const children = await command(shell ? 'ls -l /spool/projects' : 'ls /spool/projects', '\r\n');
      if (shell) {
        assert.match(children, /\r\ndrwxr-xr-x +0 [A-Z][a-z]{2} +\d+ \d\d:\d\d empty\r\n/);
        assert.match(children, /\r\ndrwxr-xr-x +0 [A-Z][a-z]{2} +\d+ \d\d:\d\d notes\r\n/);
      } else {
        assert.ok(children.includes('\r\nempty\r\n') && children.includes('\r\nnotes\r\n'), children);
      }
      assert.ok(children.includes('saved.txt'));
      await command('rmdir /spool/projects/empty', prompt);
      await command('cd /root', prompt);
    }
    await command('srcmount', 'Mounted read-only /usr/src overlay');
    await checkSourceExtents(command);
    if (shell) {
      await command('cc -o /spool/diff /usr/src/ports/extra/diff.c', 'cc: wrote /spool/diff');
      await command('cc -o /spool/patch /usr/src/ports/extra/patch.c', 'cc: wrote /spool/patch');
      await command('write /spool/diff-old common first', prompt);
      await command('write /spool/diff-new common first', prompt);
      await command('append /spool/diff-old earlier value', prompt);
      await command('append /spool/diff-new replacement value', prompt);
      for (let line = 0; line < 10; line++) {
        const text = 'common suffix ' + line + ' ' + 'value '.repeat(19);
        await command('append /spool/diff-old ' + text, prompt);
        await command('append /spool/diff-new ' + text, prompt);
      }
      await command('/spool/diff /spool/diff-old /spool/diff-new > /spool/delta', prompt);
      await command('echo $?', '\r\n1\r\n');
      const delta = await command('uuencode /spool/delta DELTA', '\r\nend\r\n');
      const patch = decodeUu(delta, 'DELTA');
      assert.equal(patch.toString(), '2c2\n< earlier value\r\n---\n> replacement value\r\n');
      const savedPatch = join(scratch, 'file.diff');
      const replay = join(scratch, 'diff-replay.txt');
      writeFileSync(savedPatch, patch);
      const old = await command('uuencode /spool/diff-old OLD', '\r\nend\r\n');
      writeFileSync(replay, decodeUu(old, 'OLD'));
      execFileSync('patch', ['-s', replay, savedPatch]);
      const updated = await command('uuencode /spool/diff-new NEW', '\r\nend\r\n');
      assert.deepEqual(readFileSync(replay), decodeUu(updated, 'NEW'));
      await command('/spool/patch /spool/diff-old /spool/delta > /spool/replayed', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cmp -s /spool/replayed /spool/diff-new', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/patch /spool/diff-new /spool/delta > /dev/null', 'patch: invalid delta');
      await command('echo $?', '\r\n1\r\n');
      await command('/spool/diff /spool/diff-new /spool/diff-new', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/diff -q /spool/diff-old /spool/diff-new',
        '\r\nFiles /spool/diff-old and /spool/diff-new differ');
      await command('echo $?', '\r\n1\r\n');
      await command('/spool/diff -q /spool/diff-new /spool/diff-new', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/diff -u /spool/diff-old /spool/diff-new > /spool/delta', prompt);
      await command('echo $?', '\r\n1\r\n');
      const unified = await command('uuencode /spool/delta DELTA', '\r\nend\r\n');
      const context = Array.from({ length: 3 }, (_, i) => ' common suffix ' + i + ' ' +
        'value '.repeat(19) + '\r\n').join('');
      assert.equal(decodeUu(unified, 'DELTA').toString(),
        '--- /spool/diff-old\n+++ /spool/diff-new\n@@ -1,5 +1,5 @@\n' +
        ' common first\r\n-earlier value\r\n+replacement value\r\n' + context);
      writeFileSync(savedPatch, decodeUu(unified, 'DELTA'));
      writeFileSync(replay, decodeUu(old, 'OLD'));
      execFileSync('patch', ['-s', replay, savedPatch]);
      assert.deepEqual(readFileSync(replay), decodeUu(updated, 'NEW'));
      await command('/spool/patch /spool/diff-old /spool/delta > /spool/replayed', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cmp -s /spool/replayed /spool/diff-new', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/diff -U0 /spool/diff-old /spool/diff-new > /spool/context-delta', prompt);
      await command('echo $?', '\r\n1\r\n');
      const narrow = await command('uuencode /spool/context-delta DELTA', '\r\nend\r\n');
      assert.equal(decodeUu(narrow, 'DELTA').toString(),
        '--- /spool/diff-old\n+++ /spool/diff-new\n@@ -2 +2 @@\n-earlier value\r\n+replacement value\r\n');
      await command('/spool/patch /spool/diff-old /spool/context-delta > /spool/replayed', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cmp -s /spool/replayed /spool/diff-new', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/diff -U10000 /spool/diff-old /spool/diff-new', 'usage: diff');
      await command('echo $?', '\r\n2\r\n');
      await command('rm /spool/context-delta', prompt);
      for (const input of ['/spool/patch /spool/diff-old < /spool/delta',
        'cat /spool/delta | /spool/patch /spool/diff-old']) {
        await command(input + ' > /spool/replayed', prompt);
        await command('echo $?', '\r\n0\r\n');
        await command('cmp -s /spool/replayed /spool/diff-new', prompt);
        await command('echo $?', '\r\n0\r\n');
      }
      await command('/spool/patch /spool/diff-new /spool/delta > /dev/null', 'patch: invalid delta');
      await command('echo $?', '\r\n1\r\n');
      await command('echo -n eof > /spool/diff-old', prompt);
      await command('write /spool/diff-new start', prompt);
      await command('echo -n eof >> /spool/diff-new', prompt);
      await command('/spool/diff /spool/diff-old /spool/diff-new > /spool/delta', prompt);
      const insertion = await command('uuencode /spool/delta DELTA', '\r\nend\r\n');
      assert.equal(decodeUu(insertion, 'DELTA').toString(), '0a1\n> start\r\n');
      await command('echo -n new > /spool/diff-new', prompt);
      await command('/spool/diff /spool/diff-old /spool/diff-new > /spool/delta', prompt);
      const unterminated = await command('uuencode /spool/delta DELTA', '\r\nend\r\n');
      assert.equal(decodeUu(unterminated, 'DELTA').toString(),
        '1c1\n< eof\n\\ No newline at end of file\n---\n> new\n\\ No newline at end of file\n');
      await command('/spool/patch /spool/diff-old /spool/delta > /spool/replayed', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cmp -s /spool/replayed /spool/diff-new', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('mkdir -p /spool/bin', prompt);
      await command('make -f /usr/src/ports/extra/Makefile.patch', 'cc: wrote /spool/bin/patch\r\n');
      await command('/spool/bin/patch -o /spool/replayed /spool/diff-new /spool/delta', 'patch: invalid delta');
      await command('echo $?', '\r\n1\r\n');
      await command('cmp -s /spool/replayed /spool/diff-new && echo kept', '\r\nkept\r\n');
      await command('chmod +x /spool/diff-old', prompt);
      await command('/spool/bin/patch -o /spool/diff-old /spool/diff-old < /spool/delta', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cmp -s /spool/diff-old /spool/diff-new && test -x /spool/diff-old && echo updated', '\r\nupdated\r\n');
      const patchFiles = await command('ls -1a /spool', prompt);
      assert.doesNotMatch(patchFiles, /\r\n\.p[0-9a-f]{5}\r\n/);
      await command('rm /spool/bin/patch /spool/bin/patch-apply', prompt);
      await command('rmdir /spool/bin', prompt);
      await command('echo $?', '\r\n0\r\n');
      for (const name of ['diff', 'patch', 'diff-old', 'diff-new', 'delta', 'replayed']) {
        await command('rm /spool/' + name, prompt);
      }
      console.log('Passed: normal and unified diffs exchange exact CF bytes with host patch, and patch stages named output.');
      await command('man 1 nc', 'exchange bytes over TCP', false);
      await expect('--More--', false);
      guest.stdin.write('q');
      await expect(prompt);
      await command('man 2 poll', 'wait for file descriptor events', false);
      await expect('--More--', false);
      guest.stdin.write('q');
      await expect(prompt);
      await command('man 2 missing', 'No manual entry');
      const match = await command('man -f FTP', '\r\nftp(1) - list directories and transfer files over FTP\r\n');
      assert.doesNotMatch(match, /ftpget\(1\)/);
      await command('man -k "directory contents"', '\r\nls(1) - list directory contents\r\n');
      const keyword = await command('man -k DESCRIPTOR', '\r\npoll(2) - wait for file descriptor events\r\n');
      assert.match(keyword, /\r\ndup2\(2\)/);
      await command('man -f nc | grep TCP', '\r\nnc(1) - exchange bytes over TCP\r\n');
      await command('/usr/bin/apropos "manual page descriptions"', '\r\napropos(1) - search manual page descriptions by keyword\r\n');
      await command('whatis whatis', '\r\nwhatis(1) - look up a manual page description by exact name\r\n');
      await command('whatis grep', '\r\ngrep(1) - select lines that match a pattern\r\n');
      await command('man 1 grep | grep complete', 'Match the complete line');
      await command('man -f file', '\r\nfile(1) - determine file types\r\n');
      await command('man -f missing-manual', 'No matching manual entries');
      await command('echo $?', '\r\n1\r\n');
      await command('man -k', 'usage: man');
      await command('echo $?', '\r\n2\r\n');
      await command('man 2 dup2', 'duplicate an open descriptor');
      await command('man apropos | head -n 5', 'display and search manual pages');
      await command('man -w apropos', '\r\n/usr/share/man/man1/man.1\r\n');
      console.log('Passed: disk-loaded man reads the installed command and system call pages.');
      console.log('Passed: man searches installed pages by exact name or case-insensitive keyword.');
      if (directories) {
        await command('man -w du', '\r\n/usr/share/man/man1/du.1\r\n');
        await command('cc -o /spool/du /usr/src/ports/extra/du.c', 'cc: wrote /spool/du');
        await command('mkdir /spool/du-tree', prompt);
        await command('mkdir /spool/du-tree/inner', prompt);
        await command('write /spool/du-tree/first abc', prompt);
        await command('cp /spool/source.c /spool/du-tree/inner/second', prompt);
        await command('chmod +x /spool/du-tree/first', prompt);
        await command('chmod -x /spool/du-tree/inner/second', prompt);
        await command('cat /dev/null > /spool/du-tree/empty', prompt);
        const blocks = Math.ceil(readFileSync(sourceFile).length / 512);
        const all = await command('/spool/du -a /spool/du-tree', '\r\n' + (blocks + 1) + '\t/spool/du-tree\r\n');
        assert.ok(all.includes('\r\n1\t/spool/du-tree/first\r\n'));
        assert.ok(all.includes('\r\n0\t/spool/du-tree/empty\r\n'));
        assert.ok(all.includes('\r\n' + blocks + '\t/spool/du-tree/inner/second\r\n'));
        assert.ok(all.includes('\r\n' + blocks + '\t/spool/du-tree/inner\r\n'));
        const summary = await command('/spool/du -sk /spool/du-tree', '\r\n' + Math.ceil((blocks + 1) / 2) + '\t/spool/du-tree\r\n');
        assert.ok(!summary.includes('/spool/du-tree/inner'));
        const limited = await command('/spool/du -cd1 /spool/du-tree /spool/du-tree/first',
          '\r\n' + (blocks + 2) + '\ttotal\r\n');
        assert.ok(limited.includes('\r\n' + blocks + '\t/spool/du-tree/inner\r\n'));
        assert.ok(!limited.includes('/spool/du-tree/inner/second'));
        const one = await command('/spool/du -d 0 /spool/du-tree', '\r\n' + (blocks + 1) + '\t/spool/du-tree\r\n');
        assert.ok(!one.includes('/spool/du-tree/inner'));
        const partial = await command('/spool/du -sc /spool/no-du /spool/du-tree /spool/du-tree/first',
          '\r\n' + (blocks + 2) + '\ttotal\r\n');
        assert.match(partial, /du: cannot read or total \/spool\/no-du\r\n/);
        assert.match(partial, /\r\n1\t\/spool\/du-tree\/first\r\n/);
        await command('echo $?', '\r\n1\r\n');
        await command('/spool/du -d 32768 /spool/du-tree', 'usage: du');
        await command('echo $?', '\r\n2\r\n');
        await command('cd /spool/du-tree', prompt);
        await command('/spool/du', '\r\n' + (blocks + 1) + '\t.\r\n');
        await command('cd /root', prompt);
        await command('rm /spool/du-tree/inner/second', prompt);
        await command('rm /spool/du-tree/first', prompt);
        await command('rm /spool/du-tree/empty', prompt);
        await command('rmdir /spool/du-tree/inner', prompt);
        await command('rmdir /spool/du-tree', prompt);
        await command('rm /spool/du', prompt);
        console.log('Passed: native du rounds sizes, limits display depth, and totals accessible operands after errors.');
      }
      await command('edit /usr/src/ports/extra/comm.c', 'Ctrl-W Save  Ctrl-X Exit', false);
      guest.stdin.write('\x0f/spool/editor.txt\r');
      await expect('Cannot save file\x1b[K', false);
      guest.stdin.write('\x0f/spool/source-copy.c\r');
      await expect('Saved\x1b[K', false);
      guest.stdin.write(' \x17\x18');
      await expect(prompt);
      const source = ' ' + readFileSync('ports/extra/comm.c', 'utf8');
      const copied = await command('uuencode /spool/source-copy.c SOURCE.C', '\r\nend\r\n');
      assert.deepEqual(decodeUu(copied, 'SOURCE.C'), Buffer.from(source));
      await command('rm /spool/source-copy.c', prompt);
      console.log('Passed: the editor opens a long read-only source file, creates a CF copy, and preserves an existing target.');
      await command('write /spool/Makefile # more than one sector of rules', prompt);
      for (let line = 0; line < 9; line++) {
        await command('append /spool/Makefile # ' + 'manifest '.repeat(8), prompt);
      }
      await command('append /spool/Makefile result: /spool/source.c', prompt);
      await command('cd /spool', prompt);
      await command('make', 'cc: wrote result');
      await command('./result', prompt);
      await command('echo $?', '\r\n53\r\n');
      await command('rm result', prompt);
      await command('make -f /spool/Makefile result', 'cc: wrote result');
      await command('rm result', prompt);
      await command('rm Makefile', prompt);
      await command('cd /root', prompt);
      console.log('Passed: implicit and explicit make read a manifest longer than one CF sector.');
    }
    const ddSource = shell ? 'dd-cf.c' : 'dd.c';
    await command('cc -o /spool/dd /usr/src/ports/extra/' + ddSource, 'cc: wrote /spool/dd');
    await command('/spool/dd if=/spool/guest.bin of=/spool/dd.bin bs=317 count=5', prompt);
    await command('echo $?', '\r\n0\r\n');
    const copied = await command('uuencode /spool/dd.bin DD.BIN', '\r\nend\r\n');
    assert.deepEqual(decodeUu(copied, 'DD.BIN'), fixture.subarray(0, 1585));
    const quiet = shell ? ' status=none' : '';
    await command('echo abcdef | /spool/dd if=- of=- bs=3 count=1' + quiet, '\r\nabcat286% ');
    await command('echo $?', '\r\n0\r\n');
    const invalidBlock = shell ? 'bs=16385' : 'bs=513';
    for (const option of ['bs=0', invalidBlock, 'bs=17k', 'count=32768', 'count=12z',
      'if=/spool/dd.bin of=/spool/dd.bin']) {
      await command('/spool/dd ' + option, 'usage: dd');
      await command('echo $?', '\r\n2\r\n');
    }
    await command('wc -c /spool/dd.bin', '1585 /spool/dd.bin');
    await command('/spool/dd if=/spool/guest.bin of=/spool/dd.bin count=0', prompt);
    await command('wc -c /spool/dd.bin', '0 /spool/dd.bin');
    if (shell) {
      await command('echo -n abcde | /spool/dd of=/dev/null bs=3',
        '\r\n1+1 records in\r\n1+1 records out\r\n5 bytes transferred\r\n');
      await command('echo -n abcde | /spool/dd of=/spool/dd.bin bs=3 conv=sync',
        '\r\n1+1 records in\r\n2+0 records out\r\n6 bytes transferred\r\n');
      const padded = await command('uuencode /spool/dd.bin DD-PAD', '\r\nend\r\n');
      assert.deepEqual(decodeUu(padded, 'DD-PAD'), Buffer.from('abcde\0'));
      for (const flags of ['sync,', ',sync', 'notrunc,syncx']) {
        await command('/spool/dd of=/spool/dd.bin conv=' + flags, 'usage: dd');
        await command('echo $?', '\r\n2\r\n');
      }
      await command('wc -c /spool/dd.bin', '6 /spool/dd.bin');
      await command('echo -n ABCDEFGHI > /spool/dd.bin', prompt);
      await command('echo -n xy | /spool/dd of=/spool/dd.bin bs=3 seek=1 conv=sync,notrunc', prompt);
      const preserved = await command('uuencode /spool/dd.bin DD-SYNC', '\r\nend\r\n');
      assert.deepEqual(decodeUu(preserved, 'DD-SYNC'), Buffer.from('ABCxy\0GHI'));
      await command('echo -n ABCDEF > /spool/dd.bin', prompt);
      await command('echo -n xy | /spool/dd of=/spool/dd.bin bs=2 seek=1 conv=notrunc', prompt);
      await command('cat /spool/dd.bin', '\r\nABxyEF' + prompt);
      await command('echo -n uv | /spool/dd of=/spool/dd.bin bs=2 seek=1', prompt);
      await command('cat /spool/dd.bin', '\r\nABuv' + prompt);
      await command('echo -n Z | /spool/dd of=/spool/dd.bin bs=1 seek=8 conv=notrunc', prompt);
      const extended = await command('uuencode /spool/dd.bin DD-SEEK', '\r\nend\r\n');
      assert.deepEqual(decodeUu(extended, 'DD-SEEK'), Buffer.from('ABuv\0\0\0\0Z'));
      await command('/spool/dd if=/dev/zero of=/spool/dd.bin count=96 status=none', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('echo -n xy | /spool/dd of=/spool/dd.bin bs=2 seek=20000 status=none', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('wc -c /spool/dd.bin', '40002 /spool/dd.bin');
      await command('/spool/dd if=/spool/dd.bin bs=2 skip=20000 count=1 status=none', '\r\nxy' + prompt);
      console.log('Passed: dd seek preserves preceding bytes, truncates or preserves the tail, and fills holes with zeros.');
      await command(`echo alpha | tee '/spool/tee test' | grep alpha`, '\r\nalpha\r\n');
      await command('cat /spool/tee test', '\r\nalpha\r\n');
      const buffer = '/spool/dd if=/spool/guest.bin bs=350 count=2';
      await command(`${buffer} | tee '/spool/tee test' > /dev/null`, prompt);
      await command(`${buffer} | tee -a '/spool/tee test' > /dev/null`, prompt);
      await command('wc -c /spool/tee test', '1400 /spool/tee test');
      await command('echo first | tee /tmp/tee-test', '\r\nfirst\r\n');
      await command('echo second | tee -a /tmp/tee-test', '\r\nsecond\r\n');
      await command('cat /tmp/tee-test', '\r\nfirst\r\nsecond\r\n');
      await command('rm /tmp/tee-test', prompt);
      await command('write /spool/tee.in skipped', prompt);
      await command('append /spool/tee.in remaining', prompt);
      await command('exec 3< /spool/tee.in', prompt);
      await command('read -u 3 SKIPPED', prompt);
      await command('tee /spool/tee.a /spool/tee.b <&3', '\r\nremaining\r\n');
      await command('read -u 3 END', prompt);
      await command('echo $?', '\r\n1\r\n');
      await command('exec 3<&-', prompt);
      await command('echo grouped | (tee -a /spool/tee.a /spool/tee.b)', '\r\ngrouped\r\n');
      await command('cat /spool/tee.a', '\r\nremaining\r\ngrouped\r\n');
      await command('cat /spool/tee.b', '\r\nremaining\r\ngrouped\r\n');
      await command('rm /spool/tee.in /spool/tee.a /spool/tee.b', prompt);
      console.log('Passed: tee copies seekable input from the current offset to every output.');
    }
    await command('rm /spool/dd.bin', prompt);
    await command('rm /spool/dd', prompt);
    console.log('Passed: native dd copies exact binary blocks, works in a pipe, and validates counts.');
    await command('cc /usr/src/usr.bin/fdcp/fdcp.c', 'bytes of 80286 code');
    await command('./a.out /etc/passwd /spool/passwd', prompt);
    await command('echo $?', '\r\n0\r\n');
    if (directories) {
      await command('./a.out /spool/projects/notes/guide /spool/projects/native.txt', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cat /spool/projects/native.txt', '\r\nnested\r\n');
    }
    await command('write /root/boot-proof native CF boot', prompt);
    await command('write /root/rc append /spool/startup boot-script', prompt);
    await command('echo $?', '\r\n0\r\n');
    if (directories) await command('append /root/rc export PATH=/spool/projects', prompt);
    if (shell) await command('write /root/rc.local append /spool/startup local-script', prompt);
    await command('echo $?', '\r\n0\r\n');
    assert.match(await command('sync', 'Disk generation '), /Disk generation [1-9]\d*/);
    await command('write /spool/calc.c int main(void){puts("large native program"); return 0', prompt);
    for (let term = 0; term < 590; term += 24) {
      await command('append /spool/calc.c ' + '+257'.repeat(Math.min(24, 590 - term)), prompt);
    }
    await command('append /spool/calc.c ; }', prompt);
    await command('cc /spool/calc.c', 'bytes of 80286 code');
    await command('./a.out', '\r\nlarge native program\r\n');
    await command('echo $?', '\r\n78\r\n');
    await command('cc -o /spool/calc /spool/calc.c', 'cc: wrote /spool/calc');
    const listing = await command('size /spool/calc', 'text data');
    const sizes = listing.match(/\r\n(\d+) (\d+) 0 +\/spool\/calc/);
    assert.ok(sizes && Number(sizes[1]) > 1536 && Number(sizes[2]) > 0, listing);
    await command('/spool/calc', '\r\nlarge native program\r\n');
    await command('echo $?', '\r\n78\r\n');
    await command('cat /spool/calc > /spool/copy', prompt);
    await command('/spool/copy', '\r\nlarge native program\r\n');
    await command('echo $?', '\r\n78\r\n');
    await command('write /spool/proof one', prompt);
    await command('echo two >> /spool/proof', prompt);
    await command('append /spool/proof three', prompt);
    await command('cd /spool', prompt);
    await command('tail -n 2 < proof', '\r\ntwo\r\nthree\r\n');
    await command('write /root/stop write /root/halt-proof save on halt', prompt);
    await command('append /root/stop halt', prompt);
    await command('sh /root/stop', 'System halted\r\n', false);
  });
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'guest.bin', toHost]);
  assert.deepEqual(readFileSync(toHost), fixture);
  console.log('Passed: host import to a CF partition, guest rename, and byte-for-byte export from the disk image.');
  if (shell) {
    const teeExport = join(scratch, 'tee.bin');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'tee test', teeExport]);
    const block = fixture.subarray(0, 700);
    assert.deepEqual(readFileSync(teeExport), Buffer.concat([block, block]));
    console.log('Passed: tee copies a pipeline to stdout and appends exact binary data to CF or text to RAM.');
  }
  execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'editor.txt', editorOutput]);
  const editedText = shell
    ? editorText.replace('Line 1 from', 'LZine 1 from').replace('Line 25 from', 'PLine 25 from')
    : 'Z' + editorText;
  assert.equal(readFileSync(editorOutput, 'utf8'), editedText + 'end marker\r\n');
  console.log('Passed: screen and line editing a multi-sector spool file, with exact saved bytes.');
  if (directories) {
    const nestedExport = join(scratch, 'nested-out.txt');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'projects/saved.txt', nestedExport]);
    assert.deepEqual(readFileSync(nestedExport), readFileSync(editorOutput));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'projects/notes/host note.txt', editorInput]);
    const noteExport = join(scratch, 'host note.txt');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'projects/notes/host note.txt', noteExport]);
    assert.deepEqual(readFileSync(noteExport), readFileSync(editorInput));
    const control = spawnSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'invalid\n', editorInput]);
    assert.equal(control.status, 1);
    assert.match(control.stderr.toString(), /relative spool path/);
  }
  if (wide) {
    const exported = join(scratch, 'wide-export.txt');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'get', disk, 'renamed-high/payload', exported]);
    assert.equal(readFileSync(exported, 'ascii'), shell ? 'last sector range\n' : 'last sector range\r\n');
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'renamed-high/host', editorInput]);
  }
  const archiveTree = join(scratch, 'tar-tree');
  const archivePrefix = 'd'.repeat(90);
  const archiveLeaf = 'an-entry-with-a-ustar-prefix';
  const archiveEntry = archivePrefix + '/' + archiveLeaf;
  const archiveFile = join(scratch, 'test.tar');
  const badArchiveFile = join(scratch, 'bad.tar');
  if (shell && directories) {
    for (const [name, contents] of [
      ['comm-left', 'alpha\r\nonly-left\r\nsame\r\nzebra'],
      ['comm-right', 'alpha\nbeta\nsame\ny\n'],
      ['comm-edge', 'a'.repeat(255) + '\r\n' + 'b'.repeat(256) + '\n'],
    ]) {
      const path = join(scratch, name);
      writeFileSync(path, contents);
      execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, name, path]);
    }
    const recipe = join(scratch, 'recipe.mk');
    writeFileSync(recipe, [
      'TOOL = false', 'LOOP = $(LOOP)', 'LONG = ' + 'x'.repeat(100),
      'make-proof :\tmake-proof.c unused.c',
      '\t@${TOOL} -o $@ $<', '\t@echo ${MISSING}built $@ from $< for \'$$1\'',
      'TOOL = $(CC)',
      'build:', '\t@echo first > \'/spool/recipe output\'',
      '\t@echo second | grep -q second', '\t@echo third >> \'/spool/recipe output\'',
      'check:', '\t@echo recipe output',
      'fail:', '\t@false', '\t@echo unreachable > /spool/recipe-failed', '',
      'cycle:', '\t@echo $(LOOP)',
      'overflow:', '\t@echo $(LONG)$(LONG)', '',
      'batch: make-proof followup',
      'followup: report',
      'report:', '\t@echo finished $@',
      'cycle-build: cycle-build',
      'failed-batch: cycle-build report', '',
    ].join('\n'));
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'recipe.mk', recipe]);
    mkdirSync(join(archiveTree, archivePrefix), { recursive: true });
    writeFileSync(join(archiveTree, 'first'), 'first file');
    writeFileSync(join(archiveTree, 'payload'), fixture.subarray(0, 1025));
    writeFileSync(join(archiveTree, archiveEntry), 'long name');
    writeFileSync(join(archiveTree, 'empty'), '');
    execFileSync('tar', ['--format=ustar', '-cf', archiveFile, '-C', archiveTree,
      'first', 'payload', archiveEntry, 'empty'], { env: { ...process.env, COPYFILE_DISABLE: '1' } });
    const badArchive = readFileSync(archiveFile);
    badArchive[0] ^= 1;
    writeFileSync(badArchiveFile, badArchive);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'test.tar', archiveFile]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'bad.tar', badArchiveFile]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'pax-data', join(archiveTree, 'payload')]);
    execFileSync(process.execPath, ['tools/cfspool.mjs', 'put', disk, 'pax empty', join(archiveTree, 'empty')]);
  }
  await withGuest(serial, async (_guest, expect, command) => {
    await expect('CF snapshots mounted');
    if (shell) await command('rm /spool/tee test', prompt);
    await command('cat /root/boot-proof', 'native CF boot');
    await command('cat /root/halt-proof', 'save on halt');
    await command('cat /spool/passwd', 'guest:*:1000:1000');
    await command('cat /spool/startup', '\r\nboot-script\r\n');
    if (shell) await command('cat /spool/startup', '\r\nboot-script\r\nlocal-script\r\n');
    if (shell && directories) {
      await command('write make-proof.c int main(void) { return 42; }', prompt);
      await command('write unused.c /* checked as a prerequisite */', prompt);
      const variableBuild = await command('make -f /spool/recipe.mk',
        '\r\nbuilt make-proof from make-proof.c for $1\r\n');
      assert.match(variableBuild, /cc: wrote make-proof/);
      for (const [expression, status] of [
        ['[ "" = "" ]', 0], ['test -z ""', 0], ['test -n ""', 1],
        ['[ "a b" != "a  b" ]', 0], ['[ "a b" = "a b" ]', 0],
        ['[ -x ./make-proof ]', 0], ['test -x /bin/sh', 0],
        ['test -x /spool/recipe.mk', 1], ['test -s /spool/recipe.mk', 0],
        ['test ! -s /dev/null', 0], ['test -r /spool/recipe.mk', 0],
        ['test -w /spool/recipe.mk', 0], ['test -w ./make-proof', 0],
        ['[ -c /dev/null ]', 0], ['test -c /etc/services', 1],
        ['test -t 0', 0], ['test -t 1', 0], ['test -t 2', 0], ['test -t 3', 1],
        ['test -t bad', 2], ['echo input | test -t 0', 1], ['echo input | test -t 1', 0],
        ['test -t 0 < /dev/null', 1], ['test -t 0 < /etc/services', 1],
        ['test -t 1 > /dev/null', 1], ['test -t 2 > /dev/null', 0],
        ['test -t 2 > /dev/null 2>&1', 1], ['TTY=$(test -t 1)', 1],
        ['[ -32768 -lt +32767 ]', 0], ['[ 7 -eq +7 ]', 0],
        ['[ -3 -ge -4 ]', 0], ['[ 1 -gt 1 ]', 1], ['[ 1 -ge 1 ]', 0],
        ['[ 5 -ne 5 ]', 1], ['[ 0 -le -1 ]', 1], ['[ 32768 -eq 0 ]', 1],
        ['[ 2147483648 -eq 0 ]', 2],
        ['[ a = b', 2], ['test -z "unterminated', 2],
      ]) {
        await command(expression, prompt);
        await command('echo $?', `\r\n${status}\r\n`);
      }
      await command('unset TTY', prompt);
      console.log('Passed: shell tests handle signed comparisons, path types, terminal descriptors after redirection, and malformed input.');
      await command('tty', '\r\n/dev/ttyv0\r\n');
      await command('tty | cat', '\r\n/dev/ttyv0\r\n');
      await command('echo input | tty', '\r\nnot a tty\r\n');
      await command('echo $?', '\r\n1\r\n');
      for (const [line, status] of [['tty -s', 0], ['tty -s < /etc/services', 1]]) {
        assert.equal(await command(line, prompt), line + '\r\n' + prompt);
        await command('echo $?', `\r\n${status}\r\n`);
      }
      await command('tty -unknown', 'usage: tty [-s]');
      await command('echo $?', '\r\n2\r\n');
      await command('CC=cc', prompt);
      await command('$CC -o make-proof make-proof.c', 'cc: wrote make-proof');
      await command('export PHRASE="hello from the shell"', prompt);
      await command('COPY="${PHRASE}!"', prompt);
      await command('test "$COPY" = "hello from the shell!"', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command("echo '$COPY' escaped\\$COPY", '\r\n$COPY escaped$COPY\r\n');
      await command('echo "$COPY" | grep -q hello', prompt);
      await command('echo $?', '\r\n0\r\n');
      const exported = await command('env', '\r\nPHRASE=hello from the shell\r\n');
      assert.doesNotMatch(exported, /\r\nCOPY=/);
      await command('PHRASE="updated value"', prompt);
      await command('env', '\r\nPHRASE=updated value\r\n');
      await command('unset PHRASE', prompt);
      await command('echo "empty=${PHRASE}"', '\r\nempty=\r\n');
      await command('echo "${bad"', 'sh: invalid or long parameter expansion');
      await command('echo "status=$?"', '\r\nstatus=2\r\n');
      await command('EMPTY=', prompt);
      await command('echo "${MISSING-default}|${EMPTY-default}|${EMPTY:-default}"',
        '\r\ndefault||default\r\n');
      await command('echo "${MISSING+set}|${EMPTY+set}|${EMPTY:+set}|${COPY:+yes}"',
        '\r\n|set||yes\r\n');
      await command('echo "${MISSING:-${EMPTY:-${COPY-cc}}}"', '\r\nhello from the shell!\r\n');
      await command('echo "${COPY:-wrong}"', '\r\nhello from the shell!\r\n');
      await command('echo "${COPY:+value with spaces}"', '\r\nvalue with spaces\r\n');
      await command('echo ${MISSING:-"quoted } brace"}', '\r\nquoted } brace\r\n');
      await command('echo "${MISSING:-no closing brace"', 'sh: invalid or long parameter expansion');
      await command('echo $?', '\r\n2\r\n');
      await command('VALUE=/usr/local/bin/cc', prompt);
      await command('echo "${VALUE#*/}|${VALUE##*/}|${VALUE%/*}|${VALUE%%/*}"',
        '\r\nusr/local/bin/cc|cc|/usr/local/bin|\r\n');
      await command('MASK=/\'*/\'', prompt);
      await command('echo "${VALUE##${MASK#/}}|${VALUE##${MISSING:-*/}}|${VALUE#nomatch}"', '\r\ncc|cc|/usr/local/bin/cc\r\n');
      await command('VALUE=\'*abc*\'', prompt);
      await command('echo "${VALUE#\\*}|${VALUE%"*"}|${VALUE#[*]}|${MISSING%%*}"', '\r\nabc*|*abc|abc*|\r\n');
      await command('VALUE=\'keep words.c\'', prompt);
      await command('echo "[${VALUE%.?}]" "[${VALUE##*}]"', '\r\n[keep words] []\r\n');
      for (const name of ['VALUE', 'MASK']) await command('unset ' + name, prompt);
      await command(': "${OPT:=two words}"', prompt);
      await command('echo "${OPT:=wrong}|${OPT}"', '\r\ntwo words|two words\r\n');
      await command('echo "${EMPTY=wrong}|${EMPTY:=filled}|${EMPTY}"', '\r\n|filled|filled\r\n');
      await command('echo "${OUTER:=${INNER:=nested}}|${OUTER}|${INNER}"', '\r\nnested|nested|nested\r\n');
      await command('OLDPATH=$PATH', prompt);
      await command('PATH=', prompt);
      await command('echo "${PATH:=/spool/bin}|${PATH}"', '\r\n/spool/bin|/spool/bin\r\n');
      await command('PATH="$OLDPATH"', prompt);
      for (const name of ['OPT', 'OUTER', 'INNER', 'OLDPATH']) await command('unset ' + name, prompt);
      await command('ONE=first', prompt);
      await command('TWO=second', prompt);
      await command('NAME=TWO', prompt);
      await command('unset -v ONE "$NAME" NAME', prompt);
      await command('echo "$?|${ONE+set}|${TWO+set}|${NAME+set}"', '\r\n0|||\r\n');
      await command('unset -vx ONE', 'sh: expected NAME');
      await command('unset EMPTY', prompt);
      await command('unset CC COPY USER LOGNAME SHELL', prompt);
      await command('LIMITTEST=' + 'a'.repeat(120), prompt);
      await command('echo "$?"', '\r\n0\r\n');
      const fill = await fillShellVariables(command);
      await command('LIMITTEST=' + 'z'.repeat(140), 'sh: variable table is full');
      await command('echo "$LIMITTEST"', '\r\n' + 'a'.repeat(120) + '\r\n');
      for (const name of [...fill, 'LIMITTEST']) await command('unset ' + name, prompt);
      console.log('Passed: shell variables support command and quoted argument expansion, export, unset, and atomic updates at capacity.');
      console.log('Passed: shell parameter modifiers distinguish unset and empty values and expand nested defaults.');
      console.log('Passed: shell parameter patterns remove shortest or longest prefixes and suffixes with nested expansion and quoted wildcards.');
      console.log('Passed: shell default assignments preserve spaces, handle nesting and update PATH without losing the command.');
      await command('./make-proof', prompt);
      await command('echo $?', '\r\n42\r\n');
      const batch = await command('make -f /spool/recipe.mk batch', '\r\nfinished report\r\n');
      assert.match(batch, /built make-proof from make-proof.c for \$1\r\nfinished report/);
      const failedBatch = await command('make -f /spool/recipe.mk failed-batch', 'make: bad or missing rule');
      assert.doesNotMatch(failedBatch, /finished report/);
      await command('echo $?', '\r\n1\r\n');
      await command('make -f /spool/recipe.mk cycle', 'make: invalid or oversized recipe expansion');
      await command('echo $?', '\r\n2\r\n');
      await command('make -f /spool/recipe.mk overflow', 'make: invalid or oversized recipe expansion');
      await command('echo $?', '\r\n2\r\n');
      await command('rm make-proof.c', prompt);
      await command('rm unused.c', prompt);
      await command('rm make-proof', prompt);
      await command('make -f /spool/recipe.mk build', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cat /spool/recipe output', '\r\nfirst\r\nthird\r\n');
      await command('make -f /spool/recipe.mk check | grep recipe', '\r\nrecipe output\r\n');
      await command('make -f /spool/recipe.mk fail', prompt);
      await command('echo $?', '\r\n1\r\n');
      await command('cat /spool/recipe-failed', 'No such file');
      await command('rm /spool/recipe output', prompt);
      await command('rm /spool/recipe.mk', prompt);
      console.log('Passed: make expands variables and automatic rule names, and bounds recursive and long expansions.');
      console.log('Passed: make builds nested groups of targets in order and stops on a cyclic prerequisite.');
      console.log('Passed: make recipes redirect and pipe output, preserve outer I/O, and stop on failure.');
      await command('srcmount', 'Mounted read-only /usr/src overlay');
      await checkComm(command);
      await command('cc -o /spool/tar /usr/src/ports/extra/tar.c', 'cc: wrote /spool/tar');
      await command('/spool/tar -tf /spool/test.tar', '\r\nfirst\r\npayload\r\n' + archiveEntry + '\r\nempty\r\n');
      await command('/spool/tar -tf - < /spool/test.tar', '\r\nfirst\r\npayload\r\n' + archiveEntry + '\r\nempty\r\n');
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/tar tf /spool/bad.tar', 'tar: incomplete or invalid archive');
      await command('echo $?', '\r\n1\r\n');
      await command('/spool/tar -xOf /spool/test.tar payload > /spool/member', prompt);
      await command('echo $?', '\r\n0\r\n');
      const member = await command('uuencode /spool/member MEMBER.BIN', '\r\nend\r\n');
      assert.deepEqual(decodeUu(member, 'MEMBER.BIN'), fixture.subarray(0, 1025));
      await command('/spool/tar -xOf /spool/test.tar empty > /spool/member', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('wc -c /spool/member', '\r\n0 /spool/member\r\n');
      await command('/spool/tar -xOf /spool/test.tar ' + archiveEntry, '\r\nlong name' + prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/tar -xOf /spool/test.tar pay', 'tar: member not found');
      await command('echo $?', '\r\n1\r\n');
      await command('rm /spool/member', prompt);
      await command('rm /spool/test.tar', prompt);
      await command('rm /spool/bad.tar', prompt);
      await command('cc -o /spool/pax /usr/src/ports/extra/pax.c', 'cc: wrote /spool/pax');
      await command('cd /spool', prompt);
      await command('mkdir archive-dir', prompt);
      await command('mkdir archive-dir/empty', prompt);
      await command('cat pax-data > "archive-dir/nested payload"', prompt);
      await command('/spool/pax -w /spool/pax-data "pax empty" archive-dir > /spool/created.tar', prompt);
      await command('echo $?', '\r\n0\r\n');
      const listing = await command('/spool/tar -tf - < /spool/created.tar', '\r\nspool/pax-data\r\npax empty\r\n');
      for (const entry of ['archive-dir', 'archive-dir/empty', 'archive-dir/nested payload']) {
        assert.ok(listing.includes('\r\n' + entry + '\r\n'), listing);
      }
      await command('echo $?', '\r\n0\r\n');
      const encoded = await command('uuencode /spool/created.tar CREATED.TAR', '\r\nend\r\n');
      const archive = decodeUu(encoded, 'CREATED.TAR');
      assert.deepEqual(archive.subarray(-1024), Buffer.alloc(1024));
      const created = join(scratch, 'created.tar');
      writeFileSync(created, archive);
      assert.deepEqual(execFileSync('tar', ['-tf', created], { encoding: 'utf8' }).trimEnd().split('\n').sort(),
        ['archive-dir', 'archive-dir/empty', 'archive-dir/nested payload', 'pax empty', 'spool/pax-data']);
      assert.deepEqual(execFileSync('tar', ['-xOf', created, 'spool/pax-data']), fixture.subarray(0, 1025));
      assert.deepEqual(execFileSync('tar', ['-xOf', created, 'archive-dir/nested payload']), fixture.subarray(0, 1025));
      assert.equal(execFileSync('tar', ['-xOf', created, 'pax empty']).length, 0);
      await command('/spool/pax -w /spool/missing > /dev/null', 'pax: cannot archive /spool/missing');
      await command('echo $?', '\r\n1\r\n');
      await command('cd /root', prompt);
      await command('rm /spool/pax', prompt);
      await command('rm /spool/pax-data', prompt);
      await command('rm /spool/pax empty', prompt);
      await command('rm /spool/archive-dir/nested payload', prompt);
      await command('rmdir /spool/archive-dir/empty', prompt);
      await command('rmdir /spool/archive-dir', prompt);
      console.log('Passed: native pax archives directories and regular files for guest and host tar.');
      await command('rm /spool/tar', prompt);
      console.log('Passed: native tar lists USTAR paths, extracts exact binary and empty members, and rejects bad checksums.');
      await command('cc -o /spool/untar /usr/src/ports/extra/untar.c', 'cc: wrote /spool/untar');
      await command('mkdir /spool/restore', prompt);
      await command('cd /spool/restore', prompt);
      await command('/spool/untar - < /spool/created.tar', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('test -d archive-dir/empty', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('/spool/untar /spool/created.tar', 'invalid archive or destination');
      await command('echo $?', '\r\n1\r\n');
      const nested = await command('uuencode spool/pax-data RESTORED.BIN', '\r\nend\r\n');
      assert.deepEqual(decodeUu(nested, 'RESTORED.BIN'), fixture.subarray(0, 1025));
      await command('cmp -s spool/pax-data "archive-dir/nested payload"', prompt);
      await command('echo $?', '\r\n0\r\n');
      await command('cd /root', prompt);
      await command('rm /spool/restore/spool/pax-data', prompt);
      await command('rmdir /spool/restore/spool', prompt);
      await command('rm /spool/restore/pax empty', prompt);
      await command('rm /spool/restore/archive-dir/nested payload', prompt);
      await command('rmdir /spool/restore/archive-dir/empty', prompt);
      await command('rmdir /spool/restore/archive-dir', prompt);
      await command('rmdir /spool/restore', prompt);
      await command('rm /spool/untar', prompt);
      await command('rm /spool/created.tar', prompt);
      console.log('Passed: native untar restores directories and exact binary data while preserving existing files.');
      await checkTextSwap(command);
    }
    if (wide) {
      await command('cat /spool/renamed-high/payload', '\r\nlast sector range\r\n');
      await command('wc -l /spool/renamed-high/host', '\r\n' + editorLines + ' /spool/renamed-high/host\r\n');
      console.log('Passed: all 112 CF slots, high-sector file I/O, and host transfer through a high-slot parent after reboot.');
    }
    if (directories) {
      await command('bin', prompt);
      await command('echo $?', '\r\n53\r\n');
      console.log('Passed: native command search handles multiple directories and the boot script restores PATH.');
    }
    await command('fault', 'kernel: user task faulted, restarting shell');
    const startupOrder = shell ? '\r\nboot-script\r\nlocal-script\r\n' : '\r\nboot-script\r\n';
    const startup = await command('cat /spool/startup', startupOrder);
    assert.equal(startup.split('\r\nboot-script\r\n').length, 2);
    if (shell) {
      assert.equal(startup.split('\r\nlocal-script\r\n').length, 2);
      console.log('Passed: rc.local runs after /root/rc at boot and does not repeat on shell restart.');
    }
    await command('cat /spool/proof', '\r\none\r\ntwo\r\nthree\r\n');
    await command('echo short > /spool/proof', prompt);
    const replaced = await command('cat /spool/proof', '\r\nshort\r\n');
    assert.ok(!replaced.includes('\r\ntwo\r\n'));
    await command('/spool/calc', '\r\nlarge native program\r\n');
    await command('echo $?', '\r\n78\r\n');
    if (directories) {
      await command('cat /spool/projects/notes/guide', '\r\nnested\r\n');
      await command('cat /spool/projects/guide', '\r\nnearby\r\n');
      await command('wc -l /spool/projects/notes/host note.txt', '\r\n' + editorLines + ' /spool/projects/notes/host note.txt\r\n');
      const names = await command((shell ? 'ls -1' : 'ls') + ' /spool/projects', '\r\nnotes\r\n');
      assert.ok(!names.includes('\r\nempty\r\n') && names.includes('\r\nsaved.txt\r\n'));
      console.log('Passed: nested CF directories, directory renames, host transfer and reboot recovery.');
    }
  });
  console.log('Passed: standalone CF boot with 1 MiB, larger native executables on CF, and reboot recovery.');

  const bytes = readFileSync(disk);
  const partitionLba = bytes.readUInt32LE(454);
  if (wide) {
    const partitionSectors = bytes.readUInt32LE(458);
    const bankA = (partitionLba + spoolLba + (wideGroupCount - 1) * groupSectors) * sectorBytes;
    const bankB = bankA + sectorBytes;
    const generationA = bytes.readUInt16LE(bankA + generationOffset);
    const generationB = bytes.readUInt16LE(bankB + generationOffset);
    const latest = ((generationB - generationA) << 16) > 0 ? bankB : bankA;
    bytes[latest] ^= 1;
    writeFileSync(disk, bytes);
    const names = execFileSync(process.execPath, ['tools/cfspool.mjs', 'ls', disk], { encoding: 'utf8' });
    assert.match(names, /\thigh\/payload\n/);
    assert.doesNotMatch(names, /\trenamed-high\//);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect(prompt);
      await command('cat /spool/high/payload', '\r\nlast sector range\r\n');
      await command('cat /spool/renamed-high/payload', 'No such file');
    });
    bytes[latest] ^= 1;
    console.log('Passed: the host and kernel fall back to the older directory in the last spool group.');
    bytes.writeUInt32LE(wideVolumeSectors, 458);
    writeFileSync(disk, bytes);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect('rootfs: CF partition, read-only files loaded on demand');
      await command('cat /spool/renamed-high/payload', '\r\nlast sector range\r\n');
    });
    console.log('Passed: the kernel keeps the wide spool accessible with the original 6 MiB partition size.');
    bytes.writeUInt32LE(volumeSectors, 458);
    writeFileSync(disk, bytes);
    const truncated = spawnSync(process.execPath, ['tools/cfspool.mjs', 'ls', disk]);
    assert.equal(truncated.status, 1);
    assert.match(truncated.stderr.toString(), /No readable spool directory groups/);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect('rootfs: CF partition, read-only files loaded on demand');
      await command('cat /spool/renamed-high/payload', 'No such file');
    });
    bytes.writeUInt32LE(partitionSectors, 458);
    writeFileSync(disk, bytes);
    console.log('Passed: the host and kernel reject the wide spool when the partition is declared too small.');
  }
  if (shell) {
    for (const base of ['2000-02-29T12:34:56', '2079-12-31T23:00:00']) {
      const time = new Date(base + 'Z');
      const timestamp = time.getTime() / 1000;
      const high = '0x' + (timestamp >>> 16).toString(16);
      const low = '0x' + (timestamp & 65535).toString(16);
      await withGuest([...serial, '-rtc', 'base=' + base + ',clock=vm'], async (_guest, expect, command) => {
        await expect(prompt);
        await command('write /root/time.c int main(void){int t[4]; int elapsed;', prompt);
        await command('append /root/time.c if(gettimeofday(t,0) || t[1]!=' + high + ') return 1;', prompt);
        await command('append /root/time.c elapsed=t[0]-' + low + '; if(elapsed<0 || elapsed>30) return 2;', prompt);
        await command('append /root/time.c if(t[2] || t[3] || gettimeofday(t,1)!=-1) return 3; return 43;}', prompt);
        await command('cc /root/time.c', 'bytes of 80286 code');
        await command('./a.out', prompt);
        await command('echo $?', '\r\n43\r\n');
        await command('head -n 1 /usr/include/sys/time.h', '#ifndef _SYS_TIME_H_');
        await command('ar t /lib/libc.a', '\r\ngettimeofday.o\r\n');
        await command('write /root/rtc.c #include <sys/time.h>', prompt);
        await command('append /root/rtc.c int main(void){char t[7]; if(rtcget(t)) return 1;', prompt);
        await command(`append /root/rtc.c if(t[3]!=${time.getUTCDate()} || t[4]!=${time.getUTCMonth() + 1}) return 2;`, prompt);
        await command(`append /root/rtc.c if(t[5]!=${time.getUTCDay()} || t[6]!=${time.getUTCFullYear() - 1900}) return 3;`, prompt);
        await command(`append /root/rtc.c if(t[1]!=${time.getUTCMinutes()} || t[2]!=${time.getUTCHours()}) return 4;`, prompt);
        await command('append /root/rtc.c return 43;}', prompt);
        await command('cc /root/rtc.c', 'bytes of 80286 code');
        await command('./a.out', prompt);
        await command('echo $?', '\r\n43\r\n');
        await command('rm /root/time.c', prompt);
        await command('rm /root/rtc.c', prompt);
      });
    }
    console.log('Passed: native gettimeofday and rtcget read leap-day and post-2038 RTC dates.');
    await checkDateFormatting(serial);
    await withGuest([...serial, '-rtc', 'base=2000-01-01T00:00:00,clock=vm'], async (_guest, expect, command) => {
      await expect(prompt);
      await command('date -u 4402290123.45', '2044-02-29 01:23:');
      await command('echo $?', '\r\n0\r\n');
      for (const date of ['4302290123.45', '4402292523.45', '4402290123.60', '4402290123.4']) {
        await command('date ' + date, 'date: could not set RTC');
        await command('echo $?', '\r\n1\r\n');
      }
      await command('date +%F', '\r\n2044-02-29\r\n');
      await command('date 7901012359', '2079-01-01 23:59:0');
      await command('date +%F', '\r\n2079-01-01\r\n');
      await command('date 8001010000.01', '1980-01-01 00:00:0');
      await command('date +%F', '\r\n1980-01-01\r\n');
    });
    console.log('Passed: the root console sets leap-day, post-2038, and pivot-year RTC dates and rejects invalid input.');
    const { overlays } = shellBinary(readFileSync(shell));
    if (overlays.length) {
      const offset = (partitionLba + overlays[0].lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (guest, expect, command) => {
        await expect(prompt);
        await command('cc /spool/source.c', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        if (overlays.some(({ label }) => label === 'shell_assembler_overlay')) {
          await command('write /root/recovery.s mov ax, 43', prompt);
          await command('append /root/recovery.s ret', prompt);
          await command('as -o /root/recovery /root/recovery.s', 'as: wrote /root/recovery');
          await command('/root/recovery', prompt);
          await command('echo $?', '\r\n43\r\n');
        }
        await command('browse /spool', 'Enter Open', false);
        guest.stdin.write('q');
        await expect(prompt);
        await command('man 1 sh | head -n 1', 'SH(1)  286BSD General Commands');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged compiler overlay left the shell, assembler and editor available.');
    }
    const assembler = overlays.find(({ label }) => label === 'shell_assembler_overlay');
    if (assembler) {
      const offset = (partitionLba + assembler.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('make kernel /usr/src/sys/i286/clock.s', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('cc /spool/source.c', 'bytes of 80286 code');
        await command('./a.out', prompt);
        await command('echo $?', '\r\n53\r\n');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged assembler overlay blocks clock assembly and leaves the native C compiler available.');
    }
    const compilerLibrary = overlays.find(({ label }) => label === 'shell_cc_library_overlay');
    if (compilerLibrary) {
      const offset = (partitionLba + compilerLibrary.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('write /root/opt.c int main(int argc,char **argv){return getopt(argc,argv,"a");}', prompt);
        await command('cc /root/opt.c', 'cc: source line ');
        await command('echo $?', '\r\n1\r\n');
        await command('cc /spool/source.c', 'bytes of 80286 code');
        await command('./a.out', prompt);
        await command('echo $?', '\r\n53\r\n');
      });
      bytes[offset] ^= 1;
      console.log('Passed: damage to the compiler library overlay leaves ordinary native C builds available.');
    }
    const pager = overlays.find(({ label }) => label === 'shell_pager_overlay');
    if (pager) {
      const offset = (partitionLba + pager.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('less /etc/services', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('man 1 sh', 'Cannot load CF command');
        await command('test -f /etc/passwd', 'Cannot load CF command');
        await command('man 1 sh | head -n 1', 'SH(1)  286BSD General Commands');
        await command('top -b', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('echo abc | rev', '\r\ncba\r\n');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged pager overlay leaves filters and piped manual output available.');
    }
    const filters = overlays.find(({ label }) => label === 'shell_filter_overlay');
    if (filters) {
      const offset = (partitionLba + filters.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (guest, expect, command) => {
        await expect(prompt);
        await command('sort /etc/passwd', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('md5 -q /spool/source.c', '\r\n' + createHash('md5')
          .update(readFileSync(sourceFile)).digest('hex') + '\r\n');
        await command('write /root/recover.c int main(void){return 37;}', prompt);
        await command('cc /root/recover.c', 'bytes of 80286 code');
        await command('./a.out', prompt);
        await command('echo $?', '\r\n37\r\n');
        await command('browse /spool', 'Enter Open', false);
        guest.stdin.write('q');
        await expect(prompt);
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged text filter overlay left the compiler and editor overlay available.');
    }
    const admin = overlays.find(({ label }) => label === 'shell_admin_overlay');
    if (admin) {
      const offset = (partitionLba + admin.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('find /etc/passwd -name passwd', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('md5 -q /spool/source.c', '\r\n' + createHash('md5')
          .update(readFileSync(sourceFile)).digest('hex') + '\r\n');
        await command('ifconfig lo0', 'Cannot load CF command');
        await command('file /etc/passwd', '\r\n/etc/passwd: text\r\n');
        await command('sort /etc/passwd', 'root:');
        await command('echo kept > /tmp/admin-recovery', prompt);
        await command('echo $?', '\r\n0\r\n');
        await command('echo refused 2>/tmp/admin-recovery', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('set -C', prompt);
        await command('echo $?', '\r\n0\r\n');
        await command('echo refused >| /tmp/admin-recovery', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('cat /tmp/admin-recovery', '\r\nkept\r\n');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged administration overlay leaves ordinary stdout and filters available and preserves files when other redirections fail.');
    }
    const build = overlays.find(({ label }) => label === 'shell_build_overlay');
    if (build) {
      const offset = (partitionLba + build.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('make -f /usr/src/ports/Makefile.cf', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('md5 /etc/passwd', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('cc /spool/source.c', 'bytes of 80286 code');
        await command('./a.out', prompt);
        await command('echo $?', '\r\n53\r\n');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged make overlay leaves the native compiler available.');
    }
    const fileCommands = overlays.find(({ label }) => label === 'shell_files_overlay');
    if (fileCommands) {
      const offset = (partitionLba + fileCommands.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('cp /etc/passwd /tmp/failed-copy', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('test -e /tmp/failed-copy', prompt);
        await command('echo $?', '\r\n1\r\n');
        await command('grep root /etc/passwd', '\r\nroot:');
        await command('ifconfig lo0', 'lo0: flags=9<UP,LOOPBACK>');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged file command overlay leaves the source file, pager, and network commands available.');
    }
    const language = overlays.find(({ label }) => label === 'shell_language_overlay');
    if (language) {
      const offset = (partitionLba + language.lba) * sectorBytes + 128;
      bytes[offset] ^= 1;
      writeFileSync(disk, bytes);
      await withGuest(serial, async (_guest, expect, command) => {
        await expect(prompt);
        await command('read WORD', 'Cannot load CF command');
        await command('echo $?', '\r\n1\r\n');
        await command('test -f /etc/passwd', prompt);
        await command('echo $?', '\r\n0\r\n');
        await command('grep root /etc/passwd', '\r\nroot:');
      });
      bytes[offset] ^= 1;
      console.log('Passed: a damaged shell language overlay left ordinary commands available.');
    }
    const shellStart = (partitionLba + shellLba + 1) * sectorBytes;
    bytes[shellStart] ^= 1;
    writeFileSync(disk, bytes);
    await withGuest(serial, async (_guest, expect, command) => {
      await expect('CF shell unavailable. ttyv0: R reboot, H halt.', false);
      await command('H', 'System halted\r\n', false);
    });
    bytes[shellStart] ^= 1;
    console.log('Passed: damaged CF shell template rejected, built-in recovery console available.');
  }
  bytes[(partitionLba + bootLba + 1) * sectorBytes] ^= 1;
  writeFileSync(disk, bytes);
  const rejected = spawnSync(process.execPath, ['tools/cfspool.mjs', 'check', disk], { encoding: 'utf8' });
  assert.equal(rejected.status, 1);
  assert.match(rejected.stderr, /CF kernel checksum mismatch/);
  const frame = join(scratch, 'video.bin');
  await withGuest(['-monitor', 'stdio', '-serial', 'none'], async (guest) => {
    const deadline = Date.now() + 6000;
    while (guest.exitCode === null && Date.now() < deadline) {
      guest.stdin.write('pmemsave 0xb8000 4000 "' + frame + '"\n');
      await pause(100);
      let video;
      try {
        video = readFileSync(frame);
      } catch (error) {
        if (error.code !== 'ENOENT') throw error;
        continue;
      }
      const cells = video.filter((_, offset) => offset % 2 === 0).toString('latin1');
      if (cells.includes('286BSD CF boot failed')) return;
    }
    throw new Error('The CF loader did not report a corrupted boot image');
  });
  console.log('Passed: the CF boot sector rejects a damaged kernel payload.');
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
