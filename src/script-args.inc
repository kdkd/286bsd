; Store the decoded path and argument words at the back of the free
; variable table space. They survive overlays and virtual console swap.
overlay_script_exec_args:
    call script_initialize
overlay_script_args:
    ; A set command can supply a full line in addition to the saved $0.
    mov di, U(cc_source)
    call copy_string
    mov si, cx
    mov bx, 1
.next:
    call skip_spaces
    je .store
    cmp bx, 10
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
    xor ax, ax
    cmp word [U(shell_var_base)], 0
    je .independent
    mov ax, [U(shell_vars_used)]
.independent:
    add ax, cx
    cmp ax, SHELL_VAR_BYTES-1
    jae .no_space
    mov [U(script_arg_count)], bx
    mov [U(script_arg_bytes)], cx
    mov di, U(shell_vars)+SHELL_VAR_BYTES
    sub di, cx
    push di
    mov si, U(cc_source)
    rep movsb
    pop si
    jmp ok
.invalid:
    say script_arg_error
    mov ax, 2
    ret
.no_space:
    say script_arg_space
    mov ax, 1
    ret

; Return zero for a file, -2 for command text, -1 for usage, or a
; -3 for standard input, or a positive status on error. SI points at the decoded or literal operand.
overlay_script_operand:
    call script_initialize
    xor bx, bx
.options:
    cmp byte [si], '-'
    jne .operand
    inc si
    cmp byte [si], '-'
    je .end_options
.flag:
    lodsb
    cmp al, 'c'
    je .command
    cmp al, 's'
    je .stdin
    cmp al, 'o'
    je .named
    call script_option_bit
    jc .usage
.enable:
    or [U(script_options)], ah
    jmp .more_flags
.named:
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    push bx
    call script_named_mask
    pop bx
    jc .usage
    jmp .enable
.command:
    or bl, 1
    jmp short .more_flags
.stdin:
    or bl, 2
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.end_options:
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
.operand:
    cmp bl, 2
    je .stream
    ja .usage
    cmp byte [si], 0
    je .usage
    test bl, bl
    jz ok
    call script_command_operand
    test ax, ax
    jnz .done
    mov ax, -2
.done:
    ret
.stream:
    mov ax, -3
    ret
.usage:
    mov ax, -1
    ret

script_initialize:
    xor ax, ax
    mov [U(script_depth)], ax
    mov [U(script_cr)], al
    mov [U(script_loop_next)], ax
    mov [U(script_stream_read)], ax
    mov [U(script_exit_trap)], al
    mov [U(script_options)], al
    mov [U(script_test_context)], al
    mov [U(last_status)], ax
    mov [U(script_parse)], al
    ; The final stage can parse its own pipelines with a pinned input.
    mov ax, [U(pipe_stage)]
    or ax, [U(input_redirect_path)]
    je .parse
    cmp word [U(pipe_group_stdin)], 0
    je .done
    mov ax, [U(pipe_index)]
    cmp ax, [U(pipe_count)]
    jne .done
.parse:
    inc byte [U(script_parse)]
.done:
    ret

; A quoted sh -c command can be followed by a name for $0 and its arguments.
; Keep the older unquoted form as a literal command line.
script_command_operand:
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .literal
.quoted:
    mov di, U(script_body)
    call shell_decode_word
    jc overlay_script_args.invalid
    xor al, al
    stosb
    call skip_spaces
    cmp byte [si], 0
    je .default_name
    mov di, U(script_body)+LINE_MAX+1
    call shell_decode_word
    jc overlay_script_args.invalid
    xor al, al
    stosb
    mov cx, si
    mov si, U(script_body)+LINE_MAX+1
    jmp .store
.default_name:
    mov cx, si
    mov si, U(script_shell_name)
.store:
    call overlay_script_args
    mov si, U(script_body)
    ret
.literal:
    mov di, U(script_body)
    call copy_string
    mov si, U(script_body)
    jmp ok

script_option_bit:
    mov ah, SCRIPT_XTRACE
    cmp al, 'x'
    je .done
    mov ah, SCRIPT_ERREXIT
    cmp al, 'e'
    je .done
    mov ah, SCRIPT_NOUNSET
    cmp al, 'u'
    je .done
    mov ah, SCRIPT_NOGLOB
    cmp al, 'f'
    je .done
    mov ah, SCRIPT_ALLEXPORT
    cmp al, 'a'
    je .done
    stc
.done:
    ret

