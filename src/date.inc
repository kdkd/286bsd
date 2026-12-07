cmd_date:
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
    cmp byte [si], 0
    je .read
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov bx, dx
    cmp byte [bx], '+'
    je .format_option
    mov dx, bx
    rtc_read_retry SYS_SETCLOCK
    test ax, ax
    jnz .set_failed
    xor bx, bx
    jmp .read
.format_option:
    inc bx
.read:
%else
    cmp byte [si], 0
    jne .usage
%endif
    mov dx, U(date_buffer)
%ifdef CF_COMMAND_OVERLAYS
    rtc_read_retry SYS_CLOCK
%else
    sys SYS_CLOCK
%endif
    test ax, ax
    jnz .missing
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    jnz .format
%endif
    say date_buffer
    say newline
    jmp ok
%ifdef CF_COMMAND_OVERLAYS
.set_failed:
    say date_set_error
    mov ax, 1
    ret
.format:
    mov si, bx
    mov di, U(cc_source)
.next_byte:
    lodsb
    test al, al
    jz .show
    cmp al, '%'
    jne .literal
    lodsb
    cmp al, '%'
    je .literal
    mov bx, U(date_fields)
.field:
    cmp byte [bx], 0
    je .usage
    cmp al, [bx]
    je .emit
    add bx, 3
    jmp .field
.emit:
    push si
    xor ax, ax
    mov al, [bx+1]
    mov si, U(date_buffer)
    add si, ax
    xor cx, cx
    mov cl, [bx+2]
    rep movsb
    pop si
    jmp .next_byte
.literal:
    stosb
    jmp .next_byte
.show:
    mov dx, U(cc_source)
    mov cx, di
    sub cx, dx
    call write_span
    say newline
    jmp ok
%endif
.usage:
    say date_usage
    mov ax, 1
    ret
.missing:
    say date_error
    mov ax, 1
    ret

date_error db "date: RTC unavailable",13,10,0
%ifdef CF_COMMAND_OVERLAYS
date_usage db "usage: date [+FORMAT] | date YYMMDDHHMM[.SS]",13,10,0
date_set_error db "date: could not set RTC",13,10,0
date_fields db 'Y',0,4, 'y',2,2, 'm',5,2, 'd',8,2
            db 'H',11,2, 'M',14,2, 'S',17,2, 'F',0,10, 'R',11,5, 'T',11,8, 0
%else
date_usage db "usage: date",13,10,0
%endif
date_buffer equ root_buffer_a

