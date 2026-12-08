%macro rtc_read_fields 0
    mov al, 0x0b
    call cmos_read
    mov [rtc_mode], al
    xor al, al
    call cmos_read
    mov [rtc_seconds], al
    mov al, 2
    call cmos_read
    mov [rtc_minutes], al
    mov al, 4
    call cmos_read
    mov [rtc_hours], al
    mov al, 7
    call cmos_read
    mov [rtc_day], al
    mov al, 8
    call cmos_read
    mov [rtc_month], al
    mov al, 9
    call cmos_read
    mov [rtc_year], al
    xor al, al
    call cmos_read
%endmacro

%macro rtc_hour_value 0
    mov al, [rtc_hours]
    test byte [rtc_mode], 2
    jnz %%hour24
    mov dl, al
    and al, 0x7f
    call rtc_decode
    cmp al, 12
    jne %%meridiem
    xor al, al
%%meridiem:
    test dl, 0x80
    jz %%done
    add al, 12
    jmp %%done
%%hour24:
    call rtc_decode
%%done:
%endmacro

proc_clock:
%ifdef CF_COMMAND_OVERLAYS
    mov cx, DATE_TEXT_BYTES
    cmp word [bp+F_AX], SYS_DATEINFO
    jne .check_span
    mov cx, DATE_INFO_BYTES
.check_span:
    call vfs_user_span
    jc syscall.invalid
    call rtc_snapshot
    jc sys_return
%else
    mov di, [bp+F_DX]
    mov ax, [user_sizes+bx]
    sub ax, DATE_TEXT_BYTES
    cmp di, ax
    ja syscall.invalid
    mov es, [user_alias+bx]
    mov cx, 5
.retry:
    mov al, 0x0a
    call cmos_read
    test al, 0x80
    jnz .again
    rtc_read_fields
    cmp al, [rtc_seconds]
    jne .again
    cmp al, 0x59
    ja .bad
    jmp .format
.again:
    loop .retry
.bad:
    mov al, 0x0d
    out 0x70, al
    jmp syscall.invalid
.format:
    mov al, 0x0d
    out 0x70, al
%endif
    mov al, [rtc_year]
    call rtc_decode
    mov dx, 0x3032             ; "20"; the AT convention uses 1980 as pivot
    cmp al, 80
    jb .prefix
    mov dx, 0x3931             ; "19"
.prefix:
    xchg ax, dx
    stosw
    mov al, dl
    call rtc_pair
    mov al, '-'
    stosb
    mov al, [rtc_month]
    call rtc_component
    mov al, '-'
    stosb
    mov al, [rtc_day]
    call rtc_component
    mov al, ' '
    stosb
%ifdef CF_COMMAND_OVERLAYS
    call rtc_hour
%else
    rtc_hour_value
%endif
    call rtc_pair
    mov al, ':'
    stosb
    mov al, [rtc_minutes]
    call rtc_component
    mov al, ':'
    stosb
    mov al, [rtc_seconds]
    call rtc_component
    xor ax, ax
    stosb
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_AX], SYS_DATEINFO
    jne .done
    push di
    push bp
    call rtc_days
    jc proc_gettimeofday.failed
    push di
    call rtc_epoch_days
    pop cx
    jc proc_gettimeofday.failed
    pop bp
    pop di
    stosw
    mov ax, dx
    stosw
    mov ax, cx
    add ax, 4                  ; January 1, 1970 was Thursday.
    xor dx, dx
    mov cx, 7
    div cx
    mov al, dl
    stosb
    mov al, [rtc_month]
    call rtc_decode
    dec al
    stosb
    xor ax, ax
.done:
%endif
    jmp sys_return

%ifdef CF_COMMAND_OVERLAYS
; Wait briefly for a safe read window and reject a sample that spans an update.
; Allow the RTC to finish an update on fast hosts as well as on ISA hardware.
; Keep the poll count bounded in case update-in-progress stays set.
rtc_snapshot:
    mov cx, 5
.retry:
    push cx
    mov cx, 8192
.wait:
    mov al, 0x0a
    call cmos_read
    test al, 0x80
    jz .sample
    loop .wait
    pop cx
    jmp .busy
.sample:
    pop cx
    rtc_read_fields
    cmp al, [rtc_seconds]
    jne .again
    mov al, 0x0a
    call cmos_read
    test al, 0x80
    jnz .again
    cmp byte [rtc_seconds], 0x59
    ja .bad
    clc
    jmp .restore
.again:
    loop .retry
.busy:
    mov ax, RTC_BUSY
    stc
    jmp .restore
.bad:
    mov ax, -1
    stc
.restore:
    push ax
    mov al, 0x0d
    out 0x70, al
    pop ax
    ret

rtc_hour:
    rtc_hour_value
    ret
%endif

%unmacro rtc_read_fields 0
%unmacro rtc_hour_value 0

cmos_read:
    or al, 0x80
    out 0x70, al
    in al, 0x71
    ret

rtc_component:
    call rtc_decode
