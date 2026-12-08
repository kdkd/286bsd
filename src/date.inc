cmd_date:
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
.argument:
    cmp byte [si], 0
    je .read
    call shell_path_word
    jc .usage
    mov bx, dx
    cmp word [bx], '-u'
    jne .operand
    cmp byte [bx+2], 0
    jne .operand
    xor bx, bx
    jmp .argument
.operand:
    cmp byte [si], 0
    jne .usage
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
    rtc_read_retry SYS_DATEINFO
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
    mov ax, [U(date_buffer)+5]
    mov [U(date_short)], ax
    mov ax, [U(date_buffer)+2]
    mov [U(date_short)+6], ax
    mov ax, [U(date_buffer)+8]
    mov [U(date_short)+3], ax
    cmp al, '0'
    jne .day
    mov al, ' '
.day:
    mov [U(date_space_day)], ax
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
    cmp al, 's'
    je .epoch
    mov ah, al
    or al, 0x20
    cmp al, 'a'
    je .weekday
    cmp al, 'b'
    je .month
    cmp ah, 'h'
    je .month
    mov al, ah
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
    xor cx, cx
    mov cl, [bx+2]
    test cl, 0x80
    jz .copy_field
    and cl, 0x7f
    mov si, U(date_literals)
.copy_field:
    add si, ax
    rep movsb
    pop si
    jmp .next_byte
.literal:
    stosb
    jmp .next_byte
.weekday:
    push si
    mov si, U(date_weekdays)
    mov cl, [U(date_buffer)+DATE_WEEKDAY]
    jmp .name
.month:
    push si
    mov si, U(date_months)
    mov cl, [U(date_buffer)+DATE_MONTH]
.name:
    xor ch, ch
    jcxz .selected
.skip_name:
    lodsb
    test al, al
    jnz .skip_name
    loop .skip_name
.selected:
    test ah, 0x20
    jz .full_name
    mov cx, 3
    rep movsb
    jmp .name_done
.full_name:
    lodsb
    test al, al
    jz .name_done
    stosb
    jmp .full_name
.name_done:
    pop si
    jmp .next_byte
.epoch:
    push si
    mov ax, [U(date_buffer)+DATE_EPOCH]
    mov dx, [U(date_buffer)+DATE_EPOCH+2]
    xor cx, cx
    mov bx, 10
.divide:
    mov si, ax
    mov ax, dx
    xor dx, dx
    div bx
    push ax
    mov ax, si
    div bx
    pop si
    push dx
    inc cx
    mov dx, si
    or si, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    stosb
    loop .digit
    jmp .name_done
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
date_usage db "usage: date [-u] [+FORMAT | YYMMDDHHMM[.SS]]",13,10,0
date_set_error db "date: could not set RTC",13,10,0
date_fields db 'Y',0,4, 'y',2,2, 'C',0,2, 'm',5,2, 'd',8,2
            db 'H',11,2, 'M',14,2, 'S',17,2, 'F',0,10, 'R',11,5, 'T',11,8
%macro date_literal 3
    db %1, %2-date_literals, 0x80 | %3
%endmacro
    date_literal 'D', date_short, 8
    date_literal 'x', date_short, 8
    date_literal 'e', date_space_day, 2
    date_literal 'Z', date_timezone, 3
    date_literal 'z', date_timezone+3, 5
    date_literal 'n', date_newline, 2
    date_literal 't', date_newline+2, 1
    db 0
date_literals:
date_short db "00/00/00"
date_space_day db " 0"
date_timezone db "UTC+0000"
date_newline db 13,10,9
date_weekdays db "Sunday",0,"Monday",0,"Tuesday",0,"Wednesday",0,"Thursday",0,"Friday",0,"Saturday",0
date_months db "January",0,"February",0,"March",0,"April",0,"May",0,"June",0
            db "July",0,"August",0,"September",0,"October",0,"November",0,"December",0
%else
date_usage db "usage: date",13,10,0
%endif
date_buffer equ root_buffer_a

