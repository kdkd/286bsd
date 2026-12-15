; A file target is current when all prerequisites have older dates.
; Keep the outdated sources for every line of its recipe. Equal
; two-second stamps still rebuild.
overlay_make_current:
    call make_clear_outdated
    mov [U(make_target_date)], ax
    mov si, [U(make_program_target)]
    call make_name_phony
    jnc .sources
    call make_file_mtime
    jc .sources
    mov [U(make_target_date)], dx
    mov [U(make_target_time)], ax
.sources:
    xor di, di
    mov si, U(make_rule_text)
    call skip_spaces
    cmp byte [si], 0
    jne .word
    cmp word [U(make_target_date)], 0
    je .rebuild
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz .current
    jmp .rebuild
.word:
    mov bx, si
.scan:
    mov al, [bx]
    cmp al, ' '
    jbe .timestamp
    inc bx
    jmp .scan
.timestamp:
    cmp word [U(make_target_date)], 0
    je .outdated
    push si
    push di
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
    pop di
    pop si
    mov [bx], cl
    jc .outdated
    cmp dx, [U(make_target_date)]
    ja .outdated
    jb .next
    cmp ax, [U(make_target_time)]
    jb .next
.outdated:
    mov cx, bx
    sub cx, si
    call make_prerequisite_seen
    jc .next
    push bx
    call make_outdated_mask
    or [U(make_outdated)+bx], al
    pop bx
    inc di
.next:
    mov si, bx
    call skip_spaces
    cmp byte [si], 0
    jne .word
    test di, di
    jne .rebuild
.current:
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz .status
    mov si, [U(make_program_target)]
    call print
    say make_current_message
.status:
    mov ax, 2
    ret
.rebuild:
    jmp ok

make_clear_outdated:
    xor ax, ax
    mov di, U(make_outdated)
    mov cx, (LINE_MAX+1)/32
    rep stosw
    ret

; SI points to a prerequisite. Word starts are at least two bytes apart,
; so two adjacent byte offsets can share one bit in the map.
make_outdated_mask:
    mov bx, si
    sub bx, U(make_rule_text)
    shr bx, 1
    mov cx, bx
    and cl, 7
    shr bx, 3
    mov al, 1
    shl al, cl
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
    push si
    call file_mtime
    pop si
    jc .system
    cmp cx, FS_TEXT
    je .dated
    cmp cx, FS_SPOOL_EXECUTABLE
    jne .unknown
.dated:
    ret
.system:
    ; Files in the read-only root catalog have no modification stamp.
    call file_kind
    jc .unknown
    cmp dx, FS_ROOT_TEXT
    jne .unknown
    xor ax, ax
    xor dx, dx
    ret
.unknown:
    stc
    ret

make_current_message db " is up to date.",13,10,0
make_target_date dw 0
make_target_time dw 0
