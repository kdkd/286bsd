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
    mov dx, di
    call who_print_terminal
    call who_print_stamp
    say newline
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
who_since db "s after boot",0
who_date dw 0
who_time dw 0
who_uptime dw 0

; AX is the account index, DX the byte offset in the terminal table.
who_print_terminal:
    push dx
    shl ax, 3
    mov bx, ax
    mov si, [U(account_table)+bx]
    call print
    mov al, 9
    call print_char
    pop ax
    shr ax, 1
    call print_tty_name
    mov al, 9
    jmp print_char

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
    jmp who_pair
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

cmd_last:
    mov cx, LOGIN_HISTORY_COUNT
    cmp word [si], '-n'
    jne .users
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call asm_number
    jc .usage
    push ax
    call skip_spaces
    pop cx
.users:
    mov byte [U(last_users)], -1
    cmp byte [si], 0
    je .print
    push cx
    call last_select_users
    pop cx
    jc .usage
.print:
    push cx
    say last_header
    pop cx
    xor di, di
.next:
    jcxz .done
    mov bx, di
    mov dx, U(last_record)
    sys SYS_LAST
    test ax, ax
    jle .done
    inc di
    push cx
    mov cx, [U(last_record)]
    mov bl, 1
    shl bl, cl
    test [U(last_users)], bl
    jz .skip
    push ax
    mov ax, cx
    mov dx, [U(last_record)+2]
    call who_print_terminal
    mov ax, [U(last_record)+4]
    mov si, U(last_record)+LOGIN_HISTORY_BYTES
    call last_print_stamp
    say last_separator
    pop ax
    mov si, U(last_online)
    cmp ax, LOGIN_HISTORY_ACTIVE
    je .finish
    mov si, U(last_previous_boot)
    cmp ax, LOGIN_HISTORY_REBOOTED
    je .finish
    mov ax, [U(last_record)+6]
    mov si, U(last_record)+LOGIN_HISTORY_BYTES+4
    call last_print_stamp
    mov si, U(newline)
.finish:
    call print
    pop cx
    dec cx
    jmp .next
.skip:
    pop cx
    jmp .next
.done:
    jmp ok
.usage:
    say last_usage
    mov ax, 1
    ret

last_select_users:
    mov byte [U(last_users)], 0
.operand:
    cmp byte [si], '-'
    je asm_invalid
    call shell_path_word
    jc .done
    push si
    mov si, dx
    mov bx, U(account_table)+8
    mov cl, 1
.account:
    mov di, [bx]
    call same
    je .found
    add bx, 8
    inc cl
    cmp bx, U(account_table_end)
    jb .account
    jmp .next
.found:
    mov al, 1
    shl al, cl
    or [U(last_users)], al
.next:
    pop si
    cmp byte [si], 0
    jne .operand
.done:
    ret

last_print_stamp:
    mov [U(who_uptime)], ax
    lodsw
    mov [U(who_date)], ax
    lodsw
    mov [U(who_time)], ax
    jmp who_print_stamp

last_usage db "usage: last [-n NUMBER] [USER ...]",13,10,0
last_header db "USER",9,"TTY",9,"LOGIN - LOGOUT (UTC)",13,10,0
last_separator db " - ",0
last_online db "still logged in",13,10,0
last_previous_boot db "previous boot",13,10,0
last_users db 0
last_record times LOGIN_HISTORY_BYTES+LOGIN_STAMP_BYTES db 0
