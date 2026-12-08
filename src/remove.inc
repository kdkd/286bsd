%ifdef CF_COMMAND_OVERLAYS
cmd_rmdir:
    mov ax, U(remove_directory)
    xor bx, bx
    jmp remove_arguments

cmd_rm:
    mov ax, U(remove_file)
    mov bl, 1

remove_arguments:
    mov [U(remove_action)], ax
    mov byte [U(remove_force)], 0
.options:
    cmp byte [si], '-'
    jne .paths
    cmp byte [si+1], ' '
    jbe .paths
    cmp byte [si+2], ' '
    ja .usage
    cmp word [si], '--'
    je .end_options
    test bl, bl
    jz .usage
    cmp word [si], '-f'
    jne .usage
    mov byte [U(remove_force)], 1
    add si, 2
    call skip_spaces
    jmp .options
.end_options:
    add si, 2
    call skip_spaces
.paths:
    cmp byte [si], 0
    jne .spelling
    cmp byte [U(remove_force)], 0
    jne ok
    jmp .usage
.spelling:
    call shell_one_path
    jnc .one
.words:
    push si
.validate:
    xor dx, dx
    xor cx, cx
.byte:
    call shell_arg_byte
    jc .bad_word
    jz .checked
    inc cx
    jmp .byte
.checked:
    jcxz .bad_word
    call skip_spaces
    cmp byte [si], 0
    jne .validate
    pop si
    mov word [U(remove_result)], 0
.word:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call [U(remove_action)]
    pop si
    test ax, ax
    jz .next
    mov [U(remove_result)], ax
.next:
    cmp byte [si], 0
    jne .word
    mov ax, [U(remove_result)]
    ret
.one:
    jmp [U(remove_action)]
.bad_word:
    pop si
.usage:
    say remove_usage
    mov ax, 1
    ret

; Keep the existing whole-path spelling when an unquoted name has spaces.
shell_one_path:
    call shell_path_quoted
    jc .done
    mov di, si
.scan:
    mov al, [di]
    test al, al
    jz .done
    inc di
    cmp al, ' '
    ja .scan
    push si
    call file_kind
    pop si
.done:
    ret

remove_action dw 0
remove_name dw 0
remove_result dw 0
remove_force db 0
remove_usage db "usage: rm [-f] FILE ... or rmdir DIR ...",13,10,0
%else
%define remove_directory cmd_rmdir
%define remove_file cmd_rm
%endif

remove_directory:
    call resolve_path
    jc write_error
%ifdef CF_ROOT
    mov cx, SPOOL_RMDIR
    call spool_directory_edit
    jnc spool_path_result
%endif
    call lookup_ram
    jc write_error
    cmp byte [di+FILE_KIND], FS_DIR
    jne not_directory
    push di
    mov bx, U(files)
.children:
    mov si, bx
    mov di, U(path_buf)
    call match_child
    jnc .nonempty
    add bx, FILE_SIZE
    cmp bx, U(files_end)
    jb .children
    pop di
    call mark_file_changed
    mov byte [di], 0
    jmp ok
.nonempty:
    pop di
    say dir_nonempty
    mov ax, 1
    ret

remove_file:
%ifdef CF_COMMAND_OVERLAYS
    mov [U(remove_name)], si
%endif
    call resolve_path
    jc file_error
%ifdef CF_ROOT
    call spool_stat
    jc .ram
    mov dx, si
    mov cx, 2
    sys SYS_SPOOL_DIRECTORY
    jmp spool_path_result
.ram:
%endif
    call lookup_ram
    jc .program
    cmp byte [di+FILE_KIND], FS_DIR
    je write_error
    call mark_file_changed
    mov byte [di], 0
    jmp ok
.program:
    mov di, U(executable_directory)
    call match_child
    jc .missing
    mov di, U(binary_name)
    call same
    jne .missing
    cmp byte [U(executable_ready)], 0
    je .missing
    mov byte [U(executable_ready)], 0
    jmp ok
.missing:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(remove_force)], 0
    je file_error
    mov si, [U(remove_name)]
    call file_kind
    jnc write_error
    mov si, [U(remove_name)]
    call resolve_path
    jc file_error
    call source_find
    jnc write_error
    jmp ok
%else
    jmp file_error
%endif

%ifndef CF_COMMAND_OVERLAYS
%undef remove_path
%endif
