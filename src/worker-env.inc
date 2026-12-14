; DS is the launching shell's arena and ES is its new worker arena.
; Copy only exported records so later changes in the shell stay private.
copy_worker_environment:
    pusha
    mov di, worker_environment
    mov bx, [cs:current]
    mov bx, [cs:session_user+bx]
    dec bx
    cmp bx, HOME_ACCOUNTS
    jb .home
    xor bx, bx
.home:
    shl bx, 1
    mov si, [cs:home_prefixes+bx]
    mov cx, [cs:home_prefix_sizes+bx]
    push si
    push cx
    mov ax, 'HO'
    mov dx, 'ME'
    call worker_env_key
    dec cx                     ; The filesystem prefix includes a slash.
    cs rep movsb
    xor al, al
    stosb
    call worker_env_finish

    mov ax, 'PA'
    mov dx, 'TH'
    call worker_env_key
    pop cx
    pop si
    cmp byte [exec_path_set], 0
    je .path_default
    mov si, exec_path
    mov cx, EXEC_PATH_BYTES
.path_byte:
    lodsb
    stosb
    test al, al
    jz .path_done
    loop .path_byte
    mov byte [es:di-1], 0
    jmp .path_done
.path_default:
    push si
    push cx
    mov si, worker_env_path
    mov cx, worker_env_path_end-worker_env_path
    cs rep movsb
    pop cx
    pop si
    cs rep movsb
    mov ax, 'bi'
    stosw
    mov ax, 'n'
    stosw
.path_done:
    call worker_env_finish

    mov ax, 'TE'
    mov dx, 'RM'
    call worker_env_key
    push bx
    push ds
    push cs
    pop ds
    mov bx, [current]
    call tty_copy_termname
    pop ds
    pop bx
    call worker_env_finish

    push ds
    mov si, shell_vars
    mov dx, SHELL_VAR_BYTES-1
    mov ax, [shell_var_segment]
    cmp ax, SHELL_VAR_SELECTOR
    jne .record
    lar bx, ax
    jnz .record
    test bh, 0x80
    jz .record
    mov dx, [shell_var_capacity]
    dec dx
    mov ds, ax
    xor si, si
.record:
    mov cx, [si]
    and ch, SHELL_VAR_LENGTH_HIGH
    cmp cx, 5
    jb .done
    sub dx, cx
    jbe .done
    test byte [si+1], SHELL_VAR_EXPORT_FLAG
    jz .skip
    mov ax, di
    add ax, cx
    cmp ax, worker_environment+WORKER_ENV_BYTES-1
    jae .done
    rep movsb
    jmp .record
.skip:
    add si, cx
    jmp .record
.done:
    xor ax, ax
    stosw
    pop ds
    popa
    ret

; Each standard name is four bytes in AX:DX. BX keeps the header address.
worker_env_key:
    mov bx, di
    add di, 2
    stosw
    mov ax, dx
    stosw
    xor al, al
    stosb
    ret

worker_env_finish:
    mov ax, di
    sub ax, bx
    mov [es:bx], ax
    ret

worker_env_path db SHELL_DEFAULT_PATH
worker_env_path_end:

; Return a near pointer to a value in the caller's environment or zero.
proc_getenv:
    cmp bx, 2*TTY_COUNT
    jb vfs_empty
    mov dx, [bp+F_DX]
    test dx, dx
    jz vfs_empty
    mov es, [user_alias+bx]
    mov cx, [user_sizes+bx]
    mov di, worker_environment
.record:
    mov bx, [es:di]
    and bh, SHELL_VAR_LENGTH_HIGH
    cmp bx, 5
    jb vfs_empty
    add bx, di
    cmp bx, worker_environment+WORKER_ENV_BYTES-1
    jae vfs_empty
    add di, 2
    mov si, dx
.name:
    cmp si, cx
    jae vfs_empty
    cmp di, bx
    jae .next
    es lodsb
    scasb
    jne .next
    test al, al
    jnz .name
    mov ax, di
.value:
    cmp di, bx
    jae .next
    cmp byte [es:di], 0
    je sys_return
    inc di
    jmp .value
.next:
    mov di, bx
    jmp .record
