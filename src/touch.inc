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
    cmp word [si], '-t'
    je .explicit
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
.stamp:
    mov [U(touch_reference_date)], dx
    mov [U(touch_reference_time)], ax
    jmp .options
.reference_error:
    say touch_no_mtime
    mov ax, 1
    ret
.explicit:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc touch_one.usage
    push si
    mov si, dx
    call touch_parse_time
    pop si
    jnc .stamp
    say touch_bad_time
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

; SI points to [[CC]YY]MMDDhhmm[.SS]. Return packed time in AX, date in DX.
touch_parse_time:
    mov di, si
.digit:
    mov al, [di]
    sub al, '0'
    cmp al, 9
    ja .length
    inc di
    jmp .digit
.length:
    sub di, si
    cmp di, 8
    je .current_year
    cmp di, 10
    je .short_year
    cmp di, 12
    jne .bad
    call touch_time_pair
    imul bx, ax, byte 100
    call touch_time_pair
    add bx, ax
    jmp .year
.short_year:
    call touch_time_pair
    mov bx, 1900
    cmp ax, 69
    jae .add_year
    mov bx, 2000
.add_year:
    add bx, ax
    jmp .year
.current_year:
    push si
    mov dx, U(root_buffer_a)
    rtc_read_retry SYS_CLOCK
    test ax, ax
    jnz .no_year
    mov si, U(root_buffer_a)
    call touch_time_pair
    imul bx, ax, byte 100
    call touch_time_pair
    add bx, ax
    pop si
.year:
    sub bx, 1980
    cmp bx, 127
    ja .bad
    call touch_time_pair
    dec ax
    cmp ax, 11
    ja .bad
    mov di, ax
    mov cl, [U(touch_month_days)+di]
    cmp di, 1
    jne .pack_month
    test bl, 3
    jnz .pack_month
    cmp bx, 2100-1980
    je .pack_month
    inc cl
.pack_month:
    shl bx, 9
    inc ax
    shl ax, 5
    or bx, ax
    call touch_time_pair
    test al, al
    jz .bad
    cmp al, cl
    ja .bad
    or bx, ax
    call touch_time_pair
    cmp al, 23
    ja .bad
    shl ax, 11
    mov di, ax
    call touch_time_pair
    cmp al, 59
    ja .bad
    shl ax, 5
    or di, ax
    xor ax, ax
    cmp byte [si], 0
    je .done
    cmp byte [si], '.'
    jne .bad
    inc si
    call touch_time_pair
    jc .bad
    cmp al, 59
    ja .bad
    cmp byte [si], 0
    jne .bad
    shr ax, 1
.done:
    or ax, di
    mov dx, bx
    ret
.no_year:
    pop si
.bad:
    stc
    ret

touch_time_pair:
    lodsw
    sub ax, 0x3030
    cmp al, 9
    ja .bad
    cmp ah, 9
    ja .bad
    xchg al, ah
    aad
    clc
    ret
.bad:
    stc
    ret

touch_month_days db 31,28,31,30,31,30,31,31,30,31,30,31
touch_usage db "usage: touch [-c] [-r FILE | -t [[CC]YY]MMDDhhmm[.SS]] PATH ...",13,10,0
touch_no_mtime db "touch: reference file has no modification time",13,10,0
touch_bad_time db "touch: invalid timestamp",13,10,0
touch_reference_date dw 0
touch_reference_time dw 0
touch_operation dw 0
touch_status db 0
%else
touch_usage db "usage: touch PATH",13,10,0
%endif
