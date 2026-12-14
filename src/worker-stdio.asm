; A FILE pointer is an opaque descriptor number plus one. Zero is NULL.
stdio:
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
.write:
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_RDONLY
    jnz .wrong_access
    jcxz .written
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_APPEND
    jz .write_bytes
    push cx
    push dx
    push byte 0
    push byte 0
    mov dx, sp
    mov cx, SEEK_END
    sys SYS_LSEEK32
    add sp, 4
    pop dx
    pop cx
.write_bytes:
    sys SYS_FD_WRITE
    test ax, ax
    js .write_error
    jnz .progress
    sys SYS_YIELD
    jmp .write_bytes
.progress:
    add dx, ax
    sub cx, ax
    jnz .write_bytes
.written:
    xor ax, ax
    ret
.wrong_access:
    mov ax, -1
.write_error:
    or byte [bx+WORKER_STDIO_FLAGS], STDIO_ERROR
    ret

.error:
    mov ax, -1
.return:
    ret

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
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_WRONLY
    jnz .wrong_access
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
    call .mode_flags
    jc .open_error
    mov dx, [bp+6]
    sys SYS_FD_OPEN
    test ax, ax
    js .open_error
    mov bx, ax
    mov byte [bx+WORKER_STDIO_FLAGS], 0
    inc ax
    jmp short .opened

.fdopen:
    push bp
    mov bp, sp
    mov si, [bp+4]
    call .mode_flags
    jc .open_error
    mov bx, cx
    and bx, byte O_ACCMODE
    mov ch, bl
    and cl, O_APPEND
    or cl, [cs:bx+.access_flags]
    mov bx, [bp+6]
    sys SYS_FDOPEN
    jmp short .opened
.access_flags:
    db STDIO_RDONLY, STDIO_WRONLY, 0
.open_error:
    xor ax, ax
.opened:
    pop bp
    ret 4

.mode_flags:
    test si, si
    jz .mode_error
    lodsb
    xor cx, cx
    cmp al, 'r'
    je .mode
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
    cmp al, 'w'
    je .mode
    mov cx, O_WRONLY | O_CREAT | O_APPEND
    cmp al, 'a'
    jne .mode_error
.mode:
    xor bx, bx
.suffix:
    lodsb
    test al, al
    jz .mode_ready
    cmp al, 'b'
    jne .update
    test bl, 1
    jnz .mode_error
    inc bl
    jmp .suffix
.update:
    cmp al, '+'
    jne .mode_error
    test cl, O_RDWR
    jnz .mode_error
    and cl, ~O_ACCMODE & 255
    or cl, O_RDWR
    jmp .suffix
.mode_ready:
    clc
    ret
.mode_error:
    stc
    ret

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
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_WRONLY
    jnz .error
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
    cwd
.seek_stream32:
    cmp bx, VFS_STORAGE_FDS
    jae .error
    cmp cx, SEEK_CUR
    jne .offset
    test byte [bx+WORKER_STDIO_FLAGS], STDIO_PUSHED
    jz .offset
    ; Relative seeks start from the stream's logical position.
    sub ax, 1
    sbb dx, 0
    jo .error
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

.seek32:
    push bp
    mov bp, sp
    mov bx, [bp+10]
    dec bx
    mov ax, [bp+8]
    mov dx, [bp+6]
    mov cx, [bp+4]
    call .seek_stream32
    pop bp
    ret 8

.tell:
    pop dx
    pop bx
    push dx
    call .tell_stream
    test dx, dx
    jnz .error
    test ax, ax
    js .error
    ret

.tell32:
    pop dx
    pop bx
    push dx
.tell_stream:
    dec bx
    cmp bx, VFS_STORAGE_FDS
    jae .tell_error
    push byte 0
    push byte 0
    mov dx, sp
    mov cx, SEEK_CUR
    sys SYS_LSEEK32
    mov si, ax
    pop ax
    pop dx
    test si, si
    js .tell_error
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
    js .tell_error
    ret
.tell_error:
    mov ax, -1
    cwd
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
