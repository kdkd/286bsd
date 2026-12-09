; Keep the configured search path in this shell's arena.
%ifdef CF_COMMAND_OVERLAYS
shell_export_path_value:
%else
cmd_export:
    cmp byte [si], 0
    je env_list_exports
    cmp word [si], 'PA'
    jne .usage
    cmp word [si+2], 'TH'
    jne .usage
    cmp byte [si+4], '='
    jne .usage
    add si, 5
%endif
    mov dx, si
    lea di, [si+EXEC_PATH_BYTES]
    cmp byte [si], 0
    je .store
.directory:
%ifndef CF_COMMAND_OVERLAYS
    cmp byte [si], '/'
    jne .usage
%endif
    xor bx, bx
.scan:
    cmp si, di
    jae .usage
    lodsb
    test al, al
    jz .store
    cmp al, ':'
    je .directory
%ifndef CF_COMMAND_OVERLAYS
    cmp al, ' '
    jbe .usage
%endif
    inc bx
    cmp bx, FILE_NAME-1
    jb .scan
.usage:
    say export_usage
    mov ax, 1
    ret
.store:
    mov si, dx
    mov di, U(exec_path)
    call copy_string
    mov byte [U(exec_path_set)], 1
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
export_usage db "usage: export PATH=dir[:dir]",13,10,0
%else
export_usage db "usage: export PATH=/directory[:/directory]",13,10,0
%endif
