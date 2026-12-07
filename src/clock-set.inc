; The root console supplies YYMMDDHHMM[.SS] in the same UTC convention
; used by gettimeofday. Validate the whole date before writing the RTC.
proc_setclock:
    test bx, bx
    jnz syscall.invalid
    cmp word [session_user], 1
    jne syscall.invalid
    mov si, [bp+F_DX]
    mov ax, [user_sizes]
    sub ax, 14
    cmp si, ax
    ja syscall.invalid
    mov es, [user_alias]
    mov di, rtc_year
    mov cx, 5
.next:
    call rtc_input_pair
    jc syscall.invalid
    mov [di], al
    inc di
    loop .next
    mov byte [rtc_seconds], 0
    cmp byte [es:si], 0
    je .validate
    cmp byte [es:si], '.'
    jne syscall.invalid
    inc si
    call rtc_input_pair
    jc syscall.invalid
    cmp byte [es:si], 0
    jne syscall.invalid
    mov [rtc_seconds], al
.validate:
    cmp byte [rtc_hours], 23
    ja syscall.invalid
    cmp byte [rtc_minutes], 59
    ja syscall.invalid
    cmp byte [rtc_seconds], 59
    ja syscall.invalid
    mov byte [rtc_mode], 6       ; Parsed fields are binary and 24-hour.
    push bp
    call rtc_days
    pop bp
    jc syscall.invalid
    mov ax, di
    add ax, 4                  ; January 1, 1970 was a Thursday.
    xor dx, dx
    mov cx, 7
    div cx
    inc dl                     ; Sunday is day one in the AT clock.
    mov [rtc_weekday], dl

    mov cx, 128
.wait:
    mov al, 0x0a
    call cmos_read
    test al, 0x80
    jz .ready
    loop .wait
    mov dx, RTC_BUSY
    jmp .finish
.ready:
    mov al, 0x0b
    call cmos_read
    test al, 0x80
    jnz .unavailable
    mov [rtc_mode], al
    mov ah, al
    or ah, 0x80               ; Register B SET holds calendar updates.
    mov al, 0x0b
    call cmos_write
    mov si, rtc_year
    mov cx, 3
    mov ah, 9
.date:
    push ax
    lodsb
    call rtc_write_number
    pop ax
    dec ah
    loop .date

    mov al, [rtc_hours]
    xor dl, dl
    test byte [rtc_mode], 2
    jnz .hour
    cmp al, 12
    jb .twelve
    sub al, 12
    mov dl, 0x80
.twelve:
    test al, al
    jnz .hour
    mov al, 12
.hour:
    call rtc_pack_number
    or al, dl
    mov ah, al
    mov al, 4
    call cmos_write
    mov al, [rtc_minutes]
    mov ah, 2
    call rtc_write_number
    mov al, [rtc_seconds]
    xor ah, ah
    call rtc_write_number
    mov al, [rtc_weekday]
    mov ah, 6
    call rtc_write_number
    mov ah, [rtc_mode]
    mov al, 0x0b
    call cmos_write
    xor dx, dx
    jmp .finish
.unavailable:
    mov dx, -1
.finish:
    mov al, 0x0d
    out 0x70, al
    mov ax, dx
    jmp sys_return

rtc_input_pair:
    es lodsw
    sub ax, 0x3030
    cmp al, 9
    ja .bad
    cmp ah, 9
    ja .bad
    xchg al, ah
    aad
    clc
    ret
.bad:
    stc
    ret

; AL contains the value and AH selects the CMOS register.
rtc_write_number:
    mov bl, ah
    call rtc_pack_number
    mov ah, al
    mov al, bl
    jmp cmos_write

rtc_pack_number:
    test byte [rtc_mode], 4
    jnz .binary
    aam
    shl ah, 4
    or al, ah
.binary:
    ret

cmos_write:
    or al, 0x80
    out 0x70, al
    mov al, ah
    out 0x71, al
    ret
