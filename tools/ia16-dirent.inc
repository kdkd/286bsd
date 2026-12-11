; IA-16 cdecl directory streams backed by getdirentries.
%define DIR_FD 0
%define DIR_NEXT 2
%define DIR_LIMIT 4
%define DIR_BUFFER 6
%define DIR_BUFSIZE 256

%macro dir_function 1
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
%endmacro

dir_function opendir
    push bp
    mov bp, sp
    push bx
    push si
    sub sp, 6                  ; struct stat
    push byte 0                ; O_RDONLY
    push word [bp+4]
    call open
    add sp, 4
    test ax, ax
    js .failed
    mov bx, ax
    lea si, [bp-10]
    push si
    push bx
    call fstat
    add sp, 4
    test ax, ax
    jnz .close
    mov ax, [si]
    and ax, 0o170000            ; S_IFMT
    cmp ax, 0o040000            ; S_IFDIR
    jne .close
    push byte 1
    push word DIR_BUFFER+DIR_BUFSIZE
    call calloc
    add sp, 4
    test ax, ax
    jz .no_memory
    mov si, ax
    mov [si+DIR_FD], bx
    jmp .return
.no_memory:
    mov word [errno], 12        ; ENOMEM
.close:
    push bx
    call close
    add sp, 2
.failed:
    xor ax, ax
.return:
    add sp, 6
    pop si
    pop bx
    pop bp
    ret

dir_function readdir
    push bp
    mov bp, sp
    push bx
    push si
    sub sp, 4                  ; getdirentries requires a base offset pointer.
    mov bx, [bp+4]
    test bx, bx
    jz .empty
    mov si, [bx+DIR_NEXT]
    cmp si, [bx+DIR_LIMIT]
    jb .entry
    lea ax, [bp-8]
    push ax
    push word DIR_BUFSIZE
    lea ax, [bx+DIR_BUFFER]
    push ax
    push word [bx+DIR_FD]
    call getdirentries
    add sp, 8
    test ax, ax
    js .error
    jz .empty
    mov [bx+DIR_LIMIT], ax
    xor si, si
.entry:
    lea ax, [bx+si+DIR_BUFFER]
    mov dx, [bx+si+DIR_BUFFER+4] ; d_reclen
    add si, dx
    mov [bx+DIR_NEXT], si
    jmp .return
.error:
    mov word [errno], 5         ; EIO
.empty:
    xor ax, ax
.return:
    add sp, 4
    pop si
    pop bx
    pop bp
    ret

dir_function closedir
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov ax, -1
    test bx, bx
    jz .return
    push word [bx+DIR_FD]
    call close
    add sp, 2
    push ax
    push bx
    call free
    add sp, 2
    pop ax
.return:
    pop bx
    pop bp
    ret

dir_function dirfd
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov ax, -1
    test bx, bx
    jz .return
    mov ax, [bx+DIR_FD]
.return:
    pop bx
    pop bp
    ret

dir_function rewinddir
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    test bx, bx
    jz .return
    push byte 0                ; SEEK_SET
    push byte 0                ; Offset, high word.
    push byte 0                ; Offset, low word.
    push word [bx+DIR_FD]
    call lseek
    add sp, 8
    or ax, dx
    jnz .return
    mov [bx+DIR_NEXT], ax
    mov [bx+DIR_LIMIT], ax
.return:
    pop bx
    pop bp
    ret
