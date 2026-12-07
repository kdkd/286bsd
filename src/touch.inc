cmd_touch:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(touch_operation)], SPOOL_TOUCH
    mov byte [U(touch_status)], 0
.options:
    cmp byte [si], '-'
    jne .path
    cmp byte [si+2], ' '
    ja touch_one.usage
    cmp word [si], '--'
    je .end_options
    cmp word [si], '-c'
    jne touch_one.usage
    mov word [U(touch_operation)], SPOOL_TOUCH_EXISTING
    add si, 2
    call skip_spaces
    jmp .options
.end_options:
    add si, 2
    call skip_spaces
.path:
    call shell_path_word
    jc touch_one.usage
    push si
    mov si, dx
    call touch_one
    pop si
    test ax, ax
    jz .more
    mov byte [U(touch_status)], 1
.more:
    cmp byte [si], 0
    jne .path
    xor ax, ax
    mov al, [U(touch_status)]
    ret
%endif
touch_one:
    cmp byte [si], 0
    je .usage
    call resolve_path
    jc file_error
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [U(touch_operation)]
    call spool_directory_edit
    jnc spool_path_result
    call spool_stat
    jnc ok
%else
    call spool_stat
    jnc ok
    push si
    call spool_child_path
    pop si
    jc .ram
    xor bx, bx
    xor si, si
    mov cx, SPOOL_APPEND
    call spool_write_buffer
    jmp spool_path_result
.ram:
%endif
%endif
    call lookup_ram
    jnc ok
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(touch_operation)], SPOOL_TOUCH_EXISTING
    jne .create
    call file_kind
    jc ok
    jmp write_error
.create:
%endif
    call new_record
    jc write_error
    jmp ok
.usage:
    say touch_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
touch_usage db "usage: touch [-c] PATH ...",13,10,0
touch_operation dw 0
touch_status db 0
%else
touch_usage db "usage: touch PATH",13,10,0
%endif
