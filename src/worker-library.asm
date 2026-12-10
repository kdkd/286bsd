bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define FORMAT_SHARED 1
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

; Preserve the far return address while a libc routine uses its near ABI.
%macro wrap 3
%1:
    push bp
    mov bp, sp
%if %3 >= 4
    push word [bp+12]
%endif
%if %3 >= 3
    push word [bp+10]
%endif
%if %3 >= 2
    push word [bp+8]
%endif
    push word [bp+6]
    call %2
    pop bp
    retf %3*2
%endmacro

wrap shared_stdio_seek, stdio.seek, 3
wrap shared_stdio_tell, stdio.tell, 1
wrap shared_stdio_rewind, stdio.rewind, 1
wrap shared_stdio_unget, stdio.unget, 2
wrap shared_stdio_feof, stdio.feof, 1
wrap shared_stdio_ferror, stdio.ferror, 1
wrap shared_stdio_clearerr, stdio.clearerr, 1
wrap shared_stdio_gets, stdio.gets, 3
wrap shared_stdio_read_block, stdio.read_block, 4
wrap shared_stdio_write_block, stdio.write_block, 4
wrap shared_stdio_open, stdio.open, 2
wrap shared_stdio_close, stdio.close, 1
wrap shared_stdio_get, stdio.get, 1
wrap shared_stdio_put, stdio.put, 2
wrap shared_stdio_puts, stdio.puts, 2
wrap shared_allocator_allocate, allocator.allocate, 1
wrap shared_allocator_release, allocator.release, 1
wrap shared_allocator_calloc_entry, allocator.calloc_entry, 2
wrap shared_allocator_reallocate, allocator.reallocate, 2

%include "worker-format.asm"
%include "worker-stdio.asm"
%include "worker-alloc.asm"
    times WORKER_LIBRARY_BYTES-($-$$) db 0
