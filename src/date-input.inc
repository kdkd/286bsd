; Parse a calendar operand without accessing the hardware clock.
date_parse_preview:
    xor ax, ax
    mov di, U(date_calendar_year)
    mov cx, (date_calendar_end-date_calendar_year)/2
    rep stosw
    mov di, [U(date_input_format)]
    test di, di
    jnz .custom
    mov bx, si
.scan:
    mov al, [bx]
    sub al, '0'
    cmp al, 9
    ja .length
    inc bx
    jmp .scan
.length:
    sub bx, si
    mov di, U(date_input_compact)
    cmp bx, 10
    je .numeric
    mov di, U(date_input_full)
    cmp bx, 12
    jne .invalid
.numeric:
    call date_input_pattern
    jc .invalid
    cmp byte [si], '.'
    jne .finish
    mov di, U(date_input_seconds)
.custom:
    call date_input_pattern
    jc .invalid
.finish:
    cmp byte [si], 0
    je date_calendar_epoch
.invalid:
    stc
    ret

; DI names the input format and SI the text. Only numeric UTC fields
; are accepted. Composite formats reuse their ordinary field patterns.
date_input_pattern:
    mov al, [di]
    inc di
    test al, al
    jz .done
    cmp al, '%'
    jne .literal
    mov al, [di]
    inc di
    cmp al, '%'
    je .literal
    mov bx, U(date_input_day)
    cmp al, 'F'
    je .composite
    mov bx, U(date_input_time)
    cmp al, 'T'
    je .composite
    mov bx, U(date_input_fields)
.find:
    cmp byte [bx], 0
    je .invalid
    cmp al, [bx]
    je .number
    add bx, 2
    jmp .find
.number:
    call date_input_pair
    jc .invalid
    cmp byte [bx], 'Y'
    je .century
    cmp byte [bx], 'y'
    jne .store
    mov cx, 1900
    cmp ax, 80
    jae .year
    mov cx, 2000
.year:
    add ax, cx
    jmp .store
.century:
    imul cx, ax, byte 100
    call date_input_pair
    jc .invalid
    add ax, cx
.store:
    xor ch, ch
    mov cl, [bx+1]
    mov bx, cx
    mov [U(date_calendar_year)+bx], ax
    jmp date_input_pattern
.composite:
    push di
    mov di, bx
    call date_input_pattern
    pop di
    jnc date_input_pattern
    ret
.literal:
    cmp al, [si]
    jne .invalid
    inc si
    jmp date_input_pattern
.done:
    clc
    ret
.invalid:
    stc
    ret

date_input_pair:
    lodsw
    sub ax, '00'
    cmp al, 9
    ja .invalid
    cmp ah, 9
    ja .invalid
    xchg al, ah
    aad
    clc
    ret
.invalid:
    stc
    ret

date_preview db 0
date_input_format dw 0
date_calendar_year dw 0
date_calendar_month dw 0
date_calendar_day dw 0
date_calendar_hour dw 0
date_calendar_minute dw 0
date_calendar_second dw 0
date_calendar_end:
date_input_fields db 'Y',date_calendar_year-date_calendar_year
                  db 'y',date_calendar_year-date_calendar_year
                  db 'm',date_calendar_month-date_calendar_year
                  db 'd',date_calendar_day-date_calendar_year
                  db 'H',date_calendar_hour-date_calendar_year
                  db 'M',date_calendar_minute-date_calendar_year
                  db 'S',date_calendar_second-date_calendar_year,0
date_input_compact db "%y%m%d%H%M",0
date_input_full db "%Y%m%d%H%M",0
date_input_seconds db ".%S",0
date_input_day db "%Y-%m-%d",0
date_input_time db "%H:%M:%S",0
date_input_error db "date: invalid calendar time",13,10,0
