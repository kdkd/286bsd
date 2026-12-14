env_list_exports:
    call print_env_home
    jmp env_path_values

%ifdef CF_COMMAND_OVERLAYS
overlay_printenv:
    cmp byte [si], 0
    je env_list_exports
    mov di, U(var_value)
    call shell_decode_word
    jc .missing
    mov byte [di], 0
    call skip_spaces
    jnz .missing
    mov si, U(var_value)
    call shell_find_var_named
    jc .builtin
    push es
    mov es, [U(shell_var_segment)]
    test byte [es:bx+1], SHELL_VAR_EXPORT_FLAG
    pop es
    jz .missing
    call shell_record_value
    jmp .print
.builtin:
    call shell_system_var.named
    jc .missing
    mov bx, [bx+2]
    cmp bx, U(shell_pwd_value)
    je .missing
    cmp bx, U(shell_oldpwd_value)
    je .missing
    call bx
.print:
    call print
    say newline
    jmp ok
.missing:
    mov ax, 1
    ret
%endif

cmd_env:
    call print_env_home
    say env_pwd
    say cwd_path
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(previous_cwd)], 0
    je .path
    say env_oldpwd
    say previous_cwd
.path:
%endif
env_path_values:
    say env_path
%ifdef SHELL_FULL
    cmp byte [U(exec_path_set)], 0
    je .default
    say exec_path
    say newline
    jmp .terminal
.default:
    say env_path_default
%endif
    call identity
    mov si, [di+2]
    call print
    say env_bin
%ifdef SHELL_FULL
.terminal:
%endif
    say env_term
    call print_term
    say newline
%ifdef CF_COMMAND_OVERLAYS
    jmp shell_print_exported
%else
    jmp ok
%endif

print_env_home:
    say env_home
    call identity
    mov si, [di+2]
    jmp print

env_home db "HOME=",0
env_pwd db 13,10,"PWD=",0
%ifdef CF_COMMAND_OVERLAYS
env_oldpwd db 13,10,"OLDPWD=",0
%endif
env_path db 13,10,"PATH="
%ifdef SHELL_FULL
         db 0
env_path_default:
%endif
         db SHELL_DEFAULT_PATH,0
env_bin db "/bin",13,10,0
env_term db "TERM=",0