rtc_pair:
    aam
    xchg al, ah
    add ax, 0x3030
    stosw
    ret

rtc_decode:
    test byte [rtc_mode], 4
    jnz .done
    mov ah, al
    and al, 15
    shr ah, 4
    and ah, 15
    mov bl, al
    mov al, ah
    mov ah, 10
    mul ah
    add al, bl
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
proc_gettimeofday:
    cmp word [bp+F_BX], 0
    jne syscall.invalid
    cmp word [bp+F_DX], 0
    je syscall.invalid
    mov cx, 8
    call vfs_user_span
    jc syscall.invalid
    push di
    push bp
    call rtc_snapshot
    jc .return_error
    call rtc_epoch
    jc .failed
    pop bp
    pop di
    stosw
    mov ax, dx
    stosw
    xor ax, ax
    stosw                       ; the RTC has one-second resolution
    stosw
    jmp sys_return
.failed:
    mov ax, -1
.return_error:
    pop bp
    pop di
    jmp sys_return

; Return validated UTC calendar fields as seven unsigned bytes.
proc_rtcget:
    cmp word [bp+F_DX], 0
    je syscall.invalid
    mov cx, 7
    call vfs_user_span
    jc syscall.invalid
    push di
    push bp
    call rtc_snapshot
    jc proc_gettimeofday.return_error
    call rtc_days
    jc proc_gettimeofday.failed
    lea ax, [di+4]              ; January 1, 1970 was Thursday
    xor dx, dx
    mov cx, 7
    div cx
    push dx
    call rtc_hour
    cmp al, 23
    ja .bad_time
    mov dh, al
    mov al, [rtc_minutes]
    call rtc_decode
    cmp al, 59
    ja .bad_time
    mov dl, al
    mov al, [rtc_seconds]
    call rtc_decode
    cmp al, 59
    ja .bad_time
    pop cx
    mov bx, bp
    add bl, 70                  ; year relative to 1900
    mov ch, bl
    pop bp
    pop di
    stosb
    mov ax, dx
    stosw
    mov al, [rtc_day]
    call rtc_decode
    stosb
    mov al, [rtc_month]
    call rtc_decode
    stosb
    mov ax, cx
    stosw
    xor ax, ax
    jmp sys_return
.bad_time:
    pop dx
    jmp proc_gettimeofday.failed

; Convert 1980 through 2079 to unsigned seconds since 1970 in DX:AX.
rtc_epoch:
    call rtc_days
    jc rtc_epoch_days.invalid
rtc_epoch_days:
    call rtc_hour
    cmp al, 23
    ja .invalid
    xor ah, ah
    mov si, ax
    mov ax, di
    mov cx, 24
    mul cx
    add ax, si
    adc dx, 0
    mov cl, [rtc_minutes]
    call rtc_epoch_step
    jc .invalid
    mov cl, [rtc_seconds]
    jmp rtc_epoch_step
.invalid:
    stc
    ret

; Validate the RTC date and return days since January 1, 1970 in DI.
rtc_days:
    mov al, [rtc_year]
    call rtc_decode
    xor ah, ah
    cmp ax, 99
    ja .invalid
    cmp ax, 80
    jae .year
    add ax, 100
.year:
    sub ax, 70
    mov bp, ax
    mov dx, ax
    inc dx
    shr dx, 2                   ; count leap years before this year
    imul ax, ax, 365
    add ax, dx
    mov di, ax

    mov al, [rtc_month]
    call rtc_decode
    xor ah, ah
    dec ax
    cmp ax, 11
    ja .invalid
    shl ax, 1
    mov si, ax
    mov cx, [rtc_month_days+si+2]
    sub cx, [rtc_month_days+si]
    add di, [rtc_month_days+si]
    mov ax, bp
    and ax, 3
    cmp ax, 2                   ; 1970 is two years after a leap year
    jne .day
    cmp si, 2
    jb .day
    je .february
    inc di
    jmp .day
.february:
    inc cx
.day:
    mov al, [rtc_day]
    call rtc_decode
    xor ah, ah
    test ax, ax
    jz .invalid
    cmp ax, cx
    ja .invalid
    dec ax
    add di, ax
    clc
    ret
.invalid:
    stc
    ret

; Multiply DX:AX by 60 and add the RTC component in CL.
rtc_epoch_step:
    push ax
    push dx
    mov al, cl
    call rtc_decode
    xor ah, ah
    mov di, ax
    pop dx
    pop ax
    cmp di, 59
    ja .invalid
    mov bx, dx
    imul bx, bx, 60
    mov cx, 60
    mul cx
    add dx, bx
    add ax, di
    adc dx, 0
    clc
    ret
.invalid:
    stc
    ret

rtc_month_days dw 0,31,59,90,120,151,181,212,243,273,304,334,365
%endif

%macro rtc_bss 0
rtc_mode resb 1
rtc_year resb 1
rtc_month resb 1
rtc_day resb 1
rtc_hours resb 1
rtc_minutes resb 1
rtc_seconds resb 1
%endmacro
