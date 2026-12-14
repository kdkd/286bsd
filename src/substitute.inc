; Carry identifies an assignment substitution. BX points past the equals sign.

%define SUB_WORD_SOURCE (LINE_MAX+1)
%define SUB_WORD_START (SUB_WORD_SOURCE+2)
%define SUB_WORD_TAIL (SUB_WORD_START+2)
%define SUB_WORD_QUOTED (SUB_WORD_TAIL+2)
%define SUB_WORD_BYTES (SUB_WORD_QUOTED+2)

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
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jne pipeline_syntax
    call shell_prepare_substitution
    cmp ax, 3
    je substitute_nested_assignment
    test ax, ax
    jnz .done
    call substitute_pipeline
    jc .done
.captured:
    push dx
    mov cx, ax
    call shell_store_substitution
    pop dx
    test ax, ax
    jnz .done
    mov ax, dx
.done:
    ret

substitute_nested_assignment:
    mov cx, U(eval_buffer)
    jmp substitute_words.prepare

; Most commands need no additional language overlay. Reserve one lexical
; buffer on the stack for the captured pipeline and then the expanded line.
substitute_words:
    push si
.scan:
    lodsb
    test al, al
    jz .plain
    cmp al, 96
    je .candidate
    cmp word [si-1], '$('
    jne .scan
.candidate:
    pop si
    push si
    call command_list_raw
    pop si
    jnc run_line_pipeline
    mov cx, si
.prepare:
    push bp
    sub sp, SUB_WORD_BYTES
    mov bp, sp
    call shell_prepare_word_substitution
    test ax, ax
    jz .run
    dec ax
    jnz .invalid
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jne .invalid
    call substitute_pipeline
    jc .failed
    mov cx, ax
    mov bp, sp
    call shell_finish_word_substitution
    test ax, ax
    jnz .invalid
.run:
    call probe_substitution
    jc .assignment
    call run_line_pipeline
    jmp short .release
.assignment:
    call substitute_assignment
    jmp short .release
.invalid:
    call substitute_syntax
.failed:
    call script_check_failure
.release:
    add sp, SUB_WORD_BYTES
    pop bp
    ret
.plain:
    pop si
    jmp run_line_pipeline

; SI is the prepared pipeline. Return its capture length and status in AX
; and DX. Carry marks a syntax, execution setup, or capture failure.
substitute_pipeline:
    cmp byte [si], '('
    je substitute_group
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

substitute_group:
    sub sp, GROUP_SUBSTITUTION_BYTES
    mov bp, sp
    call shell_begin_group_substitution
    test ax, ax
    jz .run
    or ax, -1
    jmp short .captured
.run:
    call run_subshell_group
    push ax
    mov bp, sp
    call shell_end_group_substitution
    pop bx
.captured:
    add sp, GROUP_SUBSTITUTION_BYTES
    test ax, ax
    js substitute_pipeline.invalid
    ret

capture_substitution:
    ; Keep the outer output separate if the final command runs its own pipes.
    cmp byte [U(group_capture_active)], 0
    jne .ordinary
    mov bx, CAPTURE_GROUP_BEGIN
    call capture_redirect_flags
    sys SYS_CAPTURE
    test ax, ax
    jnz .ordinary
    shl bh, 2
    or bh, GROUP_SUBSTITUTION_ACTIVE
    mov [U(group_capture_active)], bh
    mov byte [U(substitution_active)], SUBSTITUTION_GROUP
    call execute_line
    mov dx, ax
    mov bx, CAPTURE_GROUP_END
    sys SYS_CAPTURE
    mov byte [U(group_capture_active)], 0
    jmp short .captured
.ordinary:
    call capture_command
.captured:
    cmp byte [U(substitution_active)], SUBSTITUTION_INVALID
    je .done
    mov byte [U(substitution_active)], SUBSTITUTION_CAPTURED
.done:
    ret

; sh saves its own arguments, variables, descriptors, and working directory.
; Preserve the outer substitution expression across the child's commands.
substitute_shell:
    sub sp, LINE_MAX+1
    mov di, sp
    push si
    mov si, U(eval_buffer)
    call copy_string
    pop si
    mov byte [U(substitution_active)], 0
    call cmd_shell
    mov si, sp
    push ax
    mov di, U(eval_buffer)
    call copy_string
    pop ax
    add sp, LINE_MAX+1
    mov byte [U(substitution_active)], SUBSTITUTION_GROUP
    ret

; These builtins would change the caller's shell state or run more lines.
substitute_dispatch_command:
    mov ax, [bx+2]
    cmp ax, U(cmd_shell)
    jne .check
    cmp byte [U(substitution_active)], SUBSTITUTION_GROUP
    je substitute_shell
.check:
    mov di, U(substitute_restricted)
    mov cx, (substitute_restricted_end-substitute_restricted)/2
    repne scasw
    je substitute_syntax
    jmp ax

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

substitute_restricted dw U(cmd_cd), U(cmd_unset), U(cmd_shift), U(cmd_read)
                      dw U(cmd_shell), U(cmd_exit), U(cmd_make), U(cmd_getopts), U(cmd_eval)
                      dw U(cmd_dot), U(cmd_return), U(cmd_exec), U(cmd_trap)
substitute_restricted_end:
substitution_active db 0
