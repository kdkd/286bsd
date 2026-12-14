; Keep only the prefix requested by a head consumer that reads stdin.
overlay_pipe_limit:
    mov si, [U(pipe_stage)]
.wrapper:
    mov bx, U(pipe_command_wrapper)
    call asm_prefix
    jc .unwrapped
    call skip_spaces
    cmp word [si], 0x2d2d
    jne .wrapper
    cmp byte [si+2], ' '
    jne .wrapper
    add si, 2
    call skip_spaces
    jmp .wrapper
.unwrapped:
    mov bx, U(head_short)
    call asm_prefix
    jnc .delimiter
    mov bx, U(head_full)
    call asm_prefix
    jc .unlimited
.delimiter:
    cmp byte [si], ' '
    ja .unlimited
    call skip_spaces
    mov bx, '-c'
    call line_flag
    jnc .line_count
    call line_byte_count
    jc .unlimited
    test dx, dx
    jnz .unlimited
    mov dx, CAPTURE_BYTE_FLAG
    jmp short .input
.line_count:
    call parse_line_count
    jc .unlimited
    xor dx, dx
.input:
    cmp byte [si], 0
    je .done
    ; A filename list can include standard input at any position.
    push ax
    push dx
.operand:
    xor dx, dx
    call shell_arg_byte
    jc .no_stdin
    cmp al, '-'
    jne .remainder
    call shell_arg_byte
    jc .no_stdin
    jz .stdin
.remainder:
    test al, al
    jz .next_operand
    call shell_arg_byte
    jnc .remainder
    jmp .no_stdin
.next_operand:
    call skip_spaces
    jne .operand
.no_stdin:
    pop dx
    pop ax
    jmp short .unlimited
.stdin:
    pop dx
    pop ax
    ret
.unlimited:
    mov ax, -1
    xor dx, dx
.done:
    ret

head_short db "head",0
head_full db "/usr/bin/head",0
pipe_command_wrapper db "command ",0

overlay_disk_input:
    mov si, U(disk_input_commands)
.next:
    lodsw
    cmp ax, dx
    je .found
    test ax, ax
    jnz .next
    inc ax
    ret
.found:
    xor ax, ax
    ret

disk_input_commands dw U(cmd_cat), U(cmd_cksum), U(cmd_cmp), U(cmd_cp), U(cmd_cut), U(cmd_grep)
                    dw U(cmd_head), U(cmd_md5), U(cmd_more), U(cmd_less)
                    dw U(cmd_ar), U(cmd_command), U(cmd_mv), U(cmd_od)
                    dw U(cmd_read), U(cmd_rev), U(cmd_run), U(cmd_sed), U(cmd_sort), U(cmd_strings)
                    dw U(cmd_sum), U(cmd_tail), U(cmd_tee), U(cmd_tr), U(cmd_uniq), U(cmd_wc), U(cmd_eval)
                    dw U(cmd_test), U(cmd_bracket), U(cmd_tty), U(cmd_shell), U(cmd_logger), 0

; Stream a pair of native programs without a shell capture.
overlay_pipe_prepare:
    cmp word [U(pipe_final_body)], 0
    jne .buffered
    cmp byte [U(redirect_append)], REDIRECT_APPEND
    ja .buffered
    cmp byte [U(stdout_descriptor)], 0
    jne .buffered
    cmp byte [U(substitution_active)], 0
    jne .buffered
    cmp word [U(group_source)], 0
    jne .buffered
    cmp byte [U(group_capture_active)], 0
    jne .buffered
    mov ax, [U(input_redirect_path)]
    cmp ax, U(pipe_disk_name)
    je .buffered
    mov si, [U(pipeline_origin)]
    call native_pipe_program
    jc .buffered
    mov si, [U(pipe_stages)]
    call native_pipe_program
    jc .buffered
    mov bx, VFS_FD_INTERNAL
    mov dx, U(native_pipe_fds)
    sys SYS_PIPE
    ret
.buffered:
    mov ax, -1
    ret

native_pipe_program:
    call skip_spaces
    mov dx, si
    mov di, U(exec_lookup_path)
    mov cx, FILE_NAME
