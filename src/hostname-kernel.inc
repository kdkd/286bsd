; BX is zero to read the configured name, or nonzero to set it from the console.
proc_hostname:
    cmp word [bp+F_BX], 0
    jne .set
    mov cx, HOSTNAME_BYTES
    call vfs_user_span
    jc .invalid
    mov si, kernel_hostname
.copy:
    lodsb
    stosb
    test al, al
    jnz .copy
    jmp vfs_empty
.invalid:
    jmp syscall.invalid
.set:
    test bx, bx
    jnz .invalid
    cmp word [session_user], 1
    jne .invalid
    mov cx, [bp+F_CX]
    dec cx
    cmp cx, HOSTNAME_BYTES-2
    ja .invalid
    inc cx
    call vfs_user_span
    jc .invalid
    mov si, di
    push cx
.byte:
    es lodsb
    cmp al, '_'
    je .valid
    cmp al, '0'
    jb .separator
    cmp al, '9'
    jbe .valid
    and al, 0xdf
    sub al, 'A'
    cmp al, 'Z'-'A'
    jbe .valid
    jmp .bad
.separator:
    cmp al, '-'
    je .valid
    cmp al, '.'
    jne .bad
.valid:
    loop .byte
    pop cx
    mov si, di
    push ds
    push es
    push ds
    pop es
    pop ds
    mov di, kernel_hostname
    rep movsb
    xor al, al
    stosb
    pop ds
    jmp vfs_empty
.bad:
    pop cx
    jmp .invalid
