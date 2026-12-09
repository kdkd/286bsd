; SS:SI points at the ending sample, the command status and flags, and
; the initial sample. Each sample has hundredths, seconds low and high.
; A negative CX requests usage instead.
overlay_time_report:
    test cx, cx
    js .usage
    mov ax, [ss:si+2]
    mov dx, [ss:si+4]
    sub cx, [ss:si+10]
    sbb ax, [ss:si+12]
    sbb dx, [ss:si+14]
    test cx, cx
    jns .fraction
    add cx, 100
.fraction:
    push ax
    mov ax, cx
    aam
    add ax, 0x3030
    xchg al, ah
    mov [U(time_fraction)], ax
    pop ax
    mov si, U(time_dot)
    mov bx, 10
.digit:
    xchg ax, dx
    mov cx, dx
    xor dx, dx
    div bx
    mov di, ax
    mov ax, cx
    div bx
    dec si
    add dl, '0'
    mov [si], dl
    mov dx, di
    or di, ax
    jnz .digit
    mov word [si-5], 're'
    mov word [si-3], 'al'
    mov byte [si-1], ' '
    lea dx, [si-5]
    mov cx, U(time_line_end)
    sub cx, dx
    jmp write_stderr_span
.usage:
    mov dx, U(time_usage)
    mov cx, time_usage_end-time_usage
    call write_stderr_span
    mov ax, 2
    ret

time_usage db "usage: time command",13,10
time_usage_end:
    times 15 db 0              ; "real " and up to ten decimal digits
time_dot db '.'
time_fraction db '00',13,10
time_line_end:
