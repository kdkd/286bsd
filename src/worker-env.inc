; DS is the launching shell's arena and ES is its new worker arena.
; Copy only exported records so later changes in the shell stay private.
copy_worker_environment:
    pusha
    mov di, worker_environment
    cmp byte [exec_path_set], 0
    je .table
    mov si, exec_path
    xor bx, bx
.path_length:
    inc bx
    cmp byte [si+bx-1], 0
    je .path_record
    cmp bx, EXEC_PATH_BYTES
    jb .path_length
    jmp .table
.path_record:
    lea ax, [bx+7]              ; length and flag, PATH, and two terminators
    stosw
    mov ax, 'PA'
    stosw
    mov ax, 'TH'
    stosw
    xor al, al
    stosb
    mov cx, bx
    rep movsb
.table:
    mov si, shell_vars
    mov dx, shell_vars+SHELL_VAR_BYTES
.record:
    xor cx, cx
    mov cl, [si]
    cmp cl, 5
    jb .done
    mov bx, si
    add bx, cx
    cmp bx, dx
    jae .done
    test byte [si+1], 1
    jz .skip
    rep movsb
    jmp .record
.skip:
    mov si, bx
    jmp .record
.done:
    mov byte [es:di], 0
    popa
    ret

; Return a near pointer to a value in the caller's environment or zero.
proc_getenv:
    cmp bx, 2*TTY_COUNT
    jb vfs_empty
    mov dx, [bp+F_DX]
    test dx, dx
    jz vfs_empty
    mov es, [user_alias+bx]
    mov di, worker_environment
.record:
    xor bx, bx
    mov bl, [es:di]
    cmp bl, 5
    jb vfs_empty
    add bx, di
    cmp bx, worker_environment+WORKER_ENV_BYTES
    jae vfs_empty
    add di, 2
    mov si, dx
.name:
    cmp si, WORKER_BYTES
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
