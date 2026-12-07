%ifdef CF_COMMAND_OVERLAYS
; Unquoted paths can still use the remaining command text as one name.
remove_path:
    cmp byte [si], '"'
    je .quoted
    cmp byte [si], 39
    jne resolve_path
.quoted:
    call shell_path_word
    jc .done
    cmp byte [si], 0
    jne .bad
    mov si, dx
    jmp resolve_path
.bad:
    stc
.done:
    ret
%else
%define remove_path resolve_path
%endif

cmd_rmdir:
    call remove_path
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

cmd_rm:
    call remove_path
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
    jc file_error
    mov di, U(binary_name)
    call same
    jne file_error
    cmp byte [U(executable_ready)], 0
    je file_error
    mov byte [U(executable_ready)], 0
    jmp ok

%ifndef CF_COMMAND_OVERLAYS
%undef remove_path
%endif
