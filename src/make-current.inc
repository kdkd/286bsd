; A file target is current when all prerequisites have older dates.
; Equal two-second stamps still rebuild.
overlay_make_current:
    mov si, [U(make_program_target)]
    call make_name_phony
    jnc ok
    call make_file_mtime
    jc ok
    mov [U(make_target_date)], dx
    mov [U(make_target_time)], ax
    mov si, U(make_rule_text)
    call skip_spaces
    cmp byte [si], 0
    jne .word
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz .current
    jmp ok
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
    call make_name_phony
    cmc
    jc .restore
    call make_file_mtime
.restore:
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
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz .status
    mov si, [U(make_program_target)]
    call print
    say make_current_message
.status:
    mov ax, 2
    ret

overlay_make_declared_phony:
    mov si, [U(make_program_target)]
    call make_name_phony
    mov ax, 0
    adc ax, 0
    ret

; SI is a NUL-terminated target. A phony declaration also satisfies a
; prerequisite that has no recipe or file.
make_name_phony:
    pusha
    mov bp, si
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_manifest_size)]
.line:
    call next_text_line
    jc .absent
    cmp bx, MAKE_PHONY_BYTES
    jb .line
    call make_phony_rule
    jc .line
    push si
    push cx
    add di, MAKE_PHONY_BYTES
    sub bx, MAKE_PHONY_BYTES
.word:
    test bx, bx
    jz .next
    cmp byte [di], ' '
    ja .match
    inc di
    dec bx
    jmp .word
.match:
    mov si, bp
.byte:
    lodsb
    test al, al
    jz .end
    test bx, bx
    jz .next
    cmp byte [di], ' '
    jbe .word
    cmp al, [di]
    jne .skip
    inc di
    dec bx
    jmp .byte
.skip:
    inc di
    dec bx
    jz .next
    cmp byte [di], ' '
    ja .skip
    jmp .word
.end:
    test bx, bx
    jz .found
    cmp byte [di], ' '
    ja .skip
.found:
    pop cx
    pop si
    popa
    clc
    ret
.next:
    pop cx
    pop si
    jmp .line
.absent:
    popa
    stc
    ret

make_file_mtime:
    call file_mtime
    jc .unknown
    cmp cx, FS_TEXT
    jne .unknown
    ret
.unknown:
    stc
    ret

make_current_message db " is up to date.",13,10,0
make_target_date dw 0
make_target_time dw 0
