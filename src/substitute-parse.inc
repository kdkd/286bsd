overlay_prepare_substitution:
    call skip_spaces
    call shell_line_fits
    jc .invalid
    ; eval cannot run within a substitution. Its buffer also survives pipes.
    mov di, U(eval_buffer)
    call copy_string
    mov si, U(eval_buffer)
    call shell_name
    jc .invalid
    cmp byte [si], '='
    jne .invalid
    inc si
    call overlay_scan_substitution
    test ax, ax
    jnz .invalid
    call skip_spaces
    cmp byte [si], 0
    jne substitute_syntax
    mov si, [U(nested_capture_start)]
    test si, si
    jnz .nested
    mov byte [di], 0
    mov si, bp
    jmp ok
.nested:
    dec si
    mov al, 3
    ret
.invalid:
    jmp substitute_syntax

; SI starts after the equals sign. AX is the parse status. On success
; SI points past the closing quotes, and BP and DI delimit the pipeline.
overlay_scan_substitution:
    mov word [U(nested_capture_start)], 0
    xor bx, bx
    xor dx, dx
    cmp byte [si], '"'
    jne .open
    inc si
    inc dh
.open:
    mov bh, ')'
    cmp byte [si], 96
    jne .parentheses
    mov bh, 96
    inc si
    jmp .first
.parentheses:
    add si, 2
.first:
    call skip_spaces
    mov bp, si
    cmp byte [si], '('
    je .group
.scan:
    lodsb
    test al, al
    jz .invalid
    cmp al, bh
    jne .ordinary
    test dl, dl
    jz .closing
    cmp bh, 96
    je .invalid
.ordinary:
    cmp al, dl
    je .quote_close
    cmp dl, 39
    je .scan
    cmp al, 92
    je .escaped
    cmp al, 96
    je .invalid
    cmp al, '$'
    jne .unquoted
    cmp byte [si], '('
    je .nested_child
.unquoted:
    test dl, dl
    jnz .scan
    cmp al, 39
    je .quote_open
    cmp al, '"'
    je .quote_open
    cmp al, ')'
    je .invalid
    cmp al, '('
    je .invalid
    cmp al, ';'
    je .invalid
    cmp al, '&'
    je .invalid
    cmp al, '<'
    je .invalid
    cmp al, '>'
    jne .scan
    ; A final descriptor duplication creates no nested capture.
    cmp byte [si], '&'
    jne .invalid
    lea di, [si-2]
    cmp di, bp
    jb .invalid
    mov ch, '2'
    cmp byte [di], ' '
    jbe .destination
    cmp byte [di], '1'
    je .numbered
    cmp byte [di], '2'
    jne .invalid
    mov ch, '1'
.numbered:
    cmp di, bp
    je .invalid
    cmp byte [di-1], ' '
    ja .invalid
.destination:
    inc si
    call skip_spaces
    mov al, [si]
    cmp ch, '1'
    je .merge
    sub al, '2'
    cmp al, 7
    ja .invalid
    jmp short .redirect_end
.merge:
    cmp al, '1'
    jne .invalid
.redirect_end:
    inc si
    call skip_spaces
    cmp [si], bh
    jne .invalid
    inc si
    jmp .closing
.escaped:
    lodsb
    test al, al
    jnz .scan
    jmp .invalid
.closing:
    test bl, bl
    jz .closed
    xor bl, bl
    jmp .scan
.nested_child:
    test dl, dl
    jnz .invalid
    cmp bh, ')'
    jne .invalid
    cmp word [U(nested_capture_start)], 0
    jne .invalid
    mov [U(nested_capture_start)], si
    inc bl
    inc si
    call skip_spaces
    cmp byte [si], '('
    je .invalid
    jmp .scan
.quote_open:
    mov dl, al
    jmp .scan
.quote_close:
    xor dl, dl
    jmp .scan
