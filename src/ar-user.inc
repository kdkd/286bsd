; Reuse compiler source scratch without changing the resident a.out.
ar_header equ U(cc_source)
ar_table equ ar_header+60
%define AR_TABLE_MAX (CC_SOURCE_MAX+1-60)

overlay_ar:
    cmp byte [si], '-'
    jne .mode
    inc si
.mode:
    mov bx, si
    lodsb
    cmp al, 'c'
    jne .quick
    lodsb
    cmp al, 'r'
    je .write_mode
    cmp al, 'q'
    jne .usage
.quick:
    cmp al, 'r'
    je .write_mode
    cmp al, 'q'
    je .append
    cmp al, 't'
    je .valid_mode
    cmp al, 'p'
    je .valid_mode
    cmp al, 'x'
    jne .usage
.valid_mode:
    cmp byte [si], ' '
    ja .usage
    mov [U(ar_mode)], al
    mov byte [U(ar_staged)], 0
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
    call disk_input_operand
    push si
    cmp word [si], '-'
    je .buffered
    call resolve_path
    jc .buffered
    call stream_open
    jc .buffered
    pop si
    xor cx, cx
    jmp .start
.buffered:
    pop si
    call open_file
    jc .missing_archive
    mov word [U(stream_read)], U(ar_eof)
.start:
    mov word [U(ar_table_size)], 0
    mov [U(ar_buffer)], si
    mov [U(ar_available)], cx
    xor dx, dx
    mov ax, 8
    mov di, ar_header
    call ar_consume
    jc .invalid
    mov si, ar_header
    mov di, U(ar_magic)
    mov cx, 8
    repe cmpsb
    jne .invalid
.member:
    call ar_refill
    jc .invalid
    jz .end
    xor dx, dx
    mov ax, 60
    mov di, ar_header
    call ar_consume
    jc .invalid
    mov si, ar_header
    cmp word [si+58], 0x0a60
    jne .invalid
    add si, 48
    mov cx, 10
    call ar_decimal_field
    jc .invalid
    mov [U(ar_member_size)], ax
    mov [U(ar_member_size)+2], dx
    and al, 1
    mov [U(ar_pad)], al
    call ar_member_name
    jc .invalid
    mov si, U(man_path)
    mov byte [U(ar_selected)], 0
    mov di, [U(ar_request)]
    cmp byte [si], 0
    je .body
    mov bx, U(ar_symbols)
    call asm_prefix
    jc .named
    cmp byte [si], ' '
    jbe .body
.named:
    mov si, U(man_path)
    test di, di
    jz .selected
    call same
    jne .body
.selected:
    inc byte [U(ar_selected)]
    cmp byte [U(ar_mode)], 'p'
    je .body
    cmp byte [U(ar_mode)], 'x'
    jne .list
    call ar_stage_member
    jc .extract_error
    jmp .body
.list:
    call print
    say newline
.body:
    xor di, di
    cmp byte [U(ar_selected)], 0
    jz .consume_body
    cmp byte [U(ar_mode)], 'x'
    je .extract_body
    cmp byte [U(ar_mode)], 'p'
    jne .consume_body
    dec di
    jmp .consume_body
.extract_body:
    mov di, -2
.consume_body:
    mov ax, [U(ar_member_size)]
    mov dx, [U(ar_member_size)+2]
    call ar_consume
    jnc .padding
    jnz .extract_error
    jmp .invalid
.padding:
    xor ax, ax
    mov al, [U(ar_pad)]
    xor dx, dx
    xor di, di
    call ar_consume
    jc .invalid
    cmp byte [U(ar_staged)], 0
    je .next
    mov dx, U(path_buf)
    mov cx, SPOOL_STAGE_PUBLISH
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .extract_error
    mov byte [U(ar_staged)], 0
.next:
    cmp byte [U(ar_selected)], 0
    jz .member
    cmp word [U(ar_request)], 0
    jne ok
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
.append:
    cmp byte [si], 'c'
    jne .writer
    inc si
.writer:
    cmp byte [si], ' '
    ja .usage
    jmp .lookup_writer
.write_mode:
    cmp byte [bx], 'r'
    jne .replace
    cmp byte [si], 'c'
    jne .replace
    inc si
.replace:
    cmp byte [si], ' '
    ja .usage
.lookup_writer:
    mov si, bx
    mov di, U(ar_writer_name)
    call native_filter_lookup
.missing_archive:
    mov si, U(no_file)
    jmp .diagnostic
.invalid:
    mov si, U(ar_invalid)
    jmp .cleanup
.extract_error:
    mov si, U(ar_extract_error)
.cleanup:
    cmp byte [U(ar_staged)], 0
    je .diagnostic
    mov cx, SPOOL_STAGE_ABORT
    sys SYS_SPOOL_DIRECTORY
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

; Extract one ordinary filename into a new file in the current directory.
; A partial archive member must never appear in the directory.
ar_stage_member:
    cmp word [U(ar_member_size)+2], 0
    jne .bad
    cmp word [si], '.'
    je .bad
    cmp word [si], '..'
    jne .scan_start
    cmp byte [si+2], 0
    je .bad
.scan_start:
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz .target
    cmp al, '/'
    je .bad
    inc bx
    jmp .scan
.target:
    call spool_target_path
    jc .done
    mov dx, U(path_buf)
    mov cx, SPOOL_STAGE_OPEN
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .bad
    inc byte [U(ar_staged)]
    clc
.done:
    ret
.bad:
    stc
    ret

