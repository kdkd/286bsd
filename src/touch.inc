cmd_touch:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(touch_operation)], SPOOL_TOUCH
    mov word [U(touch_reference_date)], 0
    mov byte [U(touch_status)], 0
.options:
    cmp byte [si], '-'
    jne .path
    cmp byte [si+2], ' '
    ja touch_one.usage
    cmp word [si], '--'
    je .end_options
    cmp word [si], '-r'
    je .reference
    cmp word [si], '-c'
    jne touch_one.usage
    mov word [U(touch_operation)], SPOOL_TOUCH_EXISTING
    add si, 2
    call skip_spaces
    jmp .options
.reference:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc touch_one.usage
    push si
    mov si, dx
    call file_mtime
    pop si
    jc .reference_error
    mov [U(touch_reference_date)], dx
    mov [U(touch_reference_time)], ax
    jmp .options
.reference_error:
    say touch_no_mtime
    mov ax, 1
    ret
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
    cmp word [U(touch_reference_date)], 0
    jne touch_reference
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
touch_reference:
    push si
    call spool_child_path
    pop si
    jc .outside
    mov cx, SPOOL_TOUCH_REFERENCE
    cmp word [U(touch_operation)], SPOOL_TOUCH_EXISTING
    jne .update
    inc cx
.update:
    mov dx, si
    mov si, [U(touch_reference_time)]
    mov di, [U(touch_reference_date)]
    sys SYS_SPOOL_DIRECTORY
    jmp spool_path_result
.outside:
    cmp word [U(touch_operation)], SPOOL_TOUCH_EXISTING
    jne write_error
    call file_kind
    jc ok
    jmp write_error

touch_usage db "usage: touch [-c] [-r FILE] PATH ...",13,10,0
touch_no_mtime db "touch: reference file has no modification time",13,10,0
touch_reference_date dw 0
touch_reference_time dw 0
touch_operation dw 0
touch_status db 0
%else
touch_usage db "usage: touch PATH",13,10,0
%endif