.group:
    push bx
    push dx
    call scan_substitution_group
    pop dx
    pop bx
    jc .invalid
    xor ax, ax
    mov [U(nested_capture_start)], ax
    cmp byte [si], '|'
    je .scan
    cmp [si], bh
    jne .invalid
    inc si
.closed:
    lea di, [si-1]
    cmp di, bp
    je .invalid
    test dh, dh
    jz .tail
    cmp byte [si], '"'
    jne .invalid
    inc si
.tail:
    xor ax, ax
    ret
.invalid:
    mov ax, 2
    ret

nested_capture_start dw 0

; A substituted group can merge standard error or send it to /dev/null.
scan_substitution_group:
    inc byte [U(group_substitution_scan)]
    call overlay_group_end
    dec byte [U(group_substitution_scan)]
    test ax, ax
    jz .bad
    cmp dh, GROUP_MERGE_STDERR
    je .ready
    cmp dh, GROUP_QUIET
    je .ready
    test dh, dh
    jnz .bad
.ready:
    clc
    ret
.bad:
    stc
    ret

overlay_begin_group_substitution:
    push si
    call skip_spaces
    cmp byte [si], '('
    jne .bad
    push si
    call scan_substitution_group
    pop bx
    jc .bad
    cmp byte [si], '|'
    je .pipeline
    cmp byte [si], 0
    jne .bad
    pop si
    mov di, ax
    cmp si, U(long_eval_line)
    jne .strip
    ; The streamed capture already runs in a private shell frame.
    ; Keep line boundaries while removing the enclosing parentheses.
    mov byte [bx], ' '
    mov byte [di], ' '
    jmp short .begin
.strip:
    lea si, [bx+1]
    mov byte [di], 0
    jmp short .begin
.pipeline:
    ; The enclosing capture sees only the final pipeline stage.
    pop si
    xor dx, dx
.begin:
    mov bx, CAPTURE_GROUP_BEGIN
    cmp dh, GROUP_MERGE_STDERR
    jne .capture
    or bx, CAPTURE_STDERR_FLAG
.capture:
    push dx
    sys SYS_CAPTURE
    pop dx
    test ax, ax
    jnz .done
    shl bh, 2
    or bh, GROUP_SUBSTITUTION_ACTIVE
    mov [U(group_capture_active)], bh
    mov cx, [U(stderr_to_null)]
    mov [ss:bp+GROUP_SUBSTITUTION_OUTPUT_SAVE], cx
    cmp dh, GROUP_QUIET
    jne .body
    mov word [U(stderr_to_null)], 1
.body:
    ; The body may evaluate commands that reuse eval_buffer.
    push si
    mov si, U(eval_buffer)
    mov di, bp
    call copy_string
    pop si
    cmp si, U(long_eval_line)
    je .done
    lea di, [bp+LINE_MAX+1]
    push di
    call copy_string
    pop si
.done:
    ret
.bad:
    pop si
    cmp si, U(long_eval_line)
    jne .syntax
    xor dx, dx
    jmp short .begin
.syntax:
    mov ax, -1
    ret

overlay_store_substitution:
    call substitution_trim
    mov si, U(eval_buffer)
    call shell_name
    jc substitute_syntax
    mov di, U(var_name)
    call shell_string_bytes
    add cx, bx
    cmp cx, LINE_MAX
    ja substitute_syntax
    mov si, U(capture_output)
    mov di, U(var_value)
    mov cx, bx
    jcxz .store
.byte:
    lodsb
    test al, al
    jz substitute_syntax       ; NUL would end the stored value.
    stosb
    loop .byte
.store:
    mov byte [di], 0
    mov byte [U(var_export)], 0
    jmp shell_assign_prepared

; CX is the captured byte count. Return the length without trailing CRLF.
substitution_trim:
    mov bx, cx
.trim:
    test bx, bx
    jz .length
    mov al, [U(capture_output)+bx-1]
    cmp al, 13
    je .drop
    cmp al, 10
    jne .length
.drop:
    dec bx
    jmp .trim
.length:
    ret
