; Pack only live variables and arguments. Each block uses one existing
; RAM script frame, so a small environment usually needs just one.
SUBSHELL_BLOCK_BYTES equ FILE_CAPACITY+1
subshell_var_start equ shell_vars_used+2
subshell_var_end equ subshell_var_start+SHELL_VAR_BYTES

overlay_subshell_save:
    mov di, U(root_buffer_a)
    mov bx, U(subshell_fields)
.pack:
    mov si, [bx]
    test si, si
    jz .pack_vars
    mov cx, [bx+2]
    rep movsb
    add bx, 4
    jmp .pack
.pack_vars:
    mov si, U(subshell_var_start)
    mov cx, [U(shell_vars_used)]
    rep movsb
    mov cx, [U(script_arg_bytes)]
    mov si, U(subshell_var_end)
    sub si, cx
    rep movsb
    mov dx, U(root_buffer_a)
    sub di, dx
    push di
    mov si, di
.save_next:
    mov cx, si
    cmp cx, SUBSHELL_BLOCK_BYTES
    jbe .save
    mov cx, SUBSHELL_BLOCK_BYTES
.save:
    mov bx, SCRIPT_FRAME_SAVE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    js .rollback
    add dx, cx
    sub si, cx
    jnz .save_next
    mov byte [U(script_active)], 1
    mov byte [U(script_stop)], 0
    pop ax
    ret
.rollback:
    pop ax
    sub dx, U(root_buffer_a)
    mov cx, dx
    jcxz .full
    call subshell_restore_blocks
.full:
    say subshell_space
    xor ax, ax
    ret

overlay_subshell_restore:
    call subshell_restore_blocks
    mov si, U(root_buffer_a)
    mov bx, U(subshell_fields)
.unpack:
    mov di, [bx]
    test di, di
    jz .unpack_vars
    mov cx, [bx+2]
    rep movsb
    add bx, 4
    jmp .unpack
.unpack_vars:
    mov di, U(subshell_var_start)
    mov cx, [U(shell_vars_used)]
    rep movsb
    mov byte [di], 0
    mov cx, [U(script_arg_bytes)]
    mov di, U(subshell_var_end)
    sub di, cx
    rep movsb
    jmp ok

; CX is the packed length. Restore from the last block back to the first.
subshell_restore_blocks:
    mov ax, cx
    dec ax
    and ax, -SUBSHELL_BLOCK_BYTES
    mov dx, U(root_buffer_a)
    add dx, ax
    sub cx, ax
    push ax
    mov bx, SCRIPT_FRAME_RESTORE
    sys SYS_SCRIPT_FRAME
    pop cx
    test ax, ax
    js .corrupt
    jcxz .done
    jmp subshell_restore_blocks
.done:
    ret
.corrupt:
    sys SYS_FAULT

subshell_fields:
    dw U(cwd_path), 2*FILE_NAME
    dw U(exec_path), EXEC_PATH_BYTES
    dw U(exec_path_set), 1
    dw U(script_arg_bytes), 5
    dw U(script_options), 1
    dw U(script_active), 2
    dw U(dot_exit), 1
    dw U(last_background_pid), 2
    dw U(pipe_length), PIPE_STATE_BYTES
    dw U(shell_vars_used), 2
    dw 0
subshell_space db "sh: no space to save the caller's shell state",13,10,0
