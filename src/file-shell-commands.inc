%macro cwd_command_code 0
cmd_pwd:
    say cwd_path
    say newline
    jmp ok

cmd_cd:
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_operand
    jc file_error
    xor dx, dx
    cmp word [si], '-'
    jne .save
    mov si, U(previous_cwd)
    cmp byte [si], 0
    je .unset
    inc dx
.save:
    push dx
    push si
    mov si, U(cwd_path)
    mov di, U(var_input)
    call copy_string
    pop si
    call cd_path
    pop dx
    test ax, ax
    jnz .done
    mov si, U(var_input)
    mov di, U(previous_cwd)
    call copy_string
    test dx, dx
    jnz cmd_pwd
    jmp ok
.unset:
    say cd_oldpwd_error
    mov ax, 1
.done:
    ret
cd_oldpwd_error db "cd: OLDPWD is unset",13,10,0
%endif
cd_path:
    cmp byte [si], 0
    je .home
    cmp word [si], '~'
    jne .resolve
.home:
    call init_home
    jmp ok
.resolve:
    call resolve_path
    jc file_error
    call lookup_directory
    jc not_directory
    mov di, U(cwd_path)
    call copy_string
    jmp ok
%endmacro

%macro line_write_code 0
cmd_append:
    mov dx, 1
    jmp store_line
cmd_write:
    xor dx, dx
store_line:
%ifdef CF_COMMAND_OVERLAYS
    mov [U(file_append)], dx
    call shell_path_raw
    jc .usage
    jz .usage
    mov bx, si
    mov si, dx
    mov [U(file_source)], bx
%else
    call split_argument
    jc .usage
    mov [U(file_source)], bx
    mov [U(file_append)], dx
%endif
%ifdef CF_ROOT
    push si
    call spool_target_path
    pop si
    jnc .spool
%endif
    call update_file
    jc write_error
    xor ax, ax
    cmp word [U(file_append)], 0
    je .offset
    cmp byte [di+FILE_KIND], FS_EXECUTABLE
    je write_error
    mov ax, [di+FILE_LENGTH]
.offset:
    mov si, [U(file_source)]
    xor cx, cx
.measure:
    cmp byte [si], 0
    je .length
    inc si
    inc cx
    jmp .measure
.length:
    mov dx, ax
    add dx, cx
    add dx, 2
    cmp dx, FILE_CAPACITY
    ja write_error
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_TEXT
    mov [di+FILE_LENGTH], dx
    add di, ax
    add di, FILE_DATA
    mov si, [U(file_source)]
    rep movsb
    mov ax, 0x0a0d
    stosw
    xor al, al
    stosb
    jmp ok
%ifdef CF_ROOT
.spool:
    mov si, [U(file_source)]
    mov di, U(root_buffer_a)
    call copy_string
    dec di
    mov ax, 0x0a0d
    stosw
    mov bx, di
    sub bx, U(root_buffer_a)
    mov cx, SPOOL_REPLACE
    add cx, [U(file_append)]
    mov si, U(root_buffer_a)
    call spool_write_buffer
    jmp spool_path_result
%endif
.usage:
    say write_usage
    mov ax, 1
    ret

write_usage db "usage: write or append PATH text",13,10,0
%endmacro
