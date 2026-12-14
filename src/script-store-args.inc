%ifndef SCRIPT_STORE_ARG_LIST
%define SCRIPT_STORE_ARG_LIST 1

; Keep the active words immediately before any saved caller arguments.
%macro script_store_arg_list 1
%1:
    ; A set command can supply a full line in addition to the saved $0.
    mov di, U(cc_source)
    call copy_string
    mov si, cx
    mov bx, 1
.next:
    call skip_spaces
    je .store
    cmp bx, EXEC_ARG_COUNT
    jae .invalid
    call shell_decode_word
    jc .invalid
    xor al, al
    stosb
    inc bx
    jmp .next
.store:
    mov cx, di
    sub cx, U(cc_source)
    mov ax, [U(script_arg_reserved)]
    add ax, cx
    mov dx, ax
    cmp word [U(shell_var_base)], 0
    je .independent
    add ax, [U(shell_vars_used)]
.independent:
    cmp ax, SHELL_VAR_BYTES-1
    jae .no_space
    mov [U(script_arg_count)], bx
    mov [U(script_arg_bytes)], dx
    mov di, U(shell_vars)+SHELL_VAR_BYTES
    sub di, dx
    push di
    mov si, U(cc_source)
    rep movsb
    pop si
    jmp ok
.invalid:
    say .bad_arguments
    mov ax, 2
    ret
.no_space:
    say .arguments_full
    mov ax, 1
    ret

.bad_arguments db "sh: bad argument list",13,10,0
.arguments_full db "sh: no space for script arguments",13,10,0
%endmacro

%macro script_arg_access 2
%1:
    mov si, U(shell_vars)+SHELL_VAR_BYTES
    sub si, [U(script_arg_bytes)]
    ret

; Advance SI past CX terminated argument words. CX must be nonzero.
%2:
.word:
    lodsb
    test al, al
    jnz .word
    loop .word
    ret
%endmacro

%endif
