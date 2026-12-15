; A pipe borrows one RAM object and its existing data area. Each open
; file description holds one end, so dup and fork share that end.
%define RAM_PIPE_MARKER -5
%define RAM_PIPE_FLAGS 6
%define PIPE_READER 0x4000
%define PIPE_WRITER 0x8000
%assign PIPE_QUEUE_BYTES (FILE_CAPACITY+1)
%assign PIPE_QUEUE_MASK (PIPE_QUEUE_BYTES-1)

proc_pipe:
    cmp bx, 2*TTY_COUNT
    jae .arguments
    cmp word [bp+F_BX], VFS_FD_INTERNAL
    jne syscall.invalid
.arguments:
    cmp word [bp+F_DX], 0
    je syscall.invalid
    mov cx, 4
    call vfs_user_span
    jc syscall.invalid
    call vfs_free_descriptor
    jc syscall.invalid
    push word [vfs_open_number]
    push word [vfs_open_handle]
    push di
    call vfs_attach_description
    call vfs_free_descriptor
    jc .undo
    push di
    mov dx, RAM_PIPE_MARKER
    call ram_open
    pop di
    jc .undo
    mov word [ss:di], VFS_PIPE | (O_WRONLY << 8)
    mov [ss:di+2], dx
    call vfs_attach_description
    mov si, dx
    mov word [ss:si+RAM_SIZE], 0
    mov word [ss:si+RAM_PIPE_FLAGS], PIPE_READER | PIPE_WRITER
    inc word [ss:si+RAM_REFS]
    pop di
    mov word [ss:di], VFS_PIPE
    mov [ss:di+2], dx
    add sp, 2
    pop ax
    mov di, [bp+F_DX]
    mov [es:di], ax
    mov ax, [vfs_open_number]
    mov [es:di+2], ax
    jmp vfs_empty
.undo:
    pop di
    pop si
    add sp, 2
    mov word [ss:si], 0
    mov word [ss:di+VFS_DESC_REFS], 0
    jmp syscall.invalid

pipe_read:
    test cx, cx
    jz vfs_empty
    mov bx, [ss:di+2]
    mov ax, [ss:bx+RAM_SIZE]
    test ax, ax
    jnz .available
    test word [ss:bx+RAM_PIPE_FLAGS], PIPE_WRITER
    jz vfs_empty
    jmp syscall.retry
.available:
    cmp cx, ax
    jbe .copy
    mov cx, ax
.copy:
    sub [ss:bx+RAM_SIZE], cx
    push cx
    push bx
    mov si, bx
    vfs_ram_address si
    mov bx, [ss:bx+RAM_PIPE_FLAGS]
    and bx, PIPE_QUEUE_MASK
    mov di, [bp+F_DX]
    push ds
    push word STORE_SEG
    pop ds
.byte:
    mov al, [bx+si]
    stosb
    inc bx
    and bx, PIPE_QUEUE_MASK
    loop .byte
    pop ds
    mov ax, bx
    pop bx
    and word [ss:bx+RAM_PIPE_FLAGS], ~PIPE_QUEUE_MASK
    or [ss:bx+RAM_PIPE_FLAGS], ax
    pop ax
    jmp sys_return

pipe_write:
    test cx, cx
    jz vfs_empty
    mov bx, [ss:di+2]
    test word [ss:bx+RAM_PIPE_FLAGS], PIPE_READER
    jz .closed
    mov ax, PIPE_QUEUE_BYTES
    sub ax, [ss:bx+RAM_SIZE]
    jz syscall.retry
    cmp cx, ax
    jbe .copy
    cmp cx, PIPE_QUEUE_BYTES
    jbe syscall.retry
    mov cx, ax
.copy:
    mov di, bx
    vfs_ram_address di
    mov ax, [ss:bx+RAM_PIPE_FLAGS]
    add ax, [ss:bx+RAM_SIZE]
    add [ss:bx+RAM_SIZE], cx
    and ax, PIPE_QUEUE_MASK
    mov bx, ax
    mov si, [bp+F_DX]
    push cx
    push ds
    push es
    pop ds
    push word STORE_SEG
    pop es
.byte:
    lodsb
    mov [es:bx+di], al
    inc bx
    and bx, PIPE_QUEUE_MASK
    loop .byte
    pop ds
    pop ax
    jmp sys_return
.closed:
    mov bx, [current]
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    mov ax, 128+13              ; Default SIGPIPE action.
    call worker_terminate
    jmp schedule

pipe_drop:
    mov bx, [ss:di+2]
    cmp byte [ss:di+VFS_MODE], O_WRONLY
    je .writer
    and byte [ss:bx+RAM_PIPE_FLAGS+1], 0xff ^ (PIPE_READER >> 8)
    ret
.writer:
    and byte [ss:bx+RAM_PIPE_FLAGS+1], 0xff ^ (PIPE_WRITER >> 8)
    ret

pipe_poll:
    mov si, [ss:di+2]
    xor ax, ax
    cmp byte [ss:di+VFS_MODE], O_WRONLY
    je .write
    cmp word [ss:si+RAM_SIZE], 0
    je .writer
    mov al, [poll_events]
    and al, POLLIN
.writer:
    test word [ss:si+RAM_PIPE_FLAGS], PIPE_WRITER
    jnz .done
    or ax, POLLHUP
.done:
    ret
.write:
    test word [ss:si+RAM_PIPE_FLAGS], PIPE_READER
    jz .error
    cmp word [ss:si+RAM_SIZE], PIPE_QUEUE_BYTES
    jae .done
    mov al, [poll_events]
    and al, POLLOUT
    ret
.error:
    mov ax, POLLERR
    ret
