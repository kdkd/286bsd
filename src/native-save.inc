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
; Append the library through the last routine called by this program.
cc_link_allocator:
    mov bx, WORKER_ALLOC_EXT_BYTES
    cmp word [U(cc_allocator_calls)+6], 0
    jne .load
    mov bx, WORKER_ALLOC_CALLOC_BYTES
    cmp word [U(cc_allocator_calls)+4], 0
    jne .load
    mov bx, WORKER_ALLOC_BYTES
    mov ax, [U(cc_allocator_calls)]
    or ax, [U(cc_allocator_calls)+2]
    jz .done
.load:
    push bx
    push di
    mov si, U(cc_allocator_file)
    call open_file
    pop di
    pop bx
    jc .bad
    cmp cx, WORKER_ALLOC_EXT_BYTES
    jne .bad
    mov ax, U(literal_buffer)
    sub ax, di
    cmp ax, bx
    jb .bad
    mov dx, di
    mov cx, bx
    rep movsb
    mov si, U(cc_allocator_entries)
    mov cx, 4
.entry:
    lodsw
    mov bx, ax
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
    ret
.bad:
    stc
    ret
.patch:
    test ax, ax
    jz .return
    mov bx, ax
    mov ax, dx
    sub ax, bx
    sub ax, 2
    xchg ax, [bx]
    jmp .patch
.return:
    ret

cc_allocator_calls dw 0,0,0,0
cc_allocator_entries:
    dw U(cc_allocator_calls), 0
    dw U(cc_allocator_calls)+2, WORKER_ALLOC_FREE
    dw U(cc_allocator_calls)+4, WORKER_ALLOC_CALLOC
    dw U(cc_allocator_calls)+6, WORKER_ALLOC_REALLOC
cc_allocator_file db "/lib/libheap.o",0
%endif
