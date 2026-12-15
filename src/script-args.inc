; Store the decoded path and argument words at the back of the free
; variable table space. They survive overlays and virtual console swap.
overlay_script_exec_args:
    call script_initialize
%include "script-store-args.inc"
script_store_arg_list overlay_script_args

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
    call admin_option_bit
    jc .usage
.enable:
    or [U(script_options)], ah
    jmp .more_flags
.named:
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    push bx
    call admin_named_mask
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
    mov si, U(script_default_name)
.store:
    call overlay_script_args
    mov si, U(script_body)
    ret
.literal:
    mov di, U(script_body)
    call copy_string
    mov si, U(script_body)
    jmp ok

script_option_lookup admin_option_bit, admin_named_mask, script_report_table

script_default_name db "sh",0
