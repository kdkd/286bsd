%ifdef CF_COMMAND_OVERLAYS
%define WHICH_TERSE 1
%define WHICH_VERBOSE 2
%define WHICH_STANDARD 4
%define WHICH_TYPE 8
%define WHICH_ALL 16
%define WHICH_SILENT 32
%define WHICH_MODE (WHICH_TERSE | WHICH_VERBOSE)

overlay_command_builtin:
    xor dx, dx
.options:
    cmp byte [si], '-'
    jne .operand
    cmp byte [si+1], ' '
    jbe .operand
    cmp word [si], 0x2d2d
    jne .group
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    jmp .operand
.group:
    inc si
.flag:
    lodsb
    cmp al, 'p'
    je .standard_flag
    test dl, WHICH_MODE
    jnz .usage
    cmp al, 'v'
    je .terse_flag
    cmp al, 'V'
    jne .usage
    or dl, WHICH_VERBOSE
    jmp .more_flags
.terse_flag:
    or dl, WHICH_TERSE
    jmp .more_flags
.standard_flag:
    or dl, WHICH_STANDARD
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.operand:
    test dl, WHICH_MODE
    jnz .query
    cmp byte [si], 0
    je ok
    test dl, WHICH_STANDARD
    jz execute_line.prepared
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call which_find_builtin
    jnc .builtin
    call which_has_slash
    pop bx
    jnc .missing
    mov [U(native_name)], si
    jmp run_native_path
.builtin:
    pop si
    jmp execute_line.invoke_resolved
.missing:
    say unknown_msg
    mov ax, 127
    ret
.query:
    cmp byte [si], 0
    je .usage
    mov al, dl
    jmp which_arguments
.usage:
    say command_query_usage
    mov ax, 2
    ret

overlay_type_builtin:
    cmp byte [si], 0
    je ok
    mov al, WHICH_VERBOSE | WHICH_TYPE
    jmp which_arguments
%endif

cmd_which:
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
.options:
    cmp byte [si], '-'
    jne .operands
    cmp byte [si+1], ' '
    jbe .operands
    cmp word [si], 0x2d2d
    jne .group
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    jmp .operands
.group:
    inc si
.flag:
    lodsb
    cmp al, 'a'
    je .all
    cmp al, 's'
    jne .usage
    or dl, WHICH_SILENT
    jmp .more
.all:
    or dl, WHICH_ALL
.more:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.operands:
    mov al, dl
    test al, WHICH_SILENT
    jz which_arguments
    mov al, WHICH_SILENT
    jmp which_arguments
.usage:
    say which_usage
    mov ax, 2
    ret
which_arguments:
    mov [U(which_query)], al
    cmp byte [si], 0
    je which_lookup
    xor ax, ax
    test byte [U(which_query)], WHICH_SILENT
    jz .argument
    inc ax
.argument:
    push ax
    call shell_path_word
    jc .invalid
    push si
    mov si, dx
    call which_lookup
    pop si
    pop dx
    test byte [U(which_query)], WHICH_SILENT
    jnz .silent
    or ax, dx
    jmp .advance
.silent:
    and ax, dx
.advance:
    cmp byte [si], 0
    jne .argument
    ret
.invalid:
    pop dx
    say command_query_usage
    mov ax, 2
    ret
which_lookup:
    mov [U(which_subject)], si
    test byte [U(which_query)], WHICH_STANDARD
    jnz .find_builtin
    test byte [U(which_query)], WHICH_MODE
    jz .find_builtin
    cmp byte [U(functions_defined)], 0
    je .find_builtin
    call function_key
    jc .reset_subject
    cmp byte [si], 0
    jne .reset_subject
    mov si, U(var_name)
    call function_find_record
    mov si, [U(which_subject)]
    jc .find_builtin
    call print
    test byte [U(which_query)], WHICH_VERBOSE
    jnz .function_name
    say newline
    jmp ok
.function_name:
    say which_function
    jmp ok
.reset_subject:
    mov si, [U(which_subject)]
.find_builtin:
%endif
    cmp byte [si], 0
    je .missing
    call which_find_builtin
    jc .home
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(which_query)], WHICH_SILENT
    jnz ok
    test byte [U(which_query)], WHICH_VERBOSE
    jnz .builtin
%endif
    call command_full_name
    cmp byte [di], '/'
    jne .builtin
    mov si, di
    call print
    say newline
    jmp ok
.builtin:
    call print
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(which_query)], WHICH_TERSE
    jz .builtin_label
    say newline
    jmp ok
.builtin_label:
%endif
    say which_builtin
    jmp ok
.home:
%ifdef CF_COMMAND_OVERLAYS
    call which_has_slash
    jnc .search_path
.explicit:
    mov al, 1
    call shell_probe_program
    jc .missing
    mov si, [U(which_subject)]
    jmp .located
.search_path:
    ; All commands in the system directories are in the catalogue above.
    test byte [U(which_query)], WHICH_STANDARD
    jnz .missing
    call exec_lookup_script
%else
    call exec_lookup
%endif
    jc .missing
    mov si, [U(exec_lookup_args)]
    call skip_spaces
    cmp byte [si], 0
    jne .missing
    mov si, U(exec_lookup_path)
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(which_query)], WHICH_ALL
    jz .located
    cmp byte [U(exec_path_set)], 0
    je .located
.all_paths:
    mov si, U(exec_lookup_path)
    call .located
    call path_exec_lookup.next
    jnc .all_paths
    jmp ok
.located:
    test byte [U(which_query)], WHICH_SILENT
    jnz ok
    test byte [U(which_query)], WHICH_VERBOSE
    jz .print_path
    push si
    mov si, [U(which_subject)]
    call print
    say which_is
    pop si
.print_path:
%endif
    call print
    say newline
    jmp ok
.missing:
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(which_query)]
    test al, WHICH_TYPE
    jnz .type_missing
    test al, WHICH_MODE | WHICH_STANDARD | WHICH_SILENT
    jnz .failed
%endif
    say which_missing
.failed:
    mov ax, 1
    ret
%ifdef CF_COMMAND_OVERLAYS
.type_missing:
    mov si, [U(which_subject)]
    call print
    say which_type_missing
    jmp .failed
%endif

; SI is a complete command name. Return its catalogue entry in BX.
which_find_builtin:
    mov bx, U(commands)
.search:
    cmp byte [si], '/'
    je .absolute
    call command_short_name
    jmp .compare
.absolute:
    call command_full_name
.compare:
    test di, di
    jz .absent
    call same
    je .found
    add bx, COMMAND_ENTRY_BYTES
    jmp .search
.found:
    clc
    ret
.absent:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
which_has_slash:
    mov di, si
.next:
    cmp byte [di], '/'
    je .found
    cmp byte [di], 0
    lea di, [di+1]
    jne .next
    clc
    ret
.found:
    stc
    ret
%endif

which_builtin db ": shell built-in",13,10,0
which_missing db "Command not found",13,10,0
%ifdef CF_COMMAND_OVERLAYS
which_usage db "usage: which [-as] NAME ...",13,10,0
which_query db 0
which_subject dw 0
which_is db " is ",0
which_type_missing db ": not found",13,10,0
command_query_usage db "usage: command [-p] [-v | -V] NAME [ARG ...]",13,10,0
%endif

%ifdef CF_COMMAND_OVERLAYS
which_function db " is a shell function",13,10,0
%endif
