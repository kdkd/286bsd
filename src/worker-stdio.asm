bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%include "abi.inc"
%include "user-asm.inc"

; cc links the position-independent streams required by each program.
; A FILE pointer is an opaque descriptor number plus one. Zero is NULL.
stdio:
    jmp near .seek
    jmp near .tell
    jmp near .rewind
    jmp near .unget
    jmp near .feof
    jmp near .ferror
    jmp near .clearerr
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
    js .write_error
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
.write_error:
    or byte [bx+WORKER_STDIO_FLAGS], STDIO_ERROR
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
    cmp bx, VFS_STORAGE_FDS
    jae .error
    push byte 0
    mov dx, sp
    mov cx, 1
    call .read
    test ax, ax
    pop ax
    jg .return
    jmp .error
.read:
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_PUSHED
    jnz .read_pushed
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_EOF
    jnz .written
.retry_read:
    sys SYS_FD_READ
    cmp ax, -2
    jne .read_result
    sys SYS_YIELD
    jmp .retry_read
.read_result:
    test ax, ax
    js .read_error
    jnz .return
    or byte [bx+WORKER_STDIO_FLAGS], STDIO_EOF
    ret
.read_error:
    or byte [bx+WORKER_STDIO_FLAGS], STDIO_ERROR
    ret
.read_pushed:
    ; The descriptor read checks its destination in the kernel. The saved
    ; byte stays in user space, so check its destination before copying it.
    push bx
    xor bx, bx
    sys SYS_SBRK
    pop bx
    cmp dx, ax
    jae .read_bad_buffer
    mov si, dx
    mov al, [bx+WORKER_STDIO_PUSHBACK]
    mov [si], al
    and byte [bx+WORKER_STDIO_FLAGS], ~STDIO_PUSHED & 255
    mov ax, 1
    ret
.read_bad_buffer:
    mov ax, -1
    jmp short .read_error

.close:
    pop dx
    pop bx
    push dx
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .error
    mov byte [bx+WORKER_STDIO_FLAGS], 0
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
    test ax, ax
    js .open_error
    mov bx, ax
    mov byte [bx+WORKER_STDIO_FLAGS], 0
    inc ax
    jmp short .opened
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
    xor ax, ax
    jmp short .block
.write_block:
    mov ax, 1
.block:
    push bp
    mov bp, sp
    push ax                     ; nonzero for writes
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
    cmp word [bp-2], 0
    jne .block_write
.block_read:
    call .read
    test ax, ax
    jle .items
    add dx, ax
    sub cx, ax
    jnz .block_read
    jmp short .items
.block_write:
    call .write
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

.feof:
    mov cl, STDIO_EOF
    jmp short .status
.ferror:
    mov cl, STDIO_ERROR
    jmp short .status
.clearerr:
    xor cl, cl
.status:
    pop dx
    pop bx
    push dx
    dec bx
    xor ax, ax
    cmp bx, VFS_STORAGE_FDS
    jae .status_done
    test cl, cl
    jz .reset
    mov al, [bx+WORKER_STDIO_FLAGS]
    and al, cl
    ret
.reset:
    and byte [bx+WORKER_STDIO_FLAGS], ~(STDIO_EOF | STDIO_ERROR) & 255
.status_done:
    ret

.unget:
    pop dx
    pop bx
    pop ax
    push dx
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .error
    cmp ax, -1
    je .error
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_PUSHED
    jnz .error
    ; A zero-length read checks the handle without consuming input.
    push ax
    mov dx, sp
    xor cx, cx
    sys SYS_FD_READ
    pop dx
    test ax, ax
    js .error
    xor ax, ax
    mov al, dl
    mov [bx+WORKER_STDIO_PUSHBACK], al
    mov cl, [bx+WORKER_STDIO_FLAGS]
    and cl, ~STDIO_EOF & 255
    or cl, STDIO_PUSHED
    mov [bx+WORKER_STDIO_FLAGS], cl
    ret

    times WORKER_STDIO_BLOCK_BYTES-($-stdio) db 0

.seek:
    push bp
    mov bp, sp
    mov bx, [bp+8]
    dec bx
    mov ax, [bp+6]
    mov cx, [bp+4]
    call .seek_stream
    pop bp
    ret 6

.seek_stream:
    cmp bx, VFS_STORAGE_FDS
    jae .error
    cwd
    cmp cx, SEEK_CUR
    jne .offset
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_PUSHED
    jz .offset
    ; Relative seeks start from the stream's logical position.
    sub ax, 1
    sbb dx, 0
.offset:
    push dx
    push ax
    mov dx, sp
    sys SYS_LSEEK32
    add sp, 4
    test ax, ax
    js .seek_done
    and byte [bx+WORKER_STDIO_FLAGS], ~(STDIO_EOF | STDIO_PUSHED) & 255
.seek_done:
    ret

.tell:
    pop dx
    pop bx
    push dx
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .error
    push byte 0
    push byte 0
    mov dx, sp
    mov cx, SEEK_CUR
    sys SYS_LSEEK32
    mov si, ax
    pop ax
    pop dx
    test si, si
    js .error
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_PUSHED
    jz .position
    test dx, dx
    jnz .subtract
    test ax, ax
    jz .position
.subtract:
    sub ax, 1
    sbb dx, 0
.position:
    test dx, dx
    jnz .error
    test ax, ax
    js .error
    ret

.rewind:
    pop dx
    pop bx
    push dx
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .error
    xor cx, cx
    xor ax, ax
    call .seek_stream
    and byte [bx+WORKER_STDIO_FLAGS], ~STDIO_ERROR & 255
    ret

    times WORKER_STDIO_BYTES-($-stdio) db 0
