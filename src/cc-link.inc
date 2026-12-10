cc_link_runtime:
    mov si, U(cc_stdio_calls)
    mov cx, WORKER_STDIO_CALLS+WORKER_ALLOC_CALLS
.referenced:
    lodsw
    test ax, ax
    jnz .load
    loop .referenced
    jmp .format
.load:
    push di
    mov si, U(cc_worker_file)
    call open_file
    pop di
    jc .bad
    cmp cx, WORKER_ALLOC_EXT_BYTES+WORKER_STDIO_BYTES
    je .object
.bad:
    stc
    ret
.object:
    mov bp, si

    ; Keep the small allocator prefix in programs that only call malloc/free.
    mov ax, WORKER_ALLOC_EXT_BYTES
    cmp word [U(cc_allocator_calls)+6], 0
    jne .heap
    mov ax, WORKER_ALLOC_CALLOC_BYTES
    cmp word [U(cc_allocator_calls)+4], 0
    jne .heap
    mov ax, [U(cc_allocator_calls)]
    or ax, [U(cc_allocator_calls)+2]
    jz .streams
    mov ax, WORKER_ALLOC_BYTES
.heap:
    mov bx, U(cc_allocator_calls)
    mov cx, WORKER_ALLOC_CALLS
    call cc_link_append
    jc .return

.streams:
    mov si, U(cc_stdio_calls)
    mov cx, WORKER_STDIO_CALLS
.stream_call:
    lodsw
    test ax, ax
    jnz .stdio
    loop .stream_call
    jmp .format
.stdio:
    mov ax, WORKER_STDIO_BYTES
    cmp si, U(cc_stdio_block_calls)
    jbe .stdio_size
    mov ax, WORKER_STDIO_BLOCK_BYTES
    cmp si, U(cc_stdio_file_calls)
    jbe .stdio_size
    mov ax, WORKER_STDIO_FILE_BYTES
    cmp si, U(cc_stdio_output_calls)
    jbe .stdio_size
    mov ax, WORKER_STDIO_OUTPUT_BYTES
.stdio_size:
    lea si, [bp+WORKER_ALLOC_EXT_BYTES]
    mov bx, U(cc_stdio_calls)
    mov cx, WORKER_STDIO_CALLS
    call cc_link_append
    jc .return
.format:
    mov bx, U(cc_format_calls)
    jmp cc_link_format
.return:
    ret

cc_link_references:
cc_format_calls times WORKER_FORMAT_CALLS dw 0
cc_stdio_calls times 3 dw 0
cc_stdio_block_calls times 7 dw 0
cc_stdio_file_calls times 3 dw 0
cc_stdio_output_calls times 2 dw 0
cc_allocator_calls times WORKER_ALLOC_CALLS dw 0
cc_worker_file db "/lib/libworker.o",0
