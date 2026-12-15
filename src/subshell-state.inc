; Pack only live variables and arguments. Each block uses one existing
; RAM script frame, so a small environment usually needs just one.
SUBSHELL_BLOCK_BYTES equ FILE_CAPACITY+1
subshell_var_start equ shell_vars_used+2
subshell_var_end equ subshell_var_start+SHELL_VAR_BYTES

; A nonzero DI starts a separate sh invocation with exported variables.
overlay_subshell_save:
    push di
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
    cmp word [U(shell_var_base)], 0
    jne .near_vars
    call subshell_save_bank
    jc .full
    jmp .pack_args
.near_vars:
    mov si, U(subshell_var_start)
    mov cx, [U(shell_vars_used)]
    rep movsb
.pack_args:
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
    mov byte [U(script_group_scope)], 1
    pop ax
    pop di
    test di, di
    jz .saved
    push ax
    call subshell_child_environment
    pop ax
.saved:
    ret
.rollback:
    pop ax
    cmp word [U(shell_var_base)], 0
    jne .blocks
    dec byte [U(subshell_bank_depth)]
    mov ax, [U(shell_vars_used)]
    add ax, 2
    add [U(shell_var_top)], ax
    call subshell_var_limit
.blocks:
    sub dx, U(root_buffer_a)
    mov cx, dx
    jcxz .full
    call subshell_restore_blocks
.full:
    pop di
    say subshell_space
    xor ax, ax
    ret

; Compact exported records in place after saving the full variable table.
subshell_child_environment:
    xor ax, ax
    mov [U(script_group_scope)], al
    mov [U(dot_exit)], ax
    mov [U(eval_return_pending)], al
    mov [U(script_arg_bytes)], ax
    mov [U(script_arg_reserved)], ax
    mov byte [U(getopts_offset)], 1
    mov bx, [U(shell_var_base)]
    mov ax, [U(shell_var_segment)]
    push ds
    push es
    mov ds, ax
    mov es, ax
    mov si, bx
    mov di, bx
.next:
    mov cx, [si]
    and ch, SHELL_VAR_LENGTH_HIGH
    jcxz .done
    test byte [si+1], SHELL_VAR_EXPORT_FLAG
    jnz .keep
    add si, cx
    jmp .next
.keep:
    rep movsb
    jmp .next
.done:
    mov word [di], 0
    pop es
    pop ds
    sub di, bx
    mov [U(shell_vars_used)], di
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
    cmp word [U(shell_var_base)], 0
    jne .near_vars
    call subshell_restore_bank
    jmp .unpack_args
.near_vars:
    mov di, U(subshell_var_start)
    mov cx, [U(shell_vars_used)]
    rep movsb
    mov word [di], 0
.unpack_args:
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

; Extended shells keep each saved variable table in their private LDT
; segment. The live table grows upward while snapshots grow downward.
; Wide banks reserve a full table for getopts above the snapshots.
subshell_save_bank:
    pusha
    cmp byte [U(subshell_bank_depth)], SHELL_VAR_SAVE_SLOTS
    jae .full
    mov cx, [U(shell_vars_used)]
    add cx, 2
    mov di, [U(shell_var_top)]
    cmp byte [U(subshell_bank_depth)], 0
    jne .allocate
    mov di, SHELL_VAR_BANK_BYTES
    cmp word [U(shell_var_ceiling)], SHELL_VAR_WIDE_BYTES
    jne .allocate
    mov di, SHELL_VAR_WIDE_BACKUP
.allocate:
    sub di, cx
    jc .full
    cmp di, cx
    jb .full
    mov [U(shell_var_top)], di
    inc byte [U(subshell_bank_depth)]
    call subshell_var_limit
    xor si, si
    call subshell_copy_bank
    popa
    clc
    ret
.full:
    popa
    stc
    ret

subshell_restore_bank:
    pusha
    cmp byte [U(subshell_bank_depth)], 0
    je subshell_restore_blocks.corrupt
    dec byte [U(subshell_bank_depth)]
    mov si, [U(shell_var_top)]
    xor di, di
    call subshell_copy_bank
    mov [U(shell_var_top)], si
    call subshell_var_limit
    popa
    ret

subshell_var_limit:
    mov ax, [U(shell_var_ceiling)]
    cmp ax, [U(shell_var_top)]
    jbe .set
    mov ax, [U(shell_var_top)]
.set:
    mov [U(shell_var_capacity)], ax
    ret

subshell_copy_bank:
    mov cx, [U(shell_vars_used)]
    add cx, 2
    mov ax, [U(shell_var_segment)]
    push ds
    push es
    mov ds, ax
    mov es, ax
    rep movsb
    pop es
    pop ds
    ret

subshell_fields:
    dw U(cwd_path), 2*FILE_NAME
    dw U(previous_cwd), FILE_NAME
    dw U(exec_path), EXEC_PATH_BYTES
    dw U(exec_path_set), 1
    dw U(script_arg_bytes), 5
    dw U(script_arg_reserved), 2
    dw U(script_options), 1
    dw U(getopts_offset), 1
    dw U(script_active), 2
    dw U(script_group_scope), 1
    dw U(script_exit_trap), 1
    dw U(dot_exit), 2
    dw U(eval_return_pending), 1
    dw U(last_background_pid), 2
    dw U(pipe_length), PIPE_STATE_BYTES
    dw U(pipe_input_active), 1
    dw U(input_disk_path), 2
    dw U(shell_vars_used), 2
    dw 0
subshell_space db "sh: no room for shell state",13,10,0
