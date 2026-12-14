bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define FORMAT_SHARED 1
%define FORMAT_LONG 1
%define FORMAT_QUAD 1
%include "abi.inc"
%include "user-asm.inc"

; The compiler's shared-call targets index this table in declaration order.
    jmp near formatter.decimal
    jmp near formatter.printf
    jmp near formatter.fprintf
    jmp near formatter.snprintf
    jmp near shared_stdio_seek
    jmp near shared_stdio_tell
    jmp near shared_stdio_rewind
    jmp near shared_stdio_unget
    jmp near shared_stdio_feof
    jmp near shared_stdio_ferror
    jmp near shared_stdio_clearerr
    jmp near shared_stdio_gets
    jmp near shared_stdio_read_block
    jmp near shared_stdio_write_block
    jmp near shared_stdio_open
    jmp near shared_stdio_close
    jmp near shared_stdio_get
    jmp near shared_stdio_put
    jmp near shared_stdio_puts
    jmp near shared_allocator_allocate
    jmp near shared_allocator_release
    jmp near shared_allocator_calloc_entry
    jmp near shared_allocator_reallocate
    times WORKER_STRDUP_ENTRY-($-$$) db 0
    jmp near shared_strdup
    times WORKER_STRNDUP_ENTRY-($-$$) db 0
    jmp near shared_strndup
    times WORKER_FSEEK32_ENTRY-($-$$) db 0
    jmp near shared_stdio_seek32
    times WORKER_FTELL32_ENTRY-($-$$) db 0
    jmp near shared_stdio_tell32
    times WORKER_FDOPEN_ENTRY-($-$$) db 0
    jmp near shared_stdio_fdopen
    times WORKER_STRSTR_ENTRY-($-$$) db 0
    jmp near shared_strstr
    times WORKER_STRLCPY_ENTRY-($-$$) db 0
    jmp near shared_strlcpy
    times WORKER_STRNLEN_ENTRY-($-$$) db 0
    jmp near shared_strnlen
    times WORKER_MEMCHR_ENTRY-($-$$) db 0
    jmp near shared_memchr

%macro wrap 3
%1:
    mov ax, %2
    jmp shared_wrap_%3
%endmacro

; Preserve the far return address while a libc routine uses its near ABI.
%macro wrap_frame 1
shared_wrap_%1:
    push bp
    mov bp, sp
%if %1 >= 4
    push word [bp+12]
%endif
%if %1 >= 3
    push word [bp+10]
%endif
%if %1 >= 2
    push word [bp+8]
%endif
    push word [bp+6]
    call ax
    pop bp
    retf %1*2
%endmacro

wrap shared_stdio_seek, stdio.seek, 3
wrap shared_stdio_tell, stdio.tell, 1
wrap shared_stdio_seek32, stdio.seek32, 4
wrap shared_stdio_tell32, stdio.tell32, 1
wrap shared_stdio_rewind, stdio.rewind, 1
wrap shared_stdio_unget, stdio.unget, 2
wrap shared_stdio_feof, stdio.feof, 1
wrap shared_stdio_ferror, stdio.ferror, 1
wrap shared_stdio_clearerr, stdio.clearerr, 1
wrap shared_stdio_gets, stdio.gets, 3
wrap shared_stdio_read_block, stdio.read_block, 4
wrap shared_stdio_write_block, stdio.write_block, 4
wrap shared_stdio_open, stdio.open, 2
wrap shared_stdio_fdopen, stdio.fdopen, 2
wrap shared_stdio_close, stdio.close, 1
wrap shared_stdio_get, stdio.get, 1
wrap shared_stdio_put, stdio.put, 2
wrap shared_stdio_puts, stdio.puts, 2
wrap shared_allocator_allocate, allocator.allocate, 1
wrap shared_allocator_release, allocator.release, 1
wrap shared_allocator_calloc_entry, allocator.calloc_entry, 2
wrap shared_allocator_reallocate, allocator.reallocate, 2

wrap_frame 1
wrap_frame 2
wrap_frame 3
wrap_frame 4

%include "worker-format.asm"
%include "worker-stdio.asm"
%include "worker-alloc.asm"
%include "worker-memory.inc"

shared_strstr:
    push bp
    mov bp, sp
    mov dx, [bp+6]
    mov bx, [bp+8]
    worker_strstr
    pop bp
    retf 4

shared_strnlen:
    push bp
    mov bp, sp
    mov cx, [bp+6]
    mov si, [bp+8]
    call string_span
    mov ax, cx
    pop bp
    retf 4

shared_memchr:
    push bp
    mov bp, sp
    mov cx, [bp+6]
    mov ax, [bp+8]
    mov di, [bp+10]
    worker_memchr
    pop bp
    retf 6

shared_strlcpy:
    push bp
    mov bp, sp
    mov cx, [bp+6]
    mov si, [bp+8]
    mov di, [bp+10]
    cld
    jcxz .measure
    dec cx                     ; Reserve a byte for the terminator.
    jcxz .terminate
.copy:
    lodsb
    test al, al
    jz .copied
    mov [di], al
    inc di
    loop .copy
.terminate:
    mov byte [di], 0
.measure:
    lodsb
    test al, al
    jnz .measure
    jmp short .length
.copied:
    mov [di], al
.length:
    lea ax, [si-1]
    sub ax, [bp+8]
    pop bp
    retf 6

shared_strdup:
    push bp
    mov bp, sp
    mov si, [bp+6]
    mov cx, -1
    call duplicate_string
    pop bp
    retf 2

shared_strndup:
    push bp
    mov bp, sp
    mov cx, [bp+6]
    mov si, [bp+8]
    call duplicate_string
    pop bp
    retf 4

; Copy at most CX bytes, then append the terminator to the new allocation.
duplicate_string:
    call string_span
    mov bx, cx
    inc bx
    jz .overflow
    push si
    push cx
    push bx
    call allocator.allocate
    pop cx
    pop si
    test ax, ax
    jz .done
    mov di, ax
    push es
    push ds
    pop es
    cld
    rep movsb
    mov byte [es:di], 0
    pop es
.done:
    ret
.overflow:
    xor ax, ax
    ret

; Count up to CX bytes without advancing the source in SI.
string_span:
    mov di, si
    jcxz .length
.scan:
    cmp byte [di], 0
    je .length
    inc di
    loop .scan
.length:
    mov cx, di
    sub cx, si
    ret

    times WORKER_LIBRARY_BYTES-($-$$) db 0
