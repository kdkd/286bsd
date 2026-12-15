overlay_uptime:
    call uptime_header
    jmp ok

uptime_header:
    pusha
    mov bx, W_SUMMARY
    mov dx, U(uptime_sample)
    sys SYS_W
    test ax, ax
    js .done
    push ax
    mov dx, U(uptime_clock)
    sys SYS_CLOCK
    test ax, ax
    jnz .elapsed
    mov dx, U(uptime_clock)+11
    mov bx, 5
    call write_bytes
    call print_space
.elapsed:
    say uptime_prefix
    call uptime_duration
    pop ax
    cmp ax, 1
    pushf
    call print_number
    popf
    jne .users
    say uptime_user
    jmp .load
.users:
    say uptime_users
.load:
    say uptime_load_label
    xor di, di
.average:
    call print_space
    mov ax, [U(uptime_sample)+4+di]
    mov bx, 100
    mul bx
    add ax, LOAD_SCALE/2
    adc dx, 0
    div word [U(uptime_load_scale)]
    xor dx, dx
    div bx
    push dx
    call print_number
    mov al, '.'
    call print_char
    pop ax
    call uptime_pair
    add di, 2
    cmp di, 6
    jb .average
    say newline
.done:
    popa
    ret

uptime_duration:
    mov bx, 3600
    xor dx, dx
    mov ax, [U(uptime_sample)+2]
    div bx
    mov si, ax
    mov ax, [U(uptime_sample)]
    div bx                     ; SI:AX hours, DX seconds within the hour.
    push dx
    mov dx, si
    mov bx, 24
    div bx                     ; The day count fits in 16 bits.
    push dx
    test ax, ax
    jz .hours
    cmp ax, 1
    pushf
    call print_number
    say uptime_day
    popf
    je .days_done
    mov al, 's'
    call print_char
.days_done:
    say uptime_comma
.hours:
    pop ax
    call print_number
    mov al, ':'
    call print_char
    pop ax
    mov bl, 60
    div bl
    call uptime_pair
    say uptime_comma
    ret

uptime_pair:
    aam
    add ax, 0x3030
    push ax
    mov al, ah
    call print_char
    pop ax
    jmp print_char

uptime_prefix db "up ",0
uptime_day db " day",0
uptime_comma db ", ",0
uptime_user db " user",0
uptime_users db " users",0
uptime_load_label db ", load averages:",0
uptime_load_scale dw LOAD_SCALE
uptime_sample times W_SUMMARY_BYTES db 0
uptime_clock times DATE_TEXT_BYTES db 0
