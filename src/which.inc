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
    cmp word [si], '-v'
    jne .usage
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    mov al, 1
    jmp which_lookup
.usage:
    say command_query_usage
    mov ax, 2
    ret
%endif

cmd_which:
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
which_lookup:
    mov [U(which_query)], al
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
    cmp byte [U(which_query)], 0
    je .builtin_label
    say newline
    jmp ok
.builtin_label:
%endif
    say which_builtin
    jmp ok
.home:
    call exec_lookup
    jc .missing
    mov si, [U(exec_lookup_args)]
    call skip_spaces
    cmp byte [si], 0
    jne .missing
    say exec_lookup_path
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
command_query_usage db "usage: command [-v] NAME [ARG ...]",13,10,0
%endif
