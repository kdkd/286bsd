overlay_mkdir:
    mov word [U(mkdir_options)], 0
.options:
    cmp word [si], '-p'
    jne .end_options
    cmp byte [si+2], ' '
    ja .usage
    mov byte [U(mkdir_options)], 1
    add si, 2
    call skip_spaces
    jmp .options
.end_options:
    cmp word [si], '--'
    jne .ordinary
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    jmp .path
.ordinary:
    cmp byte [U(mkdir_options)], 0
    jne .check_option
    call shell_path_quoted
    jnc mkdir_basic
.check_option:
    cmp byte [si], '-'
    je .usage
.path:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call resolve_path
    jc .bad_path
    cmp byte [U(mkdir_options)], 0
    je .one
    call mkdir_parents
    jmp .result
.one:
    call mkdir_resolved
    jmp .result
.bad_path:
    call write_error
.result:
    pop si
    test ax, ax
    jz .more
    mov byte [U(mkdir_options)+1], 1
.more:
    cmp byte [si], 0
    jne .path
    xor ax, ax
    mov al, [U(mkdir_options)+1]
    ret
.usage:
    say mkdir_usage
    mov ax, 2
    ret

; Temporarily end the normalized path at each component. Restore the
; slash before advancing so the next component uses the same storage.
mkdir_parents:
    mov bx, si
.scan:
    inc bx
    cmp byte [bx], '/'
    je .parent
    cmp byte [bx], 0
    jne .scan
    jmp mkdir_ensure
.parent:
    push si
    push bx
    mov byte [bx], 0
    call mkdir_ensure
    pop bx
    pop si
    mov byte [bx], '/'
    test ax, ax
    jz .scan
    ret

mkdir_ensure:
    push si
    call lookup_directory
    pop si
    jnc ok
    jmp mkdir_resolved

mkdir_options dw 0
mkdir_usage db "usage: mkdir [-p] DIRECTORY ...",13,10,0
