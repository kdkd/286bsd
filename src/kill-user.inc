%ifdef CF_COMMAND_OVERLAYS
cmd_kill:
    mov dx, JOB_TERM
    cmp byte [si], '-'
    je .options
    cmp byte [si], 0
    je do_jobctl
    jmp .targets
.options:
    inc si
    mov bx, U(kill_list_option)
    call job_option
    jnc kill_list
    mov bx, U(kill_end_option)
    call job_option
    jnc .send
    mov bx, U(kill_signal_option)
    call job_option
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .name
    call kill_number
    jc kill_usage_error
    mov dx, JOB_CHECK
    test ax, ax
    jz .send
    call kill_by_number
    jc kill_usage_error
    jmp .found
.name:
    call kill_by_name
    jc kill_usage_error
.found:
    xor dx, dx
    mov dl, [bx+1]
.send:
    cmp byte [si], 0
    je kill_usage_error
.targets:
    xor ax, ax
.next:
    push ax
    call job_number_word
    jc .bad_target
    push si
    push dx
    sys SYS_JOBCTL
    test ax, ax
    jns .signalled
    push bx
    mov si, U(kill_failure)
    call print_stderr
    pop ax
    call print_number_stderr
    mov si, U(newline)
    call print_stderr
    mov ax, 1
.signalled:
    pop dx
    pop si
    pop cx
    or ax, cx
    cmp byte [si], 0
    jne .next
    ret
.bad_target:
    pop ax
    jmp kill_usage_error

; Parse one PID or %PID, preserving the signal and the remaining words.
job_number_word:
    push dx
    call shell_path_word
    jc .done
    push si
    mov si, dx
    cmp byte [si], '%'
    jne .decimal
    inc si
.decimal:
    call decimal_argument
    jc .operand
    cmp ax, PROC_COUNT
    ja .invalid
    mov bx, ax
    clc
    jmp .operand
.invalid:
    stc
.operand:
    pop si
.done:
    pop dx
    ret

kill_list:
    cmp byte [si], 0
    jne .single
    say kill_names
    jmp ok
.single:
    call kill_number
    jc kill_usage_error
    cmp byte [si], 0
    jne kill_usage_error
    cmp ax, 128
    jb .lookup
    sub ax, 128
.lookup:
    call kill_by_number
    jc kill_usage_error
    mov si, [bx+2]
    call print
    say newline
    jmp ok

kill_usage_error:
    say kill_usage
    mov ax, 2
    ret

kill_number:
    call parse_decimal_count
    jc .done
    test dx, dx
    jnz .invalid
    cmp ax, 255
    ja .invalid
    cmp byte [si], ' '
    ja .invalid
    call skip_spaces
    clc
    ret
.invalid:
    stc
.done:
    ret

kill_by_number:
    mov bx, U(kill_signals)
.next:
    cmp al, [bx]
    je .found
    add bx, 4
    cmp bx, U(kill_signals_end)
    jb .next
    stc
.found:
    ret

kill_by_name:
    mov di, si
.upper:
    mov al, [di]
    cmp al, ' '
    jbe .lookup
    cmp al, 'a'
    jb .advance
    cmp al, 'z'
    ja .advance
    and byte [di], 0xdf
.advance:
    inc di
    jmp .upper
.lookup:
    mov bx, U(kill_sig_prefix)
    call asm_prefix
    mov di, U(kill_signals)
.next:
    mov bx, [di+2]
    call job_option
    jnc .found
    add di, 4
    cmp di, U(kill_signals_end)
    jb .next
    stc
.found:
    mov bx, di
    ret

kill_list_option db "l",0
kill_end_option db "-",0
kill_signal_option db "s",0
kill_sig_prefix db "SIG",0
kill_names db "INT KILL TERM STOP CONT",13,10,0
kill_usage db "usage: kill [-s signal | -signal] PID ... or kill -l [status]",13,10,0
kill_failure db "kill: cannot signal PID ",0
kill_int db "INT",0
kill_kill db "KILL",0
kill_term db "TERM",0
kill_stop db "STOP",0
kill_cont db "CONT",0
kill_signals:
    db 2, JOB_INT
    dw U(kill_int)
    db 9, JOB_KILL
    dw U(kill_kill)
    db 15, JOB_TERM
    dw U(kill_term)
    db 17, JOB_STOP
    dw U(kill_stop)
    db 19, JOB_CONT
    dw U(kill_cont)
kill_signals_end:
%else
cmd_kill:
    xor dx, dx
    cmp byte [si], '-'
    jne do_jobctl
    mov bx, U(kill_stop)
    call job_option
    jnc cmd_stop
    mov bx, U(kill_cont)
    call job_option
    jnc cmd_bg
    mov bx, U(kill_term)
    call job_option
    jnc cmd_kill
    jmp worker_error
%endif

job_option:
    push si
    call asm_prefix
    jc .miss
    cmp byte [si], ' '
%ifdef CF_COMMAND_OVERLAYS
    ja .miss
%else
    jne .miss
%endif
    call skip_spaces
    pop ax
    clc
    ret
.miss:
    pop si
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
kill_stop db "-STOP",0
kill_cont db "-CONT",0
kill_term db "-TERM",0
%endif
