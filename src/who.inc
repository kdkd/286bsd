cmd_who:
    xor bx, bx
.options:
    call skip_spaces
    cmp byte [si], 0
    je .print
    cmp byte [si], '-'
    jne .words
    inc si
    cmp byte [si], ' '
    jbe .usage
.flag:
    mov al, [si]
    cmp al, ' '
    jbe .options
    inc si
    cmp al, 'H'
    jne .mine
    or bx, WHO_HEADER
    jmp .flag
.mine:
    cmp al, 'm'
    jne .usage
    or bx, WHO_CURRENT
    jmp .flag
.words:
    cmp word [si], 'am'
    jne .usage
    add si, 2
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    lodsb
    or al, 0x20
    cmp al, 'i'
    jne .usage
    call skip_spaces
    cmp byte [si], 0
    jne .usage
    or bx, WHO_CURRENT
.print:
    push bx
    test bx, WHO_HEADER
    jz .selection
    say who_header
.selection:
    pop bx
    mov di, -1
    test bx, WHO_CURRENT
    jnz .row
    xor di, di
.row:
    push di
    mov bx, di
    sys SYS_WHO
    test ax, ax
    jle .next
    mov [U(who_date)], cx
    mov [U(who_time)], dx
    mov [U(who_uptime)], si
    push di
    mov bx, ax
    shl bx, 3
    mov si, [U(account_table)+bx]
    call print
    mov al, 9
    call print_char
    pop ax
    shr ax, 1
    call print_tty_name
    mov al, 9
    call print_char
    call who_print_stamp
.next:
    pop di
    test di, di
    js .done
    add di, 2
    cmp di, 2*TTY_COUNT
    jb .row
.done:
    jmp ok
.usage:
    say who_usage
    mov ax, 1
    ret

who_usage db "usage: who [-Hm] [am i]",13,10,0
who_header db "USER",9,"TTY",9,"LOGIN (UTC)",13,10,0
who_since db "s after boot",13,10,0
who_date dw 0
who_time dw 0
who_uptime dw 0

who_print_stamp:
    mov ax, [U(who_date)]
    test ax, ax
    jz .uptime
    shr ax, 9
    add ax, 1980
    call print_number
    mov al, '-'
    call print_char
    mov ax, [U(who_date)]
    shr ax, 5
    and ax, 15
    call who_pair
    mov al, '-'
    call print_char
    mov ax, [U(who_date)]
    and ax, 31
    call who_pair
    call print_space
    mov ax, [U(who_time)]
    shr ax, 11
    call who_pair
    mov al, ':'
    call print_char
    mov ax, [U(who_time)]
    shr ax, 5
    and ax, 63
    call who_pair
    mov si, U(newline)
    jmp print
.uptime:
    mov ax, [U(who_uptime)]
    call print_number
    mov si, U(who_since)
    jmp print

who_pair:
    push ax
    cmp ax, 10
    jae .number
    mov al, '0'
    call print_char
.number:
    pop ax
    jmp print_number
