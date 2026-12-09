; BX and AX describe the code. CX counts literals. DX is the status prefix.
save_native_program:
%ifdef CF_EXTENDED_IO
    pusha
    mov si, [U(cc_output)]
    call spool_target_path
    popa
    jnc .spool
%endif
    mov si, ax
    add si, cx
    add si, EXEC_HEADER
    cmp si, FILE_CAPACITY
    ja write_error
    push dx
    push cx
    push bx
    push ax
    push si
    mov si, [U(cc_output)]
    call update_file
    pop si
    pop ax
    pop bx
    pop cx
    pop dx
    jc write_error
    push dx
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_EXECUTABLE
    mov [di+FILE_LENGTH], si
    add di, FILE_DATA
    call encode_native_program
    pop si
.written:
    call print
    mov si, [U(cc_output)]
    call print
    say newline
    jmp ok
%ifdef CF_EXTENDED_IO
.spool:
    push dx
    mov si, ax
    add si, cx
    add si, EXEC_HEADER
    push si
    mov di, U(cc_source)
    call encode_native_program
    pop bx
    mov cx, SPOOL_REPLACE
    mov si, U(cc_source)
    call spool_write_buffer
    pop si
    jnz write_error
    jmp .written
%endif

encode_native_program:
    mov word [di], EXEC_MAGIC
    mov [di+2], ax
    mov [di+4], cx
    mov word [di+6], EXEC_TAG
    add di, EXEC_HEADER
    mov si, bx
    xchg ax, cx
    rep movsb
    mov si, U(literal_buffer)
    mov cx, ax
    rep movsb
    xor al, al
    stosb
    ret

cc_output dw 0

%ifdef CF_COMMAND_OVERLAYS
cc_link_runtime:
    mov si, U(cc_link_references)
    mov cx, WORKER_LIBRARY_CALLS
.referenced:
    lodsw
    test ax, ax
    jnz .load
    loop .referenced
    ret
.load:
    push di
    mov si, U(cc_worker_file)
    call open_file
    pop di
    jc .bad
    cmp cx, WORKER_ALLOC_EXT_BYTES+WORKER_STDIO_BYTES
    jne .bad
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
    mov bx, U(cc_allocator_entries)
    mov cx, WORKER_ALLOC_CALLS
    call .append
    jc .return

.streams:
    mov si, U(cc_stdio_calls)
    mov cx, WORKER_STDIO_CALLS
.stream_call:
    lodsw
    test ax, ax
    jnz .stdio
    loop .stream_call
    jmp short .done
.stdio:
    mov ax, WORKER_STDIO_BYTES
    cmp si, U(cc_stdio_file_calls)
    jbe .stdio_size
    mov ax, WORKER_STDIO_FILE_BYTES
    cmp si, U(cc_stdio_output_calls)
    jbe .stdio_size
    mov ax, WORKER_STDIO_OUTPUT_BYTES
.stdio_size:
    lea si, [bp+WORKER_ALLOC_EXT_BYTES]
    mov bx, U(cc_stdio_entries)
    mov cx, WORKER_STDIO_CALLS

; Append AX bytes from SI, then use the CX entry offsets at BX.
.append:
    mov dx, U(literal_buffer)
    sub dx, di
    cmp dx, ax
    jb .bad
    push cx
    mov dx, di
    mov cx, ax
    rep movsb
    mov si, bx
    pop cx
.entry:
    lea bx, [si-WORKER_LIBRARY_CALLS*2]
    lodsw
    add ax, dx
    push dx
    mov dx, ax
    mov ax, [bx]
    call .patch
    pop dx
    loop .entry
.done:
    clc
.return:
    ret
.bad:
    stc
    ret
.patch:
    test ax, ax
    jz .patched
    mov bx, ax
    mov ax, dx
    sub ax, bx
    sub ax, 2
    xchg ax, [bx]
    jmp .patch
.patched:
    ret

cc_link_references:
cc_stdio_calls times 6 dw 0
cc_stdio_file_calls times 3 dw 0
cc_stdio_output_calls times 2 dw 0
cc_allocator_calls times WORKER_ALLOC_CALLS dw 0
; These offsets follow the same order as the call-site heads above.
cc_stdio_entries:
    dw 0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30
cc_allocator_entries:
    dw 0, WORKER_ALLOC_FREE, WORKER_ALLOC_CALLOC, WORKER_ALLOC_REALLOC
cc_worker_file db "/lib/libworker.o",0
%endif
