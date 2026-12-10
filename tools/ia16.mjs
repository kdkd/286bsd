import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { shellBinary } from './cf-layout.mjs';

const [mode, shellPath, input, output, ...extra] = process.argv.slice(2);
if (!shellPath || !input || extra.length ||
    !(mode === 'layout' && !output || mode === 'pack' && output)) {
  throw new Error('Usage: node tools/ia16.mjs layout SHELL.BIN DIRECTORY\n' +
    '       node tools/ia16.mjs pack SHELL.BIN PROGRAM.ELF OUTPUT');
}

const { values: shell, imports } = shellBinary(readFileSync(shellPath));
if (!shell.has('shell_cc_overlay_size')) throw new Error('Use a split CF shell binary');

function layoutValue(name) {
  const value = shell.get(name);
  if (!Number.isInteger(value)) throw new Error('Shell layout is missing ' + name);
  return value;
}

const textAddress = layoutValue('worker_text');
const dataAddress = layoutValue('worker_literals');
const textLimit = layoutValue('literal_buffer') - layoutValue('executable');
const dataLimit = layoutValue('executable_end') - layoutValue('literal_buffer');

function writeLayout(directory) {
  const abi = readFileSync(new URL('../src/abi.inc', import.meta.url), 'ascii') + '\n' +
    readFileSync(new URL('../src/cc-layout.inc', import.meta.url), 'ascii');
  const constant = (name) => {
    const value = abi.match(new RegExp('^[ \\t]*%define ' + name + ' +([^\\s]+)', 'm'))?.[1];
    if (!value) throw new Error('Missing kernel ABI constant ' + name);
    return value;
  };
  const workerRoutine = (name) => {
    const offset = imports.get('compiler_lib_' + name) - imports.get('compiler_worker_image');
    if (!Number.isInteger(offset) || offset < 0 || offset >= layoutValue('worker_image_bytes')) {
      throw new Error('Shell layout is missing worker routine ' + name);
    }
    return offset;
  };
  // These targets index the worker library's three-byte jump entries.
  const sharedRoutine = (name) => 3 * (Number(constant('CC_' + name + '_TARGET')) -
    Number(constant('CC_DECIMAL_TARGET')));
  const crt = `bits 16
cpu 286

extern main
section .text.entry progbits alloc exec nowrite align=1
global _start
_start:
    push bp
    mov bp, sp
    sub sp, ${2 * (Number(constant('EXEC_ARG_COUNT')) + 1)}
    mov di, sp
    mov si, ${layoutValue('worker_argv')}
    mov cx, [${layoutValue('worker_argc')}]
    cld
    rep movsw
    xor ax, ax
    stosw
    mov ax, sp
    push ax
    push word [${layoutValue('worker_argc')}]
    call main
    leave
    ret

global exit, _exit
exit:
_exit:
    push bp
    mov bp, sp
    mov bx, [bp+4]
    mov ax, ${constant('SYS_EXIT')}
    int ${constant('SYSCALL')}
    jmp $

section .text.fd progbits alloc exec nowrite align=1

global open
open:
    push bp
    mov bp, sp
    mov dx, [bp+4]
    mov cx, [bp+6]
    mov ax, ${constant('SYS_FD_OPEN')}
    int ${constant('SYSCALL')}
    pop bp
    ret

global close
close:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov ax, ${constant('SYS_FD_CLOSE')}
    int ${constant('SYSCALL')}
    pop bx
    pop bp
    ret

global lseek
lseek:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    lea dx, [bp+6]
    mov cx, [bp+10]
    mov ax, ${constant('SYS_LSEEK32')}
    int ${constant('SYSCALL')}
    test ax, ax
    js .error
    mov ax, [bp+6]
    mov dx, [bp+8]
    jmp .done
.error:
    mov ax, -1
    cwd
.done:
    pop bx
    pop bp
    ret

global read, write
read:
    mov ax, ${constant('SYS_FD_READ')}
    jmp fd_io
write:
    mov ax, ${constant('SYS_FD_WRITE')}
fd_io:
    push bp
    mov bp, sp
    push bx
    push si
    mov si, ax
    mov bx, [bp+4]
    mov dx, [bp+6]
    mov cx, [bp+8]
.retry:
    mov ax, si
    int ${constant('SYSCALL')}
    cmp si, ${constant('SYS_FD_READ')}
    jne .write_result
    cmp ax, -2
    je .yield
    jmp .done
.write_result:
    test cx, cx
    jz .done
    test ax, ax
    jnz .done
.yield:
    mov ax, ${constant('SYS_YIELD')}
    int ${constant('SYSCALL')}
    jmp .retry
.done:
    pop si
    pop bx
    pop bp
    ret

section .text.libc progbits alloc exec nowrite align=1
global puts, putchar, strlen
putchar:
    push bp
    mov bp, sp
    push bx
    mov ax, [bp+4]
    mov bx, ${workerRoutine('putchar')}
    call bx
    pop bx
    pop bp
    ret

puts:
    mov ax, ${workerRoutine('puts')}
    jmp string_call
strlen:
    mov ax, ${workerRoutine('strlen')}
string_call:
    push bp
    mov bp, sp
    push bx
    push si
    mov si, [bp+4]
    mov bx, ax
    call bx
    pop si
    pop bx
    pop bp
    ret

%macro shared 3
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    push word [bp+4]
%if %3 = 2
    push word [bp+6]
%endif
    call ${constant('WORKER_LIBRARY_SELECTOR')}:%2
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret
%endmacro

shared malloc, ${sharedRoutine('MALLOC')}, 1
shared free, ${sharedRoutine('FREE')}, 1
shared calloc, ${sharedRoutine('CALLOC')}, 2
shared realloc, ${sharedRoutine('REALLOC')}, 2
`;
  const linker = `OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)
SECTIONS {
  .text ${textAddress} : { KEEP(*(.text.entry)) *(.text .text.*) }
  .data ${dataAddress} : {
    *(.rodata .rodata.*)
    *(.data .data.*)
    *(.bss .bss.* COMMON)
  }
  /DISCARD/ : { *(.eh_frame .note.* .comment) }
  ASSERT(SIZEOF(.text) <= ${textLimit}, "286BSD code section is too large")
  ASSERT(SIZEOF(.data) <= ${dataLimit}, "286BSD data section is too large")
}
`;
  mkdirSync(directory);
  try {
    writeFileSync(join(directory, 'crt.asm'), crt);
    writeFileSync(join(directory, '286bsd.ld'), linker);
  } catch (error) {
    rmSync(directory, { recursive: true });
    throw error;
  }
}