.path:
    lodsb
    cmp al, ' '
    jbe .terminate
    cmp al, '$'
    je .not_native
    cmp al, '*'
    je .not_native
    cmp al, '?'
    je .not_native
    cmp al, '['
    je .not_native
    cmp al, '='
    je .not_native
    cmp al, 39
    je .not_native
    cmp al, 34
    je .not_native
    cmp al, 92
    je .not_native
    stosb
    loop .path
    jmp short .not_native
.terminate:
    mov byte [di], 0
    test al, al
    jz .open
.arguments:
    lodsb
    test al, al
    jz .open
    cmp al, '&'
    je .not_native
    cmp al, '$'
    jne .arguments
.not_native:
    stc
    ret
.open:
    mov si, dx
    push si
    call command_match
    pop si
    jnc .not_native
    call shell_word_path
    jc .explicit
    call exec_lookup_script
    jc .not_native
    test ax, ax
    jnz .not_native
    ret
.explicit:
    mov si, U(exec_lookup_path)
    xor al, al
    jmp shell_probe_program

; Bind a group's output to the validated destination. BH owns a descriptor
; only when the group opened a file. DX and BL save the old bindings.
overlay_group_output:
    xor ch, ch
    cmp dh, GROUP_STDOUT_NULL
    jae .open_null
    cmp dl, 3
    jb .save
    pusha
    xor bx, bx
    mov bl, dl
    xor cx, cx
    xor dx, dx
    sys SYS_FD_WRITE
    test ax, ax
    popa
    js .bad_descriptor
    jmp short .save
.open_null:
    push ax
    push dx
    mov bx, VFS_FD_INTERNAL
    mov dx, U(null_path)
    mov cx, O_WRONLY
    sys SYS_FD_OPEN
    pop dx
    mov dl, al
    mov ch, al
    test ax, ax
    pop ax
    js .bad_descriptor
.save:
    mov cl, [U(stdout_descriptor)]
    mov bx, [U(stderr_to_null)]
    cmp dh, GROUP_STDOUT_FD
    je .stdout
    cmp dh, GROUP_STDOUT_NULL
    je .stdout
    cmp dh, GROUP_BOTH_NULL
    jne .stderr_target
    mov byte [U(stderr_to_null)], 0
    mov [U(stderr_descriptor)], dl
    jmp short .stdout
.stderr_target:
    cmp dh, GROUP_QUIET
    je .quiet
    cmp dl, 2
    je .saved
    mov dh, dl
    xor dl, dl
    jmp .stderr
.quiet:
    mov dx, 1
.stderr:
    mov [U(stderr_to_null)], dx
    jmp .saved
.stdout:
    shl dl, REDIRECT_FD_SHIFT
    mov [U(stdout_descriptor)], dl
.saved:
    mov dx, bx
    mov bl, cl
    mov bh, ch
    mov ah, 1
    ret
.bad_descriptor:
    say group_descriptor_error
    mov ax, 4
    ret

group_descriptor_error db "sh: bad file descriptor",13,10,0

%define cmd_help overlay_help
help_code
%undef cmd_help
%define cmd_write overlay_write
%define cmd_append overlay_append
line_write_code
%undef cmd_write
%undef cmd_append

; Return the packed stderr route in AX and the owned descriptor in DX.
; A negative AX is the shell status to return when opening a file fails.
overlay_open_stderr_redirect:
    xor dx, dx
    mov al, [U(redirect_append)]
    mov ah, [U(redirect_error_fd)]
    test al, REDIRECT_STDERR
    jnz .duplicate
    test ah, REDIRECT_ERROR_PATH
    jnz .open_path
    xor al, al
    ret
.duplicate:
    mov ah, [U(stdout_descriptor)]
    shr ah, REDIRECT_FD_SHIFT
    xor al, al
    cmp ah, 2
    jne .done
    mov ax, [U(stderr_to_null)]
.done:
    ret
.open_path:
    mov si, [U(redirect_error_path)]
    call resolve_path
    jc .open_error
    mov dx, si
    mov bx, VFS_FD_INTERNAL
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
    test byte [U(redirect_error_fd)], REDIRECT_ERROR_APPEND
    jz .open
    mov cx, O_WRONLY | O_CREAT | O_APPEND
.open:
    sys SYS_FD_OPEN
    test ax, ax
    js .open_error
    mov dx, ax
    shl ax, 8
    ret
.open_error:
    call write_error
    neg ax
    ret

overlay_list_error:
    say list_error_text
    ret

list_error_text db "sh: missing command in a list or invalid shell group",13,10,0
