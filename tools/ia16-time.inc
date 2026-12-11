; The RTC and process environment use UTC.
section .text.time progbits alloc exec nowrite align=1
global time
time:
    push bp
    mov bp, sp
    push bx
    sub sp, 8                  ; struct timeval
    lea ax, [bp-10]
    push byte 0
    push ax
    call gettimeofday
    test ax, ax
    jnz .failed
    mov ax, [bp-10]
    mov dx, [bp-8]
    mov bx, [bp+4]
    test bx, bx
    jz .return
    mov [bx], ax
    mov [bx+2], dx
.return:
    add sp, 12
    pop bx
    pop bp
    ret
.failed:
    mov ax, -1
    mov dx, ax
    jmp .return

section .text.gmtime progbits alloc exec nowrite align=1
global gmtime, localtime
gmtime:
localtime:
    push bp
    mov bp, sp
    push word ia16_tm
    push word [bp+4]
    call gmtime_r
    leave
    ret

section .text.gmtime_r progbits alloc exec nowrite align=1
global gmtime_r, localtime_r
gmtime_r:
localtime_r:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    mov si, [bp+4]
    mov di, [bp+6]
    xor ax, ax
    test si, si
    jz .return
    test di, di
    jz .return

    mov ax, [si]
    mov dx, [si+2]
    mov cx, 60
    call .div_long
    mov [di], bx               ; tm_sec
    call .div_long
    mov [di+2], bx             ; tm_min
    mov cx, 24
    call .div_long
    mov [di+4], bx             ; tm_hour
    mov si, ax                 ; Days since 1970, at most 49710.
    add ax, 4                  ; The epoch began on Thursday.
    xor dx, dx
    mov cx, 7
    div cx
    mov [di+12], dx            ; tm_wday

    mov bx, 70
.year:
    xor dx, dx
    test bl, 3
    jnz .year_length
    cmp bx, 200                ; 2100 is the only non-leap century in range.
    je .year_length
    inc dx
.year_length:
    mov cx, 365
    add cx, dx
    cmp si, cx
    jb .year_found
    sub si, cx
    inc bx
    jmp .year
.year_found:
    mov [di+10], bx            ; tm_year
    mov [di+14], si            ; tm_yday
    xor bx, bx
.month:
    xor ax, ax
    mov al, [ia16_month_days+bx]
    cmp bx, 1
    jne .month_length
    add ax, dx
.month_length:
    cmp si, ax
    jb .month_found
    sub si, ax
    inc bx
    jmp .month
.month_found:
    inc si
    mov [di+6], si             ; tm_mday
    mov [di+8], bx             ; tm_mon
    xor ax, ax
    mov [di+16], ax            ; tm_isdst
    mov [di+18], ax            ; tm_gmtoff
    mov [di+20], ax
    mov word [di+22], ia16_utc  ; tm_zone
    mov ax, di
.return:
    pop di
    pop si
    pop bx
    pop bp
    ret

; Divide DX:AX by CX. Return the quotient in DX:AX and remainder in BX.
.div_long:
    mov bx, ax
    mov ax, dx
    xor dx, dx
    div cx
    xchg ax, bx
    div cx
    xchg dx, bx
    ret

section .rodata.ia16_utc progbits alloc noexec nowrite align=1
ia16_utc db 'UTC',0
ia16_month_days db 31,28,31,30,31,30,31,31,30,31,30,31

section .bss.ia16_tm nobits alloc noexec write align=2
ia16_tm resb 24
