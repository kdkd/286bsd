; A file target is current when all prerequisites have older spool dates.
; Equal two-second stamps still rebuild.
overlay_make_current:
    mov si, [U(make_program_target)]
    call make_spool_mtime
    jc ok
    mov [U(make_target_date)], dx
    mov [U(make_target_time)], ax
    mov si, U(make_rule_text)
    call skip_spaces
    cmp byte [si], 0
    je ok
.word:
    mov bx, si
.scan:
    mov al, [bx]
    cmp al, ' '
    jbe .timestamp
    inc bx
    jmp .scan
.timestamp:
    push ax
    push bx
    mov byte [bx], 0
    call make_spool_mtime
    pop bx
    pop cx
    mov [bx], cl
    jc ok
    cmp dx, [U(make_target_date)]
    ja ok
    jb .next
    cmp ax, [U(make_target_time)]
    jae ok
.next:
    mov si, bx
    call skip_spaces
    cmp byte [si], 0
    jne .word
.current:
    mov si, [U(make_program_target)]
    call print
    say make_current_message
    mov ax, 2
    ret

make_spool_mtime:
    call resolve_path
    jc .unknown
    mov dx, si
    mov cx, SPOOL_MTIME
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    je .unknown
    cmp cx, FS_TEXT
    jne .unknown
    test dx, dx
    jz .unknown
    clc
    ret
.unknown:
    stc
    ret

make_current_message db " is up to date.",13,10,0
make_target_date dw 0
make_target_time dw 0
