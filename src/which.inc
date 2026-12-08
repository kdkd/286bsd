%ifdef CF_COMMAND_OVERLAYS
overlay_command_builtin:
    cmp byte [si], 0
    je ok
    cmp byte [si], '-'
    jne execute_line.prepared
    cmp word [si], 0x2d2d
    jne .query
    cmp byte [si+2], 0
    je .end_options
    cmp byte [si+2], ' '
    jne .usage
.end_options:
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    je ok
    jmp execute_line.prepared
.query:
    mov al, 1
    cmp word [si], '-v'
    je .query_arg
    inc al
    cmp word [si], '-V'
    jne .usage
.query_arg:
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    je .usage
    jmp which_arguments
.usage:
    say command_query_usage
    mov ax, 2
    ret
%endif

cmd_which:
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
which_arguments:
    mov [U(which_query)], al
    cmp byte [si], 0
    je which_lookup
    xor ax, ax
.argument:
    push ax
    call shell_path_word
    jc .invalid
    push si
    mov si, dx
    call which_lookup
    pop si
    pop dx
    or ax, dx
    cmp byte [si], 0
    jne .argument
    ret
.invalid:
    pop dx
    say command_query_usage
    mov ax, 2
    ret
which_lookup:
%endif
    cmp byte [si], 0
    je .missing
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
    jz .home
    call same
    je .found
    add bx, COMMAND_ENTRY_BYTES
    jmp .search
.found:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(which_query)], 2
    je .builtin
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
    cmp byte [U(which_query)], 1
    jne .builtin_label
    say newline
    jmp ok
.builtin_label:
%endif
    say which_builtin
    jmp ok
.home:
%ifdef CF_COMMAND_OVERLAYS
    mov [U(which_subject)], si
    mov di, si
.scan_path:
    mov al, [di]
    test al, al
    jz .search_path
    cmp al, '/'
    je .explicit
    inc di
    jmp .scan_path
.explicit:
    mov word [U(native_cf_record)], 0
    call native_open_file
    jc .missing
    call exec_lookup_image
    jc .missing
    mov si, [U(which_subject)]
    jmp .located
.search_path:
%endif
    call exec_lookup
    jc .missing
    mov si, [U(exec_lookup_args)]
    call skip_spaces
    cmp byte [si], 0
    jne .missing
    mov si, U(exec_lookup_path)
%ifdef CF_COMMAND_OVERLAYS
.located:
    cmp byte [U(which_query)], 2
    jne .print_path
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
    cmp byte [U(which_query)], 0
    jne .failed
%endif
    say which_missing
.failed:
    mov ax, 1
    ret

which_builtin db ": shell built-in",13,10,0
which_missing db "Command not found",13,10,0
%ifdef CF_COMMAND_OVERLAYS
which_query db 0
which_subject dw 0
which_is db " is ",0
command_query_usage db "usage: command [-v | -V] NAME [ARG ...]",13,10,0
%endif
