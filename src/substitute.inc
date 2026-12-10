; Carry identifies an assignment substitution. BX points past the equals sign.

probe_substitution:
    push si
    call skip_spaces
    mov bx, si
    pop si
.next:
    mov al, [bx]
    cmp al, '='
    je .assign
    call cc_id_char
    jc .absent
    inc bx
    jmp .next
.assign:
    inc bx
    mov di, bx
    cmp byte [di], '"'
    jne .open
    inc di
.open:
    cmp byte [di], 96
    je .found
    cmp word [di], '$('
    jne .absent
    cmp byte [di+2], '('
    je .absent
.found:
    stc
    ret
.absent:
    clc
    ret

substitute_assignment:
    cmp byte [U(group_capture_active)], 0
    jne pipeline_syntax
    call shell_prepare_substitution
    test ax, ax
    jnz .done
    call substitute_pipeline
    jc .done
    push dx
    mov cx, ax
    call shell_store_substitution
    pop dx
    test ax, ax
    jnz .done
    mov ax, dx
.done:
    ret

; SI is the prepared pipeline. Return its capture length and status in AX
; and DX. Carry marks a syntax, execution setup, or capture failure.
substitute_pipeline:
    mov byte [U(substitution_active)], SUBSTITUTION_RUNNING
    call run_pipeline
    mov bl, [U(substitution_active)]
    mov byte [U(substitution_active)], 0
    ; Release spilled input without losing the capture length or status.
    push bx
    push dx
    call drop_script_input
    pop dx
    pop bx
    cmp bl, SUBSTITUTION_INVALID
    je .invalid
    cmp bl, SUBSTITUTION_CAPTURED
    jne .failed
    cmp ax, PIPE_CAPACITY
    ja .invalid
    clc
    ret
.invalid:
    call substitute_syntax
.failed:
    stc
    ret

capture_substitution:
    call capture_command
    cmp byte [U(substitution_active)], SUBSTITUTION_INVALID
    je .done
    mov byte [U(substitution_active)], SUBSTITUTION_CAPTURED
.done:
    ret

; These builtins would change the caller's shell state or run more lines.
substitute_check_command:
    mov ax, [bx+2]
    mov di, U(substitute_restricted)
    mov cx, (substitute_restricted_end-substitute_restricted)/2
    repne scasw
    jne .allowed
    stc
    ret
.allowed:
    clc
    ret

substitute_syntax:
    cmp byte [U(substitution_active)], 0
    je .report
    mov byte [U(substitution_active)], SUBSTITUTION_INVALID
    jmp .failed
.report:
    jmp substitute_report
.failed:
    mov ax, 2
    ret

substitute_restricted dw U(cmd_cd), U(cmd_export), U(cmd_unset), U(cmd_shift), U(cmd_set), U(cmd_read)
                      dw U(cmd_shell), U(cmd_exit), U(cmd_make), U(cmd_getopts), U(cmd_eval)
                      dw U(cmd_dot), U(cmd_return), U(cmd_exec), U(cmd_trap)
substitute_restricted_end:
substitution_active db 0
