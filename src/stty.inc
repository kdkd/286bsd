%ifdef CF_COMMAND_OVERLAYS
overlay_tty:
    cmp byte [si], 0
    je .announce
    cmp word [si], '-s'
    jne .usage
    add si, 2
    call skip_spaces
    jne .usage
    call shell_stdin_terminal
    jz ok
    mov ax, 1
    ret
.announce:
    call shell_stdin_terminal
    jz print_session_tty
    say tty_missing
    mov ax, 1
    ret
.usage:
    say tty_usage
    mov ax, 2
    ret

tty_missing db "not a tty",13,10,0
tty_usage db "usage: tty [-s]",13,10,0
%endif

cmd_stty:
    mov di, U(stty_size)
    call same
    je .size
    cmp byte [si], 0
    je .mode
    mov di, U(stty_all)
    call same
    je .mode
    mov di, U(stty_speed)
    call same
    je stty_baud
    mov di, U(stty_speed_prefix)
    call net_prefix
    jc .usage
    jmp stty_baud_arg
.mode:
    sys SYS_TERMSIZE
    push ax
    push dx
    say stty_rows
    pop ax
    call print_number
    say stty_columns
    pop ax
    call print_number
    say stty_term
    call print_term
    say newline
    jmp ok
.size:
    sys SYS_TERMSIZE
    push ax
    mov ax, dx
    call print_number
    call print_space
    pop ax
    call print_number
    say newline
    jmp ok
.usage:
    say stty_usage
    mov ax, 1
    ret

stty_baud_arg:
    mov bx, U(serial_rates)
.rate:
    mov di, [bx]
    test di, di
    jz .bad
    call same
    je .set
    add bx, 4
    jmp .rate
.set:
    mov bx, [bx+2]
    jmp stty_baud_apply
.bad:
    say stty_speed_choices
    mov ax, 1
    ret

stty_baud:
    xor bx, bx
stty_baud_apply:
    sys SYS_SERIAL
    cmp ax, -1
    je .error
    mov bx, U(serial_rates)
.match:
    mov si, [bx]
    test si, si
    jz .unknown
    cmp ax, [bx+2]
    je .print
    add bx, 4
    jmp .match
.print:
    call print
    say stty_baud_suffix
    jmp ok
.unknown:
    say stty_speed_choices
    mov ax, 1
    ret
.error:
    say stty_speed_error
    mov ax, 1
    ret

stty_size db "size",0
stty_all db "-a",0
stty_rows db "rows ",0
stty_columns db "; columns ",0
stty_term db "; echo; icanon; terminal ",0
stty_usage db "usage: stty [size | -a | speed [BAUD]]",13,10,0
stty_speed db "speed",0
stty_speed_prefix db "speed ",0
stty_speed_choices db "stty: use 1200, 2400, 4800, 9600, 19200, 38400, 57600 or 115200",13,10,0
stty_speed_error db "stty: COM1 speed requires the local console and a UART",13,10,0
stty_baud_suffix db " baud (COM1, 8N1)",13,10,0
serial_rates:
    dw U(baud1200),96,U(baud2400),48,U(baud4800),24,U(baud9600),12
    dw U(baud19200),6,U(baud38400),3,U(baud57600),2,U(baud115200),1,0
baud1200 db "1200",0
baud2400 db "2400",0
baud4800 db "4800",0
baud9600 db "9600",0
baud19200 db "19200",0
baud38400 db "38400",0
baud57600 db "57600",0
baud115200 db "115200",0
