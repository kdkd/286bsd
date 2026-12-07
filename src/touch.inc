cmd_touch:
    cmp byte [si], 0
    je .usage
    call resolve_path
    jc file_error
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    mov cx, SPOOL_TOUCH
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
    call new_record
    jc write_error
    jmp ok
.usage:
    say touch_usage
    mov ax, 1
    ret

touch_usage db "usage: touch PATH",13,10,0
