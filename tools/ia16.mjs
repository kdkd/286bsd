import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { shellBinary } from './cf-layout.mjs';

const [mode, shellPath, input, output, ...extra] = process.argv.slice(2);
const options = mode === 'layout' && output !== undefined ? [output, ...extra] : extra;
const heapBss = mode === 'layout' && options.includes('--heap-bss');
const largeText = mode === 'layout' && options.includes('--large-text');
const splitText = options.includes('--split-text');
const stackOption = options.find(option => /^--stack=\d+$/.test(option));
const stackBytes = stackOption ? Number(stackOption.slice(8)) : 0;
if (!shellPath || !input || !(mode === 'layout' && !(splitText && (largeText || heapBss)) &&
    options.length === Number(heapBss) + Number(largeText) + Number(splitText) + Number(Boolean(stackOption)) ||
    mode === 'pack' && output && options.length === Number(splitText))) {
  throw new Error('Usage: node tools/ia16.mjs layout SHELL.BIN DIRECTORY [--heap-bss] [--large-text] [--stack=BYTES]\n' +
    '       node tools/ia16.mjs layout SHELL.BIN DIRECTORY --split-text [--stack=BYTES]\n' +
    '       node tools/ia16.mjs pack SHELL.BIN PROGRAM.ELF OUTPUT [--split-text]');
}
if (mode === 'layout' && stackOption && (stackBytes < 1024 || stackBytes > 32766 || stackBytes % 2)) {
  throw new Error('The stack size must be an even number of bytes from 1024 through 32766');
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
const textLimit = shell.get('native_exec_text_bytes') ??
  layoutValue('literal_buffer') - layoutValue('executable');
const largeOrigin = shell.get('native_exec_heap_origin');
const largeImageLimit = shell.get('native_exec_heap_image_bytes');
const splitImageLimit = shell.get('native_exec_split_image_bytes');
const largeTag = shell.get('native_exec_heap_tag');
const supportsLargeText = Number.isInteger(largeOrigin) &&
  Number.isInteger(largeImageLimit) && Number.isInteger(largeTag);
if (largeText && !supportsLargeText) throw new Error('The shell layout has no extended text area');
if (splitText && !(supportsLargeText && Number.isInteger(splitImageLimit))) {
  throw new Error('The shell layout has no separate instruction and data segments');
}
const splitDataFlag = 0x8000;
const splitCodeLimit = 0xffff - largeOrigin;
const splitDataLimit = splitDataFlag - 1;
const dataLimit = layoutValue('executable_end') - layoutValue('literal_buffer');
const workerBytes = shell.get('native_worker_bytes') ?? 0;
const heapEnd = shell.get('native_worker_heap_bytes') ?? 0;
const align = (address, boundary) => Math.ceil(address / boundary) * boundary;
const lowBssAddress = align(textAddress + 3, 16);  // Skip the extended entry jump.
const lowBssLimit = textAddress + textLimit - lowBssAddress;
if (heapBss && heapEnd <= align(workerBytes + 2, 16)) {
  throw new Error('The shell layout has no extended BSS area');
}

function writeLayout(directory) {
  const abi = readFileSync(new URL('../src/abi.inc', import.meta.url), 'ascii') + '\n' +
    readFileSync(new URL('../src/cc-layout.inc', import.meta.url), 'ascii');
  const constant = (name) => {
    const value = abi.match(new RegExp('^[ \\t]*%(?:define|assign) ' + name +
      ' +("[^"\\r\\n]*"|[^\\s]+)', 'm'))?.[1];
    if (!value) throw new Error('Missing kernel ABI constant ' + name);
    return value;
  };
  const workerRoutine = (name) => {
    const address = imports.get('compiler_lib_' + name);
    const offset = address - imports.get('compiler_worker_image');
    if (offset >= 0 && offset < layoutValue('worker_image_bytes')) return offset;
    const extended = address - imports.get('compiler_worker_extensions');
    if (extended >= 0 && extended < layoutValue('worker_extensions_bytes')) {
      return Number(constant('WORKER_EXT')) + extended;
    }
    throw new Error('Shell layout is missing worker routine ' + name);
  };
  // These targets index the worker library's three-byte jump entries.
  const sharedRoutine = (name) => 3 * (Number(constant('CC_' + name + '_TARGET')) -
    Number(constant('CC_DECIMAL_TARGET')));
  const optionLayout = ['INDEX', 'ERROR', 'OPTION', 'ARGUMENT', 'RESET', 'SCAN', 'BYTES'].map((name) =>
    '%define OPT_' + name + ' ' + constant('OPT_' + name)).join('\n');
  const socketAbi = ['SOCKET', 'BIND', 'SENDTO', 'RECVFROM', 'CONNECT', 'ACCEPT', 'POLL',
    'TICKS', 'YIELD'].map((name) => '%define SYS_' + name + ' ' + constant('SYS_' + name)).join('\n');
  const streamFlags = layoutValue('worker_environment') + Number(constant('WORKER_ENV_BYTES'));
  // Reserve an allocator block for the linked BSS before calling main.
  const reserveBss = heapBss ? `
    extern __bss_bytes, __bss_block
    mov ax, __bss_bytes
    test ax, ax
    jz .arguments
    push byte 1
    push ax
    call ${constant('WORKER_LIBRARY_SELECTOR')}:${sharedRoutine('CALLOC')}
    cmp ax, __bss_block
    je .arguments
    mov ax, 71
    ret
.arguments:` : '';
  const reserveStack = stackBytes ? `
    push word ${stackBytes}
    call ${constant('WORKER_LIBRARY_SELECTOR')}:${sharedRoutine('MALLOC')}
    test ax, ax
    jnz .move_stack
    mov ax, 71
    ret
.move_stack:
    mov dx, sp
    add ax, ${stackBytes}
    mov sp, ax
    push dx` : '';
  const restoreStack = stackBytes ? `
    pop dx
    mov sp, dx` : '';
  // A split program can use the low text reservation in its data segment.
  const clearLowBss = splitText ? `
    extern __low_bss_size
    mov cx, __low_bss_size
    mov di, ${lowBssAddress}
    xor ax, ax
    cld
    rep stosb` : '';
  const crt = `bits 16
cpu 286

extern main, __ia16_finish, exit
section .text.entry progbits alloc exec nowrite align=1
global _start
global __ia16_finish_default
_start:${clearLowBss}${reserveBss}${reserveStack}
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
    push ax
    call __ia16_finish
    pop ax
    leave${restoreStack}
__ia16_finish_default:
    ret

section .text.exit progbits alloc exec nowrite align=1
global _exit
_exit:
    push bp
    mov bp, sp
    mov bx, [bp+4]
    mov ax, ${constant('SYS_EXIT')}
    int ${constant('SYSCALL')}
    jmp $

section .text.open progbits alloc exec nowrite align=1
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

section .text.close progbits alloc exec nowrite align=1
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

section .text.lseek progbits alloc exec nowrite align=1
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

section .text.fd_io progbits alloc exec nowrite align=1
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

%macro trap 2-6
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
%if %0 >= 3
    push bp
    mov bp, sp
    push bx
    mov %3, [bp+4]
%if %0 >= 4
    mov %4, [bp+6]
%endif
%if %0 >= 5
    mov %5, [bp+8]
%endif
%if %0 = 6
    push si
    mov %6, [bp+10]
%endif
%endif
    mov ax, %2
    int ${constant('SYSCALL')}
%if %0 = 6
    pop si
%endif
%if %0 >= 3
    pop bx
    pop bp
%endif
    ret
%endmacro

trap lseek32, ${constant('SYS_LSEEK32')}, bx, dx, cx
trap dup, ${constant('SYS_DUP')}, bx
trap dup2, ${constant('SYS_DUP2')}, bx, dx
trap getdirentries, ${constant('SYS_GETDIRENTRIES')}, bx, dx, cx, si
trap getdirfsid, ${constant('SYS_DIRFSID')}, dx
trap getenv, ${constant('SYS_GETENV')}, dx
trap listen, ${constant('SYS_LISTEN')}, bx, dx
trap shutdown, ${constant('SYS_SHUTDOWN')}, bx, dx
trap fork, ${constant('SYS_FORK')}
trap kill, ${constant('SYS_JOBCTL')}, bx, dx
trap waitpid, ${constant('SYS_WAITPID')}, bx, dx, cx
trap pipe, ${constant('SYS_PIPE')}, dx
trap sleep, ${constant('SYS_SLEEP_BLOCK')}, bx
trap sbrk, ${constant('SYS_SBRK')}, bx
trap isatty, ${constant('SYS_ISATTY')}, bx
trap __ia16_tty_index, ${constant('SYS_TTY')}
trap ioctl, ${constant('SYS_IOCTL')}, bx, cx, dx

section .text.logwrite progbits alloc exec nowrite align=1
global logwrite
logwrite:
    push bp
    mov bp, sp
    push bx
    mov dx, [bp+4]
    xor bx, bx
    mov ax, ${constant('SYS_LOGGER')}
    int ${constant('SYSCALL')}
    pop bx
    pop bp
    ret

section .text.rename progbits alloc exec nowrite align=1
global rename
rename:
    push bp
    mov bp, sp
    push si
    mov dx, [bp+4]
    mov si, [bp+6]
    mov ax, ${constant('SYS_RENAME')}
    int ${constant('SYSCALL')}
    pop si
    pop bp
    ret

section .text.chmod progbits alloc exec nowrite align=1
global chmod
chmod:
    push bp
    mov bp, sp
    push bx
    mov dx, [bp+4]
    mov bx, [bp+6]
    mov cx, ${constant('SPOOL_EXEC_MODE')}
    mov ax, ${constant('SYS_SPOOL_DIRECTORY')}
    int ${constant('SYSCALL')}
    pop bx
    pop bp
    ret

%include "ia16-dirent.inc"
%include "ia16-time.inc"
%include "ia16-string.inc"
%include "ia16-strto.inc"
%define IA16_ARGV ${layoutValue('worker_argv')}
%include "ia16-errors.inc"
%define IA16_STREAM_DESCRIPTORS ${constant('VFS_FDS')}+3
%define IA16_STREAM_FLAGS ${streamFlags}
%define IA16_STREAM_PUSHED ${constant('STDIO_PUSHED')}
%define IA16_STREAM_STAT_BYTES ${constant('STAT_BYTES')}
%define IA16_STREAM_SEEK_CUR ${constant('SEEK_CUR')}
%include "ia16-stream.inc"
%define IA16_TEMP_MONOTONIC ${constant('SYS_MONOTONIC')}
%define IA16_TEMP_SYSCALL ${constant('SYSCALL')}
%define IA16_TEMP_OPEN (${constant('O_RDWR')} | ${constant('O_CREAT')} | ${constant('O_EXCL')})
%define IA16_TEMP_PATH_MAX ${constant('FILE_NAME')}
%define IA16_TEMP_TYPE_MASK ${constant('ST_TYPE_MASK')}
%define IA16_TEMP_TYPE_DIR ${constant('ST_TYPE_DIR')}
%include "ia16-temp.inc"

section .text.clock_gettime progbits alloc exec nowrite align=1
global clock_gettime
clock_gettime:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+6]
    test bx, bx
    jz .clock_error
    cmp word [bp+4], 0          ; CLOCK_REALTIME
    je .realtime
    cmp word [bp+4], 4          ; CLOCK_MONOTONIC
    jne .clock_error
    mov ax, ${constant('SYS_MONOTONIC')}
    int ${constant('SYSCALL')}
    mov [bx], ax
    mov [bx+2], dx
    mov ax, cx                  ; Convert hundredths to nanoseconds.
    mov dx, 10000000 & 0xffff
    mul dx
    imul cx, cx, 10000000 >> 16
    add dx, cx
    mov [bx+4], ax
    mov [bx+6], dx
    xor ax, ax
    jmp .clock_return
.realtime:
    ; The RTC's struct timeval has the same layout and zero subseconds.
    push byte 0
    push bx
    call gettimeofday
    add sp, 4
    jmp .clock_return
.clock_error:
    mov ax, -1
.clock_return:
    pop bx
    pop bp
    ret

%macro sys 1
    mov ax, %1
    int ${constant('SYSCALL')}
%endmacro

%define SYS_HOSTNAME ${constant('SYS_HOSTNAME')}
%define HOSTNAME_BYTES ${constant('HOSTNAME_BYTES')}
%define BSD_SYSNAME ${constant('BSD_SYSNAME')}
%define BSD_RELEASE ${constant('BSD_RELEASE')}
%define BSD_VERSION_SUFFIX ${constant('BSD_VERSION_SUFFIX')}
%define BSD_MACHINE ${constant('BSD_MACHINE')}
%define BSD_DEFAULT_HOSTNAME ${constant('BSD_DEFAULT_HOSTNAME')}
%include "ia16-utsname.inc"

section .text.ia16_meminfo progbits alloc exec nowrite align=1
global __bsd286_meminfo
__bsd286_meminfo:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    sys ${constant('SYS_MEMINFO')}
    pop bx
    pop bp
    ret

%macro identity 2
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bx
    mov bx, %2
    sys ${constant('SYS_GETID')}
    pop bx
    ret
%endmacro

identity getpid, 0
identity getppid, 1
identity getuid, 2
identity getgid, 3
global geteuid, getegid
geteuid equ getuid
getegid equ getgid

section .text.ia16_load_sample progbits alloc exec nowrite align=1
global __ia16_load_sample
__ia16_load_sample:
    push bp
    mov bp, sp
    push bx
    mov bx, ${constant('W_SUMMARY')}
    mov dx, [bp+4]
    sys ${constant('SYS_W')}
    pop bx
    pop bp
    ret

; The kernel accepts a forward argument vector. Cdecl's variadic argument
; words already form this vector for execl, including its null terminator.
%macro path_call 3
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bp
    mov bp, sp
    push si
    mov si, [bp+4]
    %3 dx, [bp+6]
    sys %2
    pop si
    pop bp
    ret
%endmacro

path_call execl, ${constant('SYS_EXECV')}, lea
path_call execv, ${constant('SYS_EXECV')}, mov
path_call execvp, ${constant('SYS_EXECVP')}, mov
path_call resolve, ${constant('SYS_RESOLVE')}, mov

section .text.ia16_execve progbits alloc exec nowrite align=1
global __ia16_execve
__ia16_execve:
    push bp
    mov bp, sp
    push si
    push di
    mov si, [bp+4]
    mov dx, [bp+6]
    mov di, [bp+8]
    sys ${constant('SYS_EXECVE')}
    pop di
    pop si
    pop bp
    ret

${socketAbi}
%include "worker-socket.inc"

%macro socket_call 3
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bp
    mov bp, sp
    push bx
    %assign arg 4
    %rep %3
        push word [bp+arg]
        %assign arg arg+2
    %endrep
%if %2 = SYS_POLL
    worker_poll_call
%else
    worker_socket_call %2
%endif
    lea sp, [bp-2]
    pop bx
    pop bp
    ret
%endmacro

socket_call socket, SYS_SOCKET, 3
socket_call bind, SYS_BIND, 3
socket_call connect, SYS_CONNECT, 3
socket_call accept, SYS_ACCEPT, 3
socket_call sendto, SYS_SENDTO, 6
socket_call recvfrom, SYS_RECVFROM, 6
socket_call poll, SYS_POLL, 3

section .text.putchar progbits alloc exec nowrite align=1
global putchar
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

section .text.string progbits alloc exec nowrite align=1
global puts, strlen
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

section .text.atoi progbits alloc exec nowrite align=1
global atoi
atoi:
    mov ax, ${workerRoutine('atoi')}
    jmp string_call

section .text.strcmp progbits alloc exec nowrite align=1
global strcmp
strcmp:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    mov si, [bp+4]
    mov di, [bp+6]
    mov bx, ${workerRoutine('strcmp')}
    call bx
    pop di
    pop si
    pop bx
    pop bp
    ret

; Native stack calls take arguments in source order and pop them on return.
%macro stack_call 3-5 near, 0
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    %assign arg 4
    %rep %3
        push word [bp+arg]
        %assign arg arg+2
    %endrep
%ifidni %4, far
    call ${constant('WORKER_LIBRARY_SELECTOR')}:%2
%else
    mov ax, %2
    call ax
%endif
%if %5
    test ax, ax
    jns %%restore
    mov word [errno], %5
%%restore:
%endif
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret
%endmacro

%macro shared 3
    stack_call %1, %2, %3, far
%endmacro

stack_call sync, ${workerRoutine('sync')}, 0
stack_call chdir, ${workerRoutine('chdir')}, 1
stack_call stat, ${workerRoutine('stat')}, 2, near, 2 ; ENOENT
stack_call fstat, ${workerRoutine('fstat')}, 2, near, 9 ; EBADF
stack_call mkdir, ${workerRoutine('mkdir')}, 2
stack_call unlink, ${workerRoutine('unlink')}, 1
stack_call rmdir, ${workerRoutine('rmdir')}, 1
stack_call gettimeofday, ${workerRoutine('gettimeofday')}, 2
stack_call strncmp, ${workerRoutine('strncmp')}, 3

section .text.getcwd progbits alloc exec nowrite align=1
global getcwd
getcwd:
    push bp
    mov bp, sp
    push si
    mov si, [bp+4]
    mov cx, [bp+6]
    test si, si
    jnz .provided
    push byte ${constant('FILE_NAME')}
    call malloc
    pop cx
    mov si, ax
    test si, si
    jz .no_memory
    jmp .read
.provided:
    jcxz .invalid
.read:
    mov dx, si
    sys ${constant('SYS_GETCWD')}
    test ax, ax
    jnz .done
    cmp word [bp+4], 0
    jne .range
    push si
    call free
    pop dx
.range:
    mov dx, 34                  ; ERANGE
    jmp .error
.invalid:
    mov dx, 22                  ; EINVAL
    jmp .error
.no_memory:
    mov dx, 12                  ; ENOMEM
.error:
    mov [errno], dx
    xor ax, ax
.done:
    pop si
    pop bp
    ret

section .text.ftruncate progbits alloc exec nowrite align=1
global ftruncate
ftruncate:
    push bp
    mov bp, sp
    push bx
    mov ax, [bp+8]
    test ax, ax
    js .negative
    jnz .large
    mov bx, [bp+4]
    mov dx, [bp+6]
    xor cx, cx
    mov ax, ${constant('SYS_FTRUNCATE32')}
    int ${constant('SYSCALL')}
    jmp .return
.negative:
    mov ax, 22                  ; EINVAL
    jmp .error
.large:
    mov ax, 27                  ; EFBIG
.error:
    mov [errno], ax
    mov ax, -1
.return:
    pop bx
    pop bp
    ret

section .text.truncate progbits alloc exec nowrite align=1
global truncate
truncate:
    push bp
    mov bp, sp
    push bx
    push word ${constant('O_WRONLY')}
    push word [bp+4]
    call open
    add sp, 4
    test ax, ax
    js .return
    mov bx, ax
    push word [bp+8]
    push word [bp+6]
    push bx
    call ftruncate
    add sp, 6
    push ax
    push word [errno]
    push bx
    call close
    add sp, 2
    pop dx
    pop cx
    test cx, cx
    jns .return
    mov [errno], dx
    mov ax, cx
.return:
    pop bx
    pop bp
    ret

shared malloc, ${sharedRoutine('MALLOC')}, 1
shared free, ${sharedRoutine('FREE')}, 1
shared calloc, ${sharedRoutine('CALLOC')}, 2
shared realloc, ${sharedRoutine('REALLOC')}, 2
shared strdup, ${constant('WORKER_STRDUP_ENTRY')}, 1
shared strndup, ${constant('WORKER_STRNDUP_ENTRY')}, 2

shared fopen, ${sharedRoutine('FOPEN')}, 2
shared fdopen, ${constant('WORKER_FDOPEN_ENTRY')}, 2
shared __stdio_fclose, ${sharedRoutine('FCLOSE')}, 1
global fclose:weak
fclose equ __stdio_fclose
shared fgetc, ${sharedRoutine('FGETC')}, 1
shared fputc, ${sharedRoutine('FPUTC')}, 2
shared fputs, ${sharedRoutine('FPUTS')}, 2
shared fgets, ${sharedRoutine('FGETS')}, 3
shared fread, ${sharedRoutine('FREAD')}, 4
shared fwrite, ${sharedRoutine('FWRITE')}, 4
shared fseek, ${constant('WORKER_FSEEK32_ENTRY')}, 4
shared ftell, ${constant('WORKER_FTELL32_ENTRY')}, 1
global fseeko, ftello
fseeko equ fseek
ftello equ ftell
shared rewind, ${sharedRoutine('REWIND')}, 1
shared feof, ${sharedRoutine('FEOF')}, 1
shared ferror, ${sharedRoutine('FERROR')}, 1
shared clearerr, ${sharedRoutine('CLEARERR')}, 1
shared ungetc, ${sharedRoutine('UNGETC')}, 2

global getc, putc
getc equ fgetc
putc equ fputc

section .text.getchar progbits alloc exec nowrite align=1
global getchar
getchar:
    push word [stdin]
    call fgetc
    add sp, 2
    ret

section .text.format progbits alloc exec nowrite align=1
%define FORMAT_LONG 1
%define FORMAT_QUAD 1
%define FMT_LEFT ${constant('FMT_LEFT')}
%define FMT_WIDTH_ARG ${constant('FMT_WIDTH_ARG')}
%define FMT_PREC_ARG ${constant('FMT_PREC_ARG')}
%define FMT_LONG ${constant('FMT_LONG')}

%macro format_entry 3-4
global %1
%1:
    mov ax, %2
    mov cx, %3
%if %0 = 4
    mov dl, 1
%else
    xor dl, dl
%endif
    jmp format_call
%endmacro

format_entry printf, ${sharedRoutine('PRINTF')}, 1
format_entry fprintf, ${sharedRoutine('FPRINTF')}, 2
format_entry snprintf, ${sharedRoutine('SNPRINTF')}, 3
format_entry vprintf, ${sharedRoutine('PRINTF')}, 1, va_list
format_entry vfprintf, ${sharedRoutine('FPRINTF')}, 2, va_list
format_entry vsnprintf, ${sharedRoutine('SNPRINTF')}, 3, va_list

%macro format_arg 0
    cmp bx, 16
    jae format_call.invalid
    push word [di]
    add di, 2
    add bx, 2
%endmacro

format_call:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    push ds
    pop es
    push word ${constant('WORKER_LIBRARY_SELECTOR')}
    push ax
    lea di, [bp+4]
.fixed:
    push word [di]
    add di, 2
    loop .fixed
    mov si, [di-2]
    test dl, dl
    jz .direct
    mov di, [di]
.direct:
    xor bx, bx
.scan:
    lodsb
    test al, al
    jz .render
    cmp al, '%'
    jne .scan
    cmp byte [si], '%'
    jne .conversion
    inc si
    jmp .scan
.conversion:
    push bx
    call format_spec
    pop bx
    jc .invalid
    test ah, FMT_WIDTH_ARG
    jz .precision
    format_arg
.precision:
    test ah, FMT_PREC_ARG
    jz .value
    format_arg
.value:
    format_arg
    test ah, FMT_LONG
    jz .scan
    format_arg
    test al, 0x80
    jz .scan
    format_arg
    format_arg
    jmp .scan
.render:
    call far [bp-12]
    jmp .restore
.invalid:
    mov ax, -1
.restore:
    lea sp, [bp-8]
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret

; The format parser's conversion table is in the instruction segment.
${splitText ? '%define FORMAT_SHARED 1\n' : ''}%include "format-spec.inc"

section .text.getopt progbits alloc exec nowrite align=1
global getopt
getopt:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    mov bx, getopt_state
    push word [bp+4]
    push word [bp+6]
    push word [bp+8]
    call cc_getopt_code
    pop di
    pop si
    pop bx
    pop bp
    ret

${optionLayout}
%define SYS_FD_WRITE ${constant('SYS_FD_WRITE')}
%include "worker-getopt.inc"
%unmacro sys 1

%include "worker-memory.inc"
%macro memory_function 4-5
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    push ds
    pop es
    mov %3, [bp+4]
    mov %4, [bp+6]
%if %0 = 5
    mov %5, [bp+8]
%endif
    %2
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret
%endmacro

memory_function strchr, worker_strchr, si, dx
memory_function strrchr, worker_strrchr, si, dx
memory_function strstr, worker_strstr, bx, dx
memory_function strcpy, worker_strcpy, di, si
memory_function strcat, worker_strcat, di, si
memory_function strncpy, worker_strncpy, di, si, cx
memory_function strncat, worker_strncat, di, si, bx
memory_function memcpy, worker_memcpy, di, si, cx
memory_function memmove, worker_memmove, di, si, cx
memory_function memset, worker_memset, di, ax, cx
memory_function memchr, worker_memchr, di, ax, cx
memory_function memcmp, worker_memcmp, si, di, cx

section .data.getopt progbits alloc noexec write align=1
global optind, opterr, optopt, optarg, optreset, __getopt_scan
getopt_state:
optind dw 1
opterr dw 1
optopt dw 0
optarg dw 0
optreset dw 0
__getopt_scan:
    dw 0                        ; Offset within an option group
%if ($-getopt_state) != OPT_BYTES || optind-getopt_state != OPT_INDEX || opterr-getopt_state != OPT_ERROR || optopt-getopt_state != OPT_OPTION || optarg-getopt_state != OPT_ARGUMENT || optreset-getopt_state != OPT_RESET
    %error Incorrect getopt state layout
%endif

section .data.stdio progbits alloc noexec write align=1
global stdin, stdout, stderr
stdin dw 1
stdout dw 2
stderr dw 3
`;
  const textSections = ['KEEP(*(.text.entry))', '*(.text .text.*)'];
  const dataSections = ['*(.data .data.*)'];
  const rodata = '*(.rodata .rodata.*)';
  if (largeText) textSections.push(rodata);
  else dataSections.unshift(rodata);
  if (!heapBss && !splitText) dataSections.push('*(.bss .bss.* COMMON)');
  const bssBlock = largeText ? 'ALIGN(ADDR(.text) + SIZEOF(.text), 2) + 2' : workerBytes + 2;
  const heapSection = heapBss ? `
  __bss_block = ${bssBlock};
  .bss ALIGN(__bss_block, 16) (NOLOAD) : {
    *(.bss .bss.* COMMON)
  }
  __bss_bytes = SIZEOF(.bss) ? ADDR(.bss) + SIZEOF(.bss) - __bss_block : 0;
  ASSERT(ADDR(.bss) + SIZEOF(.bss) <= ${heapEnd}, "286BSD extended BSS is too large")` : '';
  const codeAddress = largeText || splitText ? largeOrigin : textAddress;
  const codeLimit = splitText ? splitCodeLimit : largeText ? largeImageLimit - 8 : textLimit;
  const lowBssSection = largeText || splitText ? `
  .bss.low ${lowBssAddress} (NOLOAD) : { *(.bss.low .bss.low.*) }
  __low_bss_size = SIZEOF(.bss.low);
  ASSERT(SIZEOF(.bss.low) <= ${lowBssLimit}, "286BSD low BSS is too large")` : '';
  const fileLimit = splitText ? splitImageLimit : largeImageLimit;
  const imageLimit = largeText || splitText ? `
  ASSERT(SIZEOF(.text) + SIZEOF(.data) + 8 <= ${fileLimit}, "286BSD executable is too large")` : '';
  const dataPlacement = splitText
    ? `${largeOrigin} : AT(LOADADDR(.text) + SIZEOF(.text))` : `${dataAddress} :`;
  const dataLimitCheck = splitText ? `
  .bss ALIGN(ADDR(.data) + SIZEOF(.data), 16) (NOLOAD) :
    AT(LOADADDR(.data) + ALIGN(SIZEOF(.data), 16)) {
    *(.bss .bss.* COMMON)
  }
  ASSERT(SIZEOF(.data) <= ${splitDataLimit} && (!SIZEOF(.bss) ||
    ADDR(.bss) + SIZEOF(.bss) - ${largeOrigin} <= ${splitDataLimit}), "286BSD split data and BSS are too large")`
    : `\n  ASSERT(SIZEOF(.data) <= ${dataLimit}, "286BSD data section is too large")`;
  const linker = `OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)
PROVIDE(__ia16_finish = __ia16_finish_default);
PROVIDE(exit = _exit);
SECTIONS {
  .text ${codeAddress} : { ${textSections.join(' ')} }${lowBssSection}
  .data ${dataPlacement} {
    ${dataSections.join('\n    ')}
  }${heapSection}${dataLimitCheck}
  /DISCARD/ : { *(.eh_frame .note.* .comment) }
  ASSERT(SIZEOF(.text) <= ${codeLimit}, "286BSD code section is too large")${imageLimit}
}
`;
  mkdirSync(directory);
  try {
    writeFileSync(join(directory, 'crt.asm'), crt);
    writeFileSync(join(directory, '286bsd.ld'), linker);
    writeFileSync(join(directory, 'setjmp.asm'), readFileSync(new URL('./ia16-setjmp.asm', import.meta.url)));
    writeFileSync(join(directory, 'format-spec.inc'), readFileSync(new URL('../src/format-spec.inc', import.meta.url)));
    writeFileSync(join(directory, 'worker-getopt.inc'), readFileSync(new URL('../src/worker-getopt.inc', import.meta.url)));
    writeFileSync(join(directory, 'worker-memory.inc'), readFileSync(new URL('../src/worker-memory.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-dirent.inc'), readFileSync(new URL('./ia16-dirent.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-int.h'), readFileSync(new URL('./ia16-int.h', import.meta.url)));
    writeFileSync(join(directory, 'ia16-time.inc'), readFileSync(new URL('./ia16-time.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-string.inc'), readFileSync(new URL('./ia16-string.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-strto.inc'), readFileSync(new URL('./ia16-strto.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-errors.inc'), readFileSync(new URL('./ia16-errors.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-stream.inc'), readFileSync(new URL('./ia16-stream.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-temp.inc'), readFileSync(new URL('./ia16-temp.inc', import.meta.url)));
    writeFileSync(join(directory, 'ia16-utsname.inc'), readFileSync(new URL('./ia16-utsname.inc', import.meta.url)));
    writeFileSync(join(directory, 'worker-socket.inc'), readFileSync(new URL('../src/worker-socket.inc', import.meta.url)));
    mkdirSync(join(directory, 'include'));
    for (const header of ['assert.h', 'err.h', 'fnmatch.h', 'fts.h', 'getopt.h', 'glob.h', 'grp.h', 'langinfo.h', 'limits.h',
      'locale.h', 'pwd.h', 'setjmp.h', 'syslog.h', 'termcap.h']) {
      writeFileSync(join(directory, 'include', header), readFileSync(new URL('./ia16-' + header, import.meta.url)));
    }
    const netdbHeader = readFileSync(new URL('../rootfs/usr/include/netdb.h', import.meta.url), 'ascii');
    const hostentHeader = readFileSync(new URL('./ia16-hostent.h', import.meta.url), 'ascii');
    writeFileSync(join(directory, 'include', 'netdb.h'), netdbHeader + '\n' + hostentHeader);
    const unistdHeader = readFileSync(new URL('../rootfs/usr/include/unistd.h', import.meta.url), 'ascii');
    const pathconfHeader = `
#define _PC_LINK_MAX 1
#define _PC_NAME_MAX 4
#define _PC_PATH_MAX 5
#define _PC_PIPE_BUF 6
long pathconf(const char *, int);
long fpathconf(int, int);
`;
    writeFileSync(join(directory, 'include', 'unistd.h'),
      unistdHeader.replace('int getdtablesize(void);\n', 'int getdtablesize(void);\n' + pathconfHeader));
    const sysHeaders = join(directory, 'include', 'sys');
    mkdirSync(sysHeaders);
    writeFileSync(join(sysHeaders, 'syslimits.h'), `#ifndef _SYS_SYSLIMITS_H_
#define _SYS_SYSLIMITS_H_
#define _POSIX_NAME_MAX 14
#define _POSIX_PATH_MAX 256
#define NAME_MAX ${constant('SPOOL_PARENT_SLOT') - 1}
#define PATH_MAX ${constant('FILE_NAME')}
#endif
`);
    for (const header of ['endian.h', 'param.h', 'resource.h', 'sysctl.h', 'uio.h']) {
      writeFileSync(join(sysHeaders, header), readFileSync(new URL('./ia16-' + header, import.meta.url)));
    }
    for (const source of ['accounts.c', 'assert.c', 'atexit.c', 'ctype.c', 'fnmatch.c', 'fts.c', 'getopt.c', 'glob.c', 'inet.c',
      'locale.c', 'netdb.c', 'random.c', 'scandir.c', 'select.c', 'sleep.c', 'sort.c', 'sscanf.c',
      'strftime.c', 'strmode.c', 'strtoll.c', 'termcap.c', 'ttyname.c', 'uio.c']) {
      writeFileSync(join(directory, source), readFileSync(new URL('./ia16-' + source, import.meta.url)));
    }
    const sysctl = readFileSync(new URL('./ia16-sysctl.c', import.meta.url), 'ascii');
    writeFileSync(join(directory, 'sysctl.c'),
      `#define NATIVE_LOAD_SHIFT ${constant('LOAD_SHIFT')}\n` +
      `#define NATIVE_SUMMARY_BYTES ${constant('W_SUMMARY_BYTES')}\n` + sysctl);
    const path = readFileSync(new URL('./ia16-path.c', import.meta.url), 'ascii');
    const realpath = readFileSync(new URL('../ports/extra/realpath.c', import.meta.url), 'ascii');
    writeFileSync(join(directory, 'path.c'), path + '\n' + realpath);
    const getline = readFileSync(new URL('./ia16-getline.c', import.meta.url), 'ascii');
    const syslog = readFileSync(new URL('./ia16-syslog.c', import.meta.url), 'ascii');
    writeFileSync(join(directory, 'syslog.c'),
      `#define LOG_MESSAGE_BYTES ${constant('LOG_MESSAGE_BYTES')}\n` + syslog);
    writeFileSync(join(directory, 'getline.c'),
      `#define NATIVE_STDIO_FLAGS ${streamFlags}\n#define NATIVE_STDIO_ERROR ${constant('STDIO_ERROR')}\n` + getline);
    for (const source of ['fgetln.c', 'process.c']) {
      const code = readFileSync(new URL('./ia16-' + source, import.meta.url), 'ascii');
      writeFileSync(join(directory, source),
        `#define NATIVE_FD_COUNT (${constant('VFS_FDS')} + 3)\n` + code);
    }
    const environment = readFileSync(new URL('./ia16-environment.c', import.meta.url), 'ascii');
    writeFileSync(join(directory, 'environment.c'),
      `#define NATIVE_ENVIRONMENT ${layoutValue('worker_environment')}\n` +
      `#define NATIVE_ENV_BYTES ${constant('WORKER_ENV_BYTES')}\n` +
      `#define NATIVE_ENV_LENGTH_HIGH ${constant('SHELL_VAR_LENGTH_HIGH')}\n` +
      `#define NATIVE_ENV_EXPORT_FLAG ${constant('SHELL_VAR_EXPORT_FLAG')}\n` +
      `#define NATIVE_ARG_COUNT ${constant('EXEC_ARG_COUNT')}\n` +
      `#define NATIVE_ARG_BYTES ${constant('EXEC_ARG_BYTES')}\n` + environment);
    const sysconf = readFileSync(new URL('./ia16-sysconf.c', import.meta.url), 'ascii');
    writeFileSync(join(directory, 'sysconf.c'),
      `#define NATIVE_ARG_BYTES ${constant('EXEC_ARG_BYTES')}\n` +
      `#define NATIVE_FD_COUNT (${constant('VFS_FDS')} + 3)\n` +
      `#define NATIVE_PIPE_BYTES (${constant('FILE_CAPACITY')} + 1)\n` + sysconf);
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
      elf.readUInt16LE(16) !== 2 || elf.readUInt16LE(18) !== 3) {
    throw new Error('Expected a linked IA-16 ELF executable with the 286BSD entry address');
  }
  const entry = elf.readUInt32LE(24);
  const large = supportsLargeText && entry === largeOrigin;
  if (entry !== (large || splitText ? largeOrigin : textAddress)) {
    throw new Error('Invalid 286BSD entry address');
  }
  const codeLimit = splitText ? splitCodeLimit : large ? largeImageLimit - 8 : textLimit;
  const programDataAddress = splitText ? largeOrigin : dataAddress;
  const programDataLimit = splitText ? splitDataLimit : dataLimit;
  const table = elf.readUInt32LE(32);
  const count = elf.readUInt16LE(48);
  const entryBytes = 40;
  if (!count || table < 52 || elf.readUInt16LE(46) !== entryBytes ||
      table + count * entryBytes > elf.length) {
    throw new Error('Invalid ELF section table');
  }

  let text;
  let data;
  let bss;
  let lowBss = false;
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
    if (!text && address === entry && (flags & SHF_EXECINSTR) &&
        !(flags & SHF_WRITE) && initialized &&
        size <= codeLimit) {
      text = elf.subarray(offset, offset + size);
    } else if (!data && address === programDataAddress && !(flags & SHF_EXECINSTR) &&
        (initialized || !splitText && type === SHT_NOBITS) && size <= programDataLimit) {
      data = initialized ? elf.subarray(offset, offset + size) : Buffer.alloc(size);
    } else if (large && !lowBss && address === lowBssAddress && size <= lowBssLimit &&
        flags === (SHF_WRITE | SHF_ALLOC) && type === SHT_NOBITS) {
      lowBss = true;
    } else if (!bss && flags === (SHF_WRITE | SHF_ALLOC) && type === SHT_NOBITS) {
      bss = { address, size };
    } else {
      throw new Error('Unexpected allocated ELF section at address ' + address);
    }
  }
  if (!text) throw new Error('ELF is missing the 286BSD code section');
  data ??= Buffer.alloc(0);
  const initialBreak = large ? align(largeOrigin + text.length, 2) : workerBytes;
  const bssStart = splitText ? align(programDataAddress + data.length, 16) : align(initialBreak + 2, 16);
  if (bss && (bss.address !== bssStart || bss.address + bss.size > heapEnd)) {
    throw new Error('Unsupported extended BSS placement');
  }
  const dataBytes = splitText && bss ? bss.address + bss.size - programDataAddress : data.length;
  if (dataBytes > programDataLimit) throw new Error('286BSD data and BSS are too large');
  if (large && text.length + data.length + 8 > (splitText ? splitImageLimit : largeImageLimit)) {
    throw new Error('286BSD executable is too large');
  }
  const header = Buffer.alloc(8);
  header.writeUInt16LE(0x286c);
  header.writeUInt16LE(text.length, 2);
  header.writeUInt16LE(dataBytes | (splitText ? splitDataFlag : 0), 4);
  header.writeUInt16LE(large ? largeTag : layoutValue('EXEC_TAG'), 6);
  return Buffer.concat([header, text, data]);
}

if (mode === 'layout') {
  writeLayout(input);
} else {
  writeFileSync(output, packElf(readFileSync(input)), { flag: 'wx' });
}