; Decode a name into man_path and consume any BSD extended-name prefix.
ar_member_name:
    mov si, ar_header
    mov di, U(man_path)
    cmp byte [si], '/'
    je ar_slash_name
    cmp word [si], '#1'
    jne .short
    cmp byte [si+2], '/'
    jne .short
    add si, 3
    mov cx, 13
    call ar_decimal_field
    jc .done
    test dx, dx
    jnz .bad
    test ax, ax
    jz .bad
    cmp ax, FILE_NAME
    jae .bad
    sub [U(ar_member_size)], ax
    sbb word [U(ar_member_size)+2], 0
    jc .done
    call ar_consume
    jc .done
    jmp .finish
.short:
    mov cx, 16
    rep movsb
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

; GNU archive headers use / for symbols, // for the name table and /N
; for references to an entry that starts at byte N of that table.
ar_slash_name:
    inc si
    cmp byte [si], ' '
    je .metadata
    cmp word [si], '/ '
    je .table
    mov bx, U(ar_symbols64)
    call asm_prefix
    jnc .metadata
    mov cx, 15
    call ar_decimal_field
    jc ar_member_name.done
    test dx, dx
    jnz ar_member_name.bad
    mov cx, [U(ar_table_size)]
    sub cx, ax
    jbe ar_member_name.bad
    mov si, ar_table
    add si, ax
    test ax, ax
    jz .copy
    cmp byte [si-1], 10
    jne ar_member_name.bad
.copy:
    lodsb
    cmp al, 10
    je .end
    test al, al
    jz ar_member_name.bad
    cmp di, U(man_path)+FILE_NAME
    jae ar_member_name.bad
    stosb
    loop .copy
    jmp ar_member_name.bad
.end:
    cmp di, U(man_path)+2
    jb ar_member_name.bad
    dec di
    cmp byte [di], '/'
    jne ar_member_name.bad
    jmp ar_member_name.finish
.table:
    mov dx, [U(ar_member_size)+2]
    test dx, dx
    jnz ar_member_name.bad
    mov ax, [U(ar_member_size)]
    cmp ax, AR_TABLE_MAX
    ja ar_member_name.bad
    mov [U(ar_table_size)], ax
    mov di, ar_table
    call ar_consume
    jc ar_member_name.done
    xor ax, ax
    mov [U(ar_member_size)], ax
    mov di, U(man_path)
.metadata:
    jmp ar_member_name.finish

; Consume DX:AX archive bytes into DI, to stdout (-1), to CF (-2), or discard (0).
; Carry reports failure. ZF distinguishes an input error from a write error.
ar_consume:
    mov [U(ar_pending)], ax
    mov [U(ar_pending)+2], dx
.next:
    mov ax, [U(ar_pending)]
    or ax, [U(ar_pending)+2]
    jz .done
    call ar_refill
    jc .bad
    jz .bad
    cmp word [U(ar_pending)+2], 0
    jne .limit
    cmp cx, [U(ar_pending)]
    jbe .limit
    mov cx, [U(ar_pending)]
.limit:
    cmp di, -2
    jne .take
    cmp cx, 512
    jbe .take
    mov cx, 512
.take:
    sub [U(ar_pending)], cx
    sbb word [U(ar_pending)+2], 0
    sub [U(ar_available)], cx
    add [U(ar_buffer)], cx
    test di, di
    jz .next
    cmp di, -1
    je .print
    cmp di, -2
    je .extract
    rep movsb
    jmp .next
.print:
    mov dx, si
    call write_span
    jmp .next
.extract:
    mov dx, si
    mov bx, cx
    mov cx, SPOOL_STAGE_WRITE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jz .next
    stc
    ret
.done:
    ret
.bad:
    xor ax, ax
    stc
    ret

; Return the current span and ZF at EOF. Preserve DI.
ar_refill:
    mov cx, [U(ar_available)]
    mov si, [U(ar_buffer)]
    test cx, cx
    jnz .done
    push di
    call [U(stream_read)]
    pop di
    jc .done
    mov [U(ar_available)], cx
    mov [U(ar_buffer)], si
    test cx, cx
.done:
    ret
ar_eof:
    xor cx, cx
    ret

; Read a padded decimal field with at least one digit and a DX:AX result.
ar_decimal_field:
    xor bx, bx
    push di
    xor di, di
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
    xor ah, ah
    push ax
    mov ax, di
    mul word [U(ar_ten)]
    mov di, ax
    mov ax, bx
    mov bx, dx
    mul word [U(ar_ten)]
    add di, dx
    adc bx, 0
    pop dx
    add ax, dx
    adc di, 0
    adc bx, 0
    test bx, bx
    jnz .bad
    mov bx, ax
    loop .digit
    jmp .done
.padding:
    dec cx
    jz .done
    lodsb
    cmp al, ' '
    je .padding
.bad:
    pop di
    stc
    ret
.done:
    mov ax, bx
    mov dx, di
    pop di
    clc
    ret

ar_mode db 0
ar_pad db 0
ar_selected db 0
ar_staged db 0
ar_request dw 0
ar_available dw 0
ar_buffer dw 0
ar_pending dd 0
ar_member_size dd 0
ar_table_size dw 0
ar_ten dw 10
ar_usage db "usage: ar t/p/x/q/r ARCHIVE ...",13,10,0
ar_writer_name db "ar-write",0
ar_magic db "!<arch>",10
ar_symbols db "__.SYMDEF",0
ar_symbols64 db "SYM64/ ",0
ar_missing db "ar: member not found",13,10,0
ar_invalid db "ar: incomplete or invalid archive",13,10,0
ar_extract_error db "ar: cannot extract member",13,10,0
