import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { shellBinary } from './cf-layout.mjs';

const [mode, shellPath, input, output, ...extra] = process.argv.slice(2);
if (!shellPath || !input || extra.length ||
    !(mode === 'layout' && !output || mode === 'pack' && output)) {
  throw new Error('Usage: node tools/ia16.mjs layout SHELL.BIN DIRECTORY\n' +
    '       node tools/ia16.mjs pack SHELL.BIN PROGRAM.ELF OUTPUT');
}

const shell = shellBinary(readFileSync(shellPath)).values;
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
  const abi = readFileSync(new URL('../src/abi.inc', import.meta.url), 'ascii');
  const constant = (name) => {
    const value = abi.match(new RegExp('^%define ' + name + ' +([^\\s]+)', 'm'))?.[1];
    if (!value) throw new Error('Missing kernel ABI constant ' + name);
    return value;
  };
  const crt = `bits 16
cpu 286

extern main
section .text.entry progbits alloc exec nowrite align=1
global _start
_start:
    push word ${layoutValue('worker_argv')}
    push word [${layoutValue('worker_argc')}]
    call main
    add sp, 4
    ret

global write
write:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov dx, [bp+6]
    mov cx, [bp+8]
.retry:
    mov ax, ${constant('SYS_FD_WRITE')}
    int ${constant('SYSCALL')}
    test cx, cx
    jz .done
    test ax, ax
    jnz .done
    mov ax, ${constant('SYS_YIELD')}
    int ${constant('SYSCALL')}
    jmp .retry
.done:
    pop bx
    pop bp
    ret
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
