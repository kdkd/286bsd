bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%include "abi.inc"
%include "user-asm.inc"

; cc links the position-independent streams required by each program.
; A FILE pointer is an opaque descriptor number plus one. Zero is NULL.
stdio:
    jmp near .gets
    jmp near .read_block
    jmp near .write_block
    jmp near .open
    jmp near .close
    jmp near .get
    jmp near .put
    jmp near .puts

.put:
    pop dx
    pop bx
    pop ax
    push dx
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .error
.write_byte:
    xor ah, ah
    push ax
    push ax
    mov si, sp
    mov dx, si
    mov cx, 1
    cmp bx, 1
    jne .emit_byte
    cmp al, 10
    jne .emit_byte
    mov word [si], 0x0a0d
    inc cx
.emit_byte:
    call .write
    pop dx
    test ax, ax
    pop ax
    js .error
    ret

.puts:
    pop dx
    pop bx
    pop si
    push dx
    dec bx
    cmp bx, 1
    je .puts_stdout
    cmp bx, VFS_STORAGE_FDS
    jae .error
    mov dx, si
    xor cx, cx
.length:
    lodsb
    test al, al
    jz .write
    inc cx
    jmp .length
.puts_stdout:
    lodsb
    test al, al
    jz .written
    push si
    call .write_byte
    pop si
    test ax, ax
    jns .puts_stdout
    ret
.write:
    jcxz .written
    sys SYS_FD_WRITE
    test ax, ax
    js .return
    jnz .progress
    sys SYS_YIELD
    jmp .write
.progress:
    add dx, ax
    sub cx, ax
    jmp .write
.written:
    xor ax, ax
    ret

.error:
    mov ax, -1
.return:
    ret
    times WORKER_STDIO_OUTPUT_BYTES-($-stdio) db 0

.get:
    pop dx
    pop bx
    push dx
    dec bx
    jz .get_stdin
    cmp bx, VFS_STORAGE_FDS
    jae .error
    push byte 0
    mov dx, sp
    mov cx, 1
.read:
    sys SYS_FD_READ
    cmp ax, -2
    jne .read_result
    sys SYS_YIELD
    jmp .read
.read_result:
    test ax, ax
    pop ax
    jg .return
    jmp .error
.get_stdin:
    mov ax, WORKER_GETCHAR
    jmp ax

.close:
    pop dx
    pop bx
    push dx
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .error
    sys SYS_FD_CLOSE
    ret

.open:
    push bp
    mov bp, sp
    mov si, [bp+4]
    test si, si
    jz .open_error
    lodsb
    xor cx, cx
    cmp al, 'r'
    je .mode
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
    cmp al, 'w'
    je .mode
    mov cx, O_WRONLY | O_CREAT | O_APPEND
    cmp al, 'a'
    jne .open_error
.mode:
    xor bx, bx
.suffix:
    lodsb
    test al, al
    jz .open_file
    cmp al, 'b'
    jne .update
    test bl, 1
    jnz .open_error
    inc bl
    jmp .suffix
.update:
    cmp al, '+'
    jne .open_error
    test cl, O_RDWR
    jnz .open_error
    and cl, ~O_ACCMODE & 255
    or cl, O_RDWR
    jmp .suffix
.open_file:
    mov dx, [bp+6]
    sys SYS_FD_OPEN
    inc ax
    jg .opened
.open_error:
    xor ax, ax
.opened:
    pop bp
    ret 4

    times WORKER_STDIO_FILE_BYTES-($-stdio) db 0

.gets:
    push bp
    mov bp, sp
    mov si, [bp+8]
    mov cx, [bp+6]
    test cx, cx
    jle .no_line
    dec cx
    jz .line_done
.line:
    push cx
    push si
    push word [bp+4]
    call .get
    pop si
    pop cx
    cmp ax, -1
    je .line_eof
    mov [si], al
    inc si
    cmp al, 10
    je .line_done
    loop .line
    jmp short .line_done
.line_eof:
    cmp si, [bp+8]
    je .no_line
.line_done:
    mov byte [si], 0
    mov ax, [bp+8]
    pop bp
    ret 6
.no_line:
    xor ax, ax
    pop bp
    ret 6

.read_block:
    mov ax, SYS_FD_READ
    jmp short .block
.write_block:
    mov ax, SYS_FD_WRITE
.block:
    push bp
    mov bp, sp
    push ax                     ; selected read or write syscall
    mov bx, [bp+4]
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .no_items
    mov ax, [bp+6]
    mul word [bp+8]
    test dx, dx
    jnz .no_items
    mov cx, ax
    jcxz .no_items
    push ax                     ; original byte count
    mov dx, [bp+10]
.transfer:
    mov ax, [bp-2]
    int SYSCALL
    cmp ax, -2
    je .wait
    test ax, ax
    js .items
    jnz .bytes
    cmp word [bp-2], SYS_FD_WRITE
    jne .items
.wait:
    sys SYS_YIELD
    jmp .transfer
.bytes:
    add dx, ax
    sub cx, ax
    jnz .transfer
.items:
    mov ax, [bp-4]
    sub ax, cx
    xor dx, dx
    div word [bp+8]
    leave
    ret 8
.no_items:
    xor ax, ax
    leave
    ret 8

    times WORKER_STDIO_BYTES-($-stdio) db 0