function packElf(elf) {
  const SHT_PROGBITS = 1, SHT_RELA = 4, SHT_NOBITS = 8, SHT_REL = 9;
  const SHF_WRITE = 1, SHF_ALLOC = 2, SHF_EXECINSTR = 4;
  const elf32 = Buffer.from([0x7f, 0x45, 0x4c, 0x46, 1, 1, 1]);
  if (elf.length < 52 || !elf.subarray(0, 7).equals(elf32) ||
      elf.readUInt16LE(16) !== 2 || elf.readUInt16LE(18) !== 3 ||
      elf.readUInt32LE(24) !== textAddress) {
    throw new Error('Expected a linked IA-16 ELF executable with the 286BSD entry address');
  }
  const table = elf.readUInt32LE(32);
  const count = elf.readUInt16LE(48);
  const entryBytes = 40;
  if (!count || table < 52 || elf.readUInt16LE(46) !== entryBytes ||
      table + count * entryBytes > elf.length) {
    throw new Error('Invalid ELF section table');
  }

  let text;
  let data;
  for (let index = 1; index < count; index++) {
    const section = table + index * entryBytes;
    const type = elf.readUInt32LE(section + 4);
    const flags = elf.readUInt32LE(section + 8);
    const address = elf.readUInt32LE(section + 12);
    const offset = elf.readUInt32LE(section + 16);
    const size = elf.readUInt32LE(section + 20);
    if (!size) continue;
    if (type === SHT_RELA || type === SHT_REL) throw new Error('ELF still contains relocation records');
    if (!(flags & SHF_ALLOC)) continue;
    const initialized = type === SHT_PROGBITS;
    if (initialized && offset + size > elf.length) throw new Error('Truncated ELF section');
    if (!text && address === textAddress && (flags & SHF_EXECINSTR) &&
        !(flags & SHF_WRITE) && initialized &&
        size <= textLimit) {
      text = elf.subarray(offset, offset + size);
    } else if (!data && address === dataAddress && !(flags & SHF_EXECINSTR) &&
        (initialized || type === SHT_NOBITS) && size <= dataLimit) {
      data = initialized ? elf.subarray(offset, offset + size) : Buffer.alloc(size);
    } else {
      throw new Error('Unexpected allocated ELF section at address ' + address);
    }
  }
  if (!text) throw new Error('ELF is missing the 286BSD code section');
  data ??= Buffer.alloc(0);
  const header = Buffer.alloc(8);
  header.writeUInt16LE(0x286c);
  header.writeUInt16LE(text.length, 2);
  header.writeUInt16LE(data.length, 4);
  header.writeUInt16LE(layoutValue('EXEC_TAG'), 6);
  return Buffer.concat([header, text, data]);
}

if (mode === 'layout') {
  writeLayout(input);
} else {
  writeFileSync(output, packElf(readFileSync(input)), { flag: 'wx' });
}
