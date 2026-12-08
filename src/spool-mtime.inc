; Each directory bank carries one FAT-format time and date per record.
; Zero describes an older file whose modification time was never stored.
spool_mtime_address:
    mov di, bx
    and di, 511
    shr di, 4
    mov ax, bx
    and ax, -512
    add di, ax
    add di, SPOOL_STORE+SPOOL_HEADER_MTIME-4
    ret

spool_read_mtime:
    call spool_mtime_address
    mov ax, [es:di]
    mov dx, [es:di+2]
    ret

; Reference timestamps are packed time in F_SI and date in F_DI.
spool_validate_reference:
    mov ax, [bp+F_DI]
    test al, 31
    jz .invalid
    shr ax, 5
    and al, 15
    dec al
    cmp al, 11
    ja .invalid
    mov ax, [bp+F_SI]
    mov dx, ax
    and al, 31
    cmp al, 29
    ja .invalid
    shr ax, 5
    and al, 63
    cmp al, 59
    ja .invalid
    shr dx, 11
    cmp dx, 23
    ja .invalid
    clc
    ret
.invalid:
    stc
    ret

; AX and DX contain a validated timestamp.
spool_commit_reference_mtime:
    pusha
    push ax
    call spool_mtime_address
    pop ax
    push word [es:di]
    push word [es:di+2]
    jmp spool_commit_mtime.compare

; SI is zero for an optional commit, one for a changed length, or two
; for a new record. A failed bank write restores its live timestamp.
spool_commit_mtime:
    pusha
    call spool_mtime_address
    push word [es:di]
    push word [es:di+2]
    call spool_clock_stamp
    jnc .compare
    cmp si, 2
    jne .force
    xor ax, ax
    xor dx, dx
.compare:
    cmp ax, [es:di]
    jne .update
    cmp dx, [es:di+2]
    je .force
.update:
    mov [es:di], ax
    mov [es:di+2], dx
    jmp .commit
.force:
    test si, si
    jz .unchanged
.commit:
    call spool_commit
    jc .restore
.unchanged:
    add sp, 4
    popa
    clc
    ret
.restore:
    pop word [es:di+2]
    pop word [es:di]
    popa
    stc
    ret

; Return the validated UTC date and two-second time from the AT clock.
spool_clock_stamp:
    push bp
    push bx
    push cx
    push di
    push si
    call rtc_snapshot
    jc .done
    call rtc_days
    jc .done
    mov di, bp
    sub di, 10
    shl di, 9
    mov al, [rtc_month]
    call rtc_decode
    xor ah, ah
    shl ax, 5
    or di, ax
    mov al, [rtc_day]
    call rtc_decode
    xor ah, ah
    or di, ax
    call rtc_hour
    cmp al, 23
    ja .invalid
    xor ah, ah
    shl ax, 11
    mov cx, ax
    mov al, [rtc_minutes]
    call rtc_decode
    cmp al, 59
    ja .invalid
    xor ah, ah
    shl ax, 5
    or cx, ax
    mov al, [rtc_seconds]
    call rtc_decode
    cmp al, 59
    ja .invalid
    xor ah, ah
    shr ax, 1
    or ax, cx
    mov dx, di
    clc
    jmp .done
.invalid:
    stc
.done:
    pop si
    pop di
    pop cx
    pop bx
    pop bp
    ret
