; IA-16 cdecl directory streams backed by getdirentries.
%define DIR_FD 0
%define DIR_NEXT 2
%define DIR_LIMIT 4
%define DIR_BASE 6
%define DIR_BUFFER 10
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
    push byte 0                ; O_RDONLY
    push word [bp+4]
    call open
    add sp, 4
    test ax, ax
    js .failed
    mov bx, ax
    push bx
    call fdopendir
    add sp, 2
    test ax, ax
    jnz .return
    push word [errno]
    push bx
    call close
    add sp, 2
    pop word [errno]
.failed:
    xor ax, ax
.return:
    pop bx
    pop bp
    ret

dir_function fdopendir
    push bp
    mov bp, sp
    push bx
    push si
    sub sp, 6                  ; struct stat
    mov bx, [bp+4]
    lea si, [bp-10]
    push si
    push bx
    call fstat
    add sp, 4
    test ax, ax
    jnz .bad_fd
    mov ax, [si]
    and ax, 0o170000            ; S_IFMT
    cmp ax, 0o040000            ; S_IFDIR
    jne .not_directory
    push byte 1
    push word DIR_BUFFER+DIR_BUFSIZE
    call calloc
    add sp, 4
    test ax, ax
    jz .no_memory
    mov si, ax
    mov [si+DIR_FD], bx
    push byte 1                ; SEEK_CUR
    push byte 0
    push byte 0
    push bx
    call lseek
    add sp, 8
    mov [si+DIR_BASE], ax
    mov ax, si
    jmp .return
.bad_fd:
    mov ax, 9                  ; EBADF
    jmp .failed
.not_directory:
    mov ax, 20                 ; ENOTDIR
    jmp .failed
.no_memory:
    mov ax, 12                 ; ENOMEM
.failed:
    mov [errno], ax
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
    mov bx, [bp+4]
    test bx, bx
    jz .empty
    mov si, [bx+DIR_NEXT]
    cmp si, [bx+DIR_LIMIT]
    jb .entry
    call dir_refill
    test ax, ax
    jle .empty
    xor si, si
.entry:
    lea ax, [bx+si+DIR_BUFFER]
    mov dx, [bx+si+DIR_BUFFER+4] ; d_reclen
    add si, dx
    mov [bx+DIR_NEXT], si
    jmp .return
.empty:
    xor ax, ax
.return:
    pop si
    pop bx
    pop bp
    ret

; Preserve the raw directory cookie before this block. FAT can skip
; several slots for one returned entry, so a byte index alone cannot seek.
section .text.dir_refill progbits alloc exec nowrite align=1
dir_refill:
    lea ax, [bx+DIR_BASE]
    push ax
    push word DIR_BUFSIZE
    lea ax, [bx+DIR_BUFFER]
    push ax
    push word [bx+DIR_FD]
    call getdirentries
    add sp, 8
    test ax, ax
    js .error
    mov [bx+DIR_LIMIT], ax
    mov word [bx+DIR_NEXT], 0
    ret
.error:
    mov word [errno], 5        ; EIO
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

dir_function telldir
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    test bx, bx
    jz .invalid
    mov dx, [bx+DIR_BASE]
    test dx, dx
    js .invalid
    mov ax, [bx+DIR_NEXT]
    jmp .return
.invalid:
    mov word [errno], 22       ; EINVAL
    mov ax, -1
    cwd
.return:
    pop bx
    pop bp
    ret

dir_function seekdir
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    test bx, bx
    jz .invalid
    cmp word [bp+6], DIR_BUFSIZE
    ja .invalid
    push byte 0                ; SEEK_SET
    push byte 0
    push word [bp+8]
    push word [bx+DIR_FD]
    call lseek
    add sp, 8
    test dx, dx
    jnz .invalid
    mov [bx+DIR_BASE], ax
    mov word [bx+DIR_NEXT], 0
    mov word [bx+DIR_LIMIT], 0
    cmp word [bp+6], 0
    je .return
    call dir_refill
    test ax, ax
    js .return
    mov ax, [bp+6]
    cmp ax, [bx+DIR_LIMIT]
    ja .invalid
    mov [bx+DIR_NEXT], ax
    jmp .return
.invalid:
    mov word [errno], 22       ; EINVAL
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
    push byte 0
    push byte 0
    push word [bp+4]
    call seekdir
    add sp, 6
    pop bp
    ret
