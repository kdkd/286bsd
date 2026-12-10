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
; Each shared formatter entry occupies one three-byte near jump.
cc_call_format:
    sub ax, byte CC_DECIMAL_TARGET
    imul ax, ax, byte 3
    push ax
    mov al, 0x9a                ; call ptr16:16
    stosb
    pop ax
    stosw
    mov ax, WORKER_FORMAT_SELECTOR
    stosw
    clc
    ret

; Append AX bytes from SI. BX points to the call chains for CX near jumps.
cc_link_append:
    mov dx, U(literal_buffer)
    sub dx, di
    cmp dx, ax
    jb .full
    push cx
    mov dx, di
    mov cx, ax
    rep movsb
    mov si, bx
    pop cx
.entry:
    lodsw
    call .patch
    add dx, 3
    loop .entry
    clc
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
.full:
    stc
    ret
%endif
