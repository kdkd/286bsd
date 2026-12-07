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
