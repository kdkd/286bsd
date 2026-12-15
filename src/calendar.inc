; Gregorian dates representable by the on-disk timestamp format.
; BP is the year, SI is the zero-based month, and BX is the day.
; Return days since January 1, 1970 in AX or carry for an invalid date.
    cmp bp, 1970
    jb .invalid
    cmp bp, 2107
    ja .invalid
    cmp si, 11
    ja .invalid
    push di
    mov di, bx
    dec di
    mov ax, bp
    sub ax, 1970
    mov cx, ax
    inc cx
    shr cx, 2
    cmp bp, 2100
    jbe .year_base
    dec cx
.year_base:
    imul ax, ax, 365
    add ax, cx
    call .days_in_year
    mov dx, cx
    sub dx, 365
    xor bx, bx
.month:
    call .days_in_month
    cmp bx, si
    je .day
    add ax, cx
    inc bx
    jmp .month
.day:
    cmp di, cx
    jae .invalid_day
    add ax, di
    pop di
    clc
    ret
.invalid_day:
    pop di
.invalid:
    stc
    ret

; BP is a year from 1970 through 2107.
.days_in_year:
    mov cx, 365
    test bp, 3
    jnz .year_done
    cmp bp, 2100
    je .year_done
    inc cx
.year_done:
    ret

; BX is a zero-based month and DX is 1 in a leap year.
.days_in_month:
    xor cx, cx
    mov cl, [U(.month_days)+bx]
    cmp bx, 1
    jne .month_done
    add cx, dx
.month_done:
    ret

.month_days db 31,28,31,30,31,30,31,31,30,31,30,31
