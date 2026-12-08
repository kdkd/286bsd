overlay_ar:
    cmp byte [si], '-'
    jne .mode
    inc si
.mode:
    lodsb
    cmp al, 't'
    je .valid_mode
    cmp al, 'p'
    jne .usage
.valid_mode:
    cmp byte [si], ' '
    ja .usage
    mov [U(ar_mode)], al
    call skip_spaces
    mov word [U(ar_request)], 0
    call shell_path_word
    jc .usage
    push dx
    je .archive
    call shell_path_word
    jc .bad_arguments
    jnz .bad_arguments
    mov si, dx
    mov di, si
    xor al, al
    mov cx, LINE_MAX+1
    repne scasb
    dec di
    call bsd_last_slash
    mov [U(ar_request)], di
.archive:
    pop si
    call open_file
    jc .missing_archive
    cmp cx, 8
    jb .invalid
    mov di, U(ar_magic)
    push cx
    mov cx, 8
    repe cmpsb
    pop cx
    jne .invalid
    sub cx, 8
.member:
    test cx, cx
    jz .end
    cmp cx, 60
    jb .invalid
    cmp word [si+58], 0x0a60
    jne .invalid
    push cx
    push si
    add si, 48
    mov cx, 10
    call ar_decimal_field
    pop si
    pop cx
    jc .invalid
    mov [U(ar_member_size)], ax
    mov bx, ax
    add bx, 1
    jc .invalid
    and bx, ~1
    add bx, 60
    jc .invalid
    sub cx, bx
    jc .invalid
    mov [U(ar_left)], cx
    add bx, si
    mov [U(ar_next)], bx
    call ar_member_name
    jc .invalid
    push si
    mov si, U(man_path)
    mov di, [U(ar_request)]
    cmp byte [si], 0
    je .skip
    cmp byte [si], '/'
    jne .check_symbols
    cmp byte [si+1], 0
    je .skip
    pop si
    jmp .invalid
.check_symbols:
    mov bx, U(ar_symbols)
    call asm_prefix
    jc .named
    cmp byte [si], ' '
    jbe .skip
.named:
    mov si, U(man_path)
    test di, di
    jz .selected
    call same
    jne .skip
.selected:
    cmp byte [U(ar_mode)], 'p'
    je .print
    call print
    say newline
    pop si
    jmp .check_request
.print:
    pop dx
    mov cx, [U(ar_member_size)]
    call write_span
.check_request:
    cmp word [U(ar_request)], 0
    jne ok
    jmp .next
.skip:
    pop si
.next:
    mov si, [U(ar_next)]
    mov cx, [U(ar_left)]
    jmp .member
.end:
    cmp word [U(ar_request)], 0
    je ok
    mov si, U(ar_missing)
    jmp .diagnostic
.bad_arguments:
    pop dx
.usage:
    mov si, U(ar_usage)
    jmp .diagnostic
.missing_archive:
    mov si, U(no_file)
    jmp .diagnostic
.invalid:
    mov si, U(ar_invalid)
.diagnostic:
    mov dx, si
    xor cx, cx
.count:
    lodsb
    test al, al
    jz .write_error
    inc cx
    jmp .count
.write_error:
    call write_stderr_span
    mov ax, 1
    ret

; Decode a name into man_path, leaving SI and size at the actual data.
ar_member_name:
    mov di, U(man_path)
    cmp word [si], '#1'
    jne .short
    cmp byte [si+2], '/'
    jne .short
    push si
    add si, 3
    mov cx, 13
    call ar_decimal_field
    pop si
    jc .done
    test ax, ax
    jz .bad
    cmp ax, FILE_NAME
    jae .bad
    sub [U(ar_member_size)], ax
    jc .done
    add si, 60
    mov cx, ax
    rep movsb
    jmp .finish
.short:
    push si
    mov cx, 16
    rep movsb
    pop si
    add si, 60
.trim:
    cmp di, U(man_path)
    je .finish
    cmp byte [di-1], ' '
    jne .slash
    dec di
    jmp .trim
.slash:
    cmp byte [di-1], '/'
    jne .finish
    dec di
.finish:
    mov byte [di], 0
    clc
.done:
    ret
.bad:
    stc
    ret

; Read a padded decimal field with at least one digit and a word result.
ar_decimal_field:
    xor dx, dx
.leading:
    cmp byte [si], ' '
    jne .digit
    inc si
    loop .leading
    jmp .bad
.digit:
    lodsb
    cmp al, ' '
    je .padding
    sub al, '0'
    cmp al, 9
    ja .bad
    cmp dx, 6553
    ja .bad
    jb .add
    cmp al, 5
    ja .bad
.add:
    imul dx, dx, 10
    xor ah, ah
    add dx, ax
    loop .digit
    jmp .done
.padding:
    dec cx
    jz .done
    lodsb
    cmp al, ' '
    je .padding
.bad:
    stc
    ret
.done:
    mov ax, dx
    clc
    ret

ar_mode db 0
ar_request dw 0
ar_left dw 0
ar_next dw 0
ar_member_size dw 0
ar_usage db "usage: ar [t | p] ARCHIVE [MEMBER]",13,10,0
ar_magic db "!<arch>",10
ar_symbols db "__.SYMDEF",0
ar_missing db "ar: member not found",13,10,0
ar_invalid db "ar: incomplete or invalid archive",13,10,0