; AX is a positional parameter index.
script_positional_value:
    mov si, U(empty_string)
    cmp word [U(script_arg_bytes)], 0
    jne .active
    test ax, ax
    jnz .done
    mov si, U(script_shell_name)
.done:
    ret
.active:
    cmp ax, [U(script_arg_count)]
    jae .done
    mov cx, ax
    call script_first_arg
    jcxz .done
    jmp script_skip_args

script_first_arg:
    mov si, U(shell_vars)+SHELL_VAR_BYTES
    sub si, [U(script_arg_bytes)]
    ret

; Advance SI past CX terminated argument words. CX must be nonzero.
script_skip_args:
.word:
    lodsb
    test al, al
    jnz .word
    loop .word
    ret

overlay_shift:
    mov ax, 1
    cmp byte [si], 0
    je .count
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    call parse_line_count.number
    jc .usage
.count:
    test ax, ax
    jz ok
    cmp word [U(script_arg_bytes)], 0
    je .range
    cmp ax, [U(script_arg_count)]
    jae .range
    sub [U(script_arg_count)], ax
    push ax
    call script_first_arg
    mov dx, si
    mov cx, 1
    call script_skip_args
    mov bx, si
    pop cx
    call script_skip_args
    mov di, si
    sub si, bx
    sub [U(script_arg_bytes)], si
    mov cx, bx
    sub cx, dx
    ; Keep $0 just before the retained words and free the space at the left.
    lea si, [bx-1]
    dec di
    std
    rep movsb
    cld
    jmp ok
.usage:
    say shift_usage
    mov ax, 2
    ret
.range:
    say shift_range
    mov ax, 1
    ret

overlay_set:
    cmp byte [si], 0
    je set_list_variables
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    cmp word [si], '--'
    jne .operand
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
.arguments:
    cmp byte [U(script_active)], 0
    je .usage
    push si
    xor ax, ax
    call script_positional_value
    pop cx
    jmp overlay_script_args
.operand:
    mov al, [si]
    cmp al, '-'
    je .options
    cmp al, '+'
    jne .arguments
.options:
    call script_change_options
    test ax, ax
    jz .done
.usage:
    say set_usage
    mov ax, 2
.done:
    ret

; Validate every option before updating the active script's flags.
script_change_options:
    mov dl, [U(script_options)]
.next_group:
    lodsb
    mov dh, al
    cmp al, '-'
    je .flag
    cmp al, '+'
    jne .invalid
.flag:
    lodsb
    cmp al, 'o'
    je .named
    call script_option_bit
    jc .invalid
    call .apply
    cmp byte [si], ' '
    ja .flag
    jmp .rest
.named:
    cmp byte [si], ' '
    ja .invalid
    call skip_spaces
    cmp byte [si], 0
    je .show
    call script_named_mask
    jc .invalid
    call .apply
.rest:
    call skip_spaces
    cmp byte [si], 0
    jne .next_group
    mov [U(script_options)], dl
    jmp ok
.show:
    mov [U(script_options)], dl
    jmp script_list_options
.apply:
    cmp dh, '-'
    je .enable
    not ah
    and dl, ah
    ret
.enable:
    or dl, ah
    ret
.invalid:
    mov ax, 2
    ret

script_named_mask:
    mov di, U(script_named_options)
.next:
    mov bx, [di]
    test bx, bx
    jz .not_found
    push si
    call asm_prefix
    jc .miss
    cmp byte [si], ' '
    jbe .found
.miss:
    pop si
    add di, 4
    jmp .next
.found:
    pop ax
    mov ah, [di+2]
    clc
    ret
.not_found:
    stc
    ret

; DH chooses the report format and DL holds the active flags.
script_list_options:
    push bp
    mov bp, U(script_named_options)
.next:
    cmp word [ds:bp], 0
    je .done
    push dx
    cmp dh, '+'
    jne .name
    mov si, U(script_option_disable)
    test dl, [ds:bp+2]
    jz .prefix
    mov si, U(script_option_enable)
.prefix:
    call print
.name:
    mov si, [ds:bp]
    call print
    pop dx
    push dx
    mov si, U(newline)
    cmp dh, '+'
    je .suffix
    mov si, U(script_option_off)
    test dl, [ds:bp+2]
    jz .suffix
    mov si, U(script_option_on)
.suffix:
    call print
    pop dx
    add bp, 4
    jmp .next
.done:
    pop bp
    jmp ok

shell_flags_value:
    mov di, U(var_value)
    mov al, [U(script_options)]
    mov bx, U(script_named_options)
.next:
    cmp word [bx], 0
    je .done
    test al, [bx+2]
    jz .skip
    mov ah, [bx+3]
    test ah, ah
    jz .skip
    mov [di], ah
    inc di
.skip:
    add bx, 4
    jmp .next
.done:
    mov byte [di], 0
    mov si, U(var_value)
    ret

script_named_options dw U(script_option_allexport), SCRIPT_ALLEXPORT | ('a' << 8)
                     dw U(script_option_errexit), SCRIPT_ERREXIT | ('e' << 8)
                     dw U(script_option_noglob), SCRIPT_NOGLOB | ('f' << 8)
                     dw U(script_option_nounset), SCRIPT_NOUNSET | ('u' << 8)
                     dw U(script_option_pipefail), SCRIPT_PIPEFAIL
                     dw U(script_option_xtrace), SCRIPT_XTRACE | ('x' << 8), 0
script_option_allexport db "allexport",0
script_option_errexit db "errexit",0
script_option_noglob db "noglob",0
script_option_nounset db "nounset",0
script_option_pipefail db "pipefail",0
script_option_xtrace db "xtrace",0
script_option_on db " on",13,10,0
script_option_off db " off",13,10,0
script_option_enable db "set -o ",0
script_option_disable db "set +o ",0

shift_usage db "usage: shift [COUNT]",13,10,0
shift_range db "shift: too many arguments to remove",13,10,0
set_usage db "usage: set ARG ... | set -- [ARG ...] | set [-+]aefux | set [-+]o [OPTION]",13,10,0
script_shell_name db "sh",0
script_arg_error db "sh: invalid arguments or more than nine script arguments",13,10,0
script_arg_space db "sh: script arguments exceed available variable space",13,10,0

overlay_return:
    cmp byte [U(script_active)], 0
    je .outside
    call eval_note_return
    jnc script_unwind
.outside:
    say script_no_return
    mov ax, 1
    ret
script_no_return db "return: outside a script",13,10,0

overlay_script_exit:
    cmp byte [U(script_active)], 3
    jne script_unwind
    mov byte [U(dot_exit)], 1
script_unwind:
    mov byte [U(script_stop)], 1
    cmp byte [si], 0
    je .status
    mov di, U(var_value)
    call shell_decode_word
    jc .invalid
    mov byte [di], 0
    call skip_spaces
    cmp byte [si], 0
    jne .invalid
    mov si, U(var_value)
    call shell_signed_integer
    jc .invalid
    xor ah, ah
    ret
.status:
    mov ax, [U(last_status)]
    ret
.invalid:
    say script_bad_exit
    mov ax, 2
    ret

script_bad_exit db "exit: invalid status",13,10,0

; Resolve standard input before returning to the resident interpreter.
overlay_script_open_stdin:
    mov cx, si
    mov si, U(script_shell_name)
    call overlay_script_args
    test ax, ax
    jz overlay_script_pin_input
    mov dx, ax
    xor ax, ax
    ret
overlay_script_pin_input:
    cmp word [U(input_disk_path)], U(descriptor_input_name)
    je .borrowed
    mov bx, VFS_FD_INTERNAL
    mov dx, EXEC_INPUT_PIPE
    xor cx, cx
    xor di, di
    cmp byte [U(pipe_input_active)], 0
    je .disk_input
    mov di, U(pipe_input)
    mov si, [U(pipe_length)]
    jmp .open
.disk_input:
    mov si, [U(input_disk_path)]
    cmp si, U(pipe_disk_name)
    je .open
    test si, si
    jz .error
    call resolve_path
    jc .error
    mov dx, si
.open:
    sys SYS_FD_OPEN
    mov dx, 1                  ; The script owns this descriptor.
    ret
.borrowed:
    mov ax, [U(input_redirect_path)]
    xor dx, dx
    ret
.error:
    mov ax, -1
    ret

overlay_case_stdin:
    xor ax, ax
    mov [U(script_depth)], ax
    mov [U(script_loop_next)], ax
    mov [U(script_cr)], al
    mov [U(script_exit_trap)], al
    mov si, [U(case_pipe_fd)]
overlay_select_stdin:
    mov bx, si
    xor ax, ax
    mov [U(fat_block_index)], ax
    mov [U(fat_block_index)+2], ax
    mov dx, U(fat_block_index)
    mov cx, SEEK_CUR
    sys SYS_LSEEK32
    test ax, ax
    js .ready
    mov [U(src_handle)], bx
    mov word [U(stream_read)], U(script_stdin_chunk)
    mov byte [U(script_parse)], 1
.ready:
    ret
