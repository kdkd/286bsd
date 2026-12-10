; Position-independent worker code. BX points to the option state and
; the caller pushes argc, argv and the option string.
cc_getopt_code:
    push bp
    mov bp, sp
    mov di, bx
    xor ax, ax
    mov [di+OPT_ARGUMENT], ax
    xchg ax, [di+OPT_RESET]
    test ax, ax
    jz .index
    mov word [di+OPT_SCAN], 0
.index:
    mov bx, [di+OPT_INDEX]
    test bx, bx
    jnz .argument
    inc bx
    mov [di+OPT_INDEX], bx
    mov word [di+OPT_SCAN], 0
.argument:
    cmp bx, [bp+8]
    jae .end
    shl bx, 1
    add bx, [bp+6]
    mov si, [bx]
    mov bx, [di+OPT_SCAN]
    test bx, bx
    jnz .next_option
    cmp byte [si], '-'
    jne .end
    cmp byte [si+1], 0
    je .end
    cmp word [si+1], '-'
    jne .first_option
    inc word [di+OPT_INDEX]
.end:
    mov ax, -1
    jmp .return
.first_option:
    inc bx
.next_option:
    add si, bx
    inc bx
    mov [di+OPT_SCAN], bx
    lodsb
    xor ah, ah
    mov [di+OPT_OPTION], ax
    mov bx, [bp+4]
    cmp al, ':'
    je .unknown
    cmp byte [bx], ':'
    jne .scan
    inc bx
.scan:
    cmp byte [bx], 0
    je .unknown
    cmp [bx], al
    je .found
    inc bx
    jmp .scan
.found:
    cmp byte [bx+1], ':'
    jne .finish_group
    cmp byte [si], 0
    jne .have_value
    inc word [di+OPT_INDEX]
    mov bx, [di+OPT_INDEX]
    cmp bx, [bp+8]
    jae .missing
    shl bx, 1
    add bx, [bp+6]
    mov si, [bx]
.have_value:
    mov [di+OPT_ARGUMENT], si
    jmp .finish_option
.finish_group:
    cmp byte [si], 0
    jne .return
.finish_option:
    call .advance
    jmp .return
.unknown:
    cmp byte [si], 0
    jne .invalid_option
    call .advance
.invalid_option:
    mov ax, '?'
    mov bx, [bp+4]
    cmp byte [bx], ':'
    je .return
    cmp word [di+OPT_ERROR], 0
    je .return
    call .unknown_message
.unknown_text:
    db 'getopt: illegal option '
.unknown_message:
    mov cx, .unknown_message-.unknown_text
    jmp .report
.missing:
    mov word [di+OPT_SCAN], 0
    mov bx, [bp+4]
    mov ax, ':'
    cmp byte [bx], ':'
    je .return
    mov ax, '?'
    cmp word [di+OPT_ERROR], 0
    je .return
    call .missing_message
.missing_text:
    db 'getopt: argument required for '
.missing_message:
    mov cx, .missing_message-.missing_text
.report:
    pop dx
    mov bx, 2
    sys SYS_FD_WRITE
    mov ax, [di+OPT_OPTION]
    mov ah, 13
    push byte 10
    push ax
    mov dx, sp
    mov cx, 3
    sys SYS_FD_WRITE
    mov ax, '?'
.return:
    leave
    ret 6
.advance:
    inc word [di+OPT_INDEX]
    mov word [di+OPT_SCAN], 0
    ret
cc_getopt_end:
