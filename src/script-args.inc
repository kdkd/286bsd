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

script_arg_access script_first_arg, script_skip_args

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
    jmp short script_change_options
.usage:
    say set_usage
    mov ax, 2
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
    mov si, dx
    jmp script_report_options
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
    jmp overlay_set.usage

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

%include "script-option-table.inc"
script_option_table script_named_options

set_usage db "usage: set ARG ... | set -- [ARG ...] | set [-+]aefux | set [-+]o [OPTION]",13,10,0
script_shell_name db "sh",0
