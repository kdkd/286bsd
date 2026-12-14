%if SHELL_FUNCTION_MAX > CC_SOURCE_MAX
    %error Shell function bodies must fit the compiler scratch buffer
%endif

; Function names use a prefix that shell variable assignments cannot set.
function_key:
    mov di, U(var_name)
    mov ax, '.f'
    stosw
    mov al, '.'
    stosb
    mov al, [si]
    sub al, '0'
    cmp al, 9
    jbe .invalid
    mov cx, LINE_MAX-3
.name:
    mov al, [si]
    call cc_id_char
    jc .end
    movsb
    loop .name
.invalid:
    stc
    ret
.end:
    cmp di, U(var_name)+3
    je .invalid
    mov byte [di], 0
    clc
    ret

overlay_function_collect:
    call function_key
    jc .ordinary
    call skip_spaces
    cmp word [si], '()'
    jne .ordinary
    add si, 2
    call skip_spaces
    jnz .brace
.open_line:
    call disk_script_line
    jc .invalid
    test ax, ax
    jz .invalid
    call skip_spaces
    jz .open_line
    cmp byte [si], '#'
    je .open_line
.brace:
    cmp byte [si], '{'
    jne .invalid
    inc si
    call skip_spaces
    ; Use compiler scratch until the complete body can be saved.
    mov di, U(cc_source)
    mov byte [U(function_quote)], 0
    mov byte [U(function_continued)], 0
    mov byte [U(function_document)], 0
    mov byte [U(function_blocks)], 0
    cmp byte [si], '#'
    je .line
    cmp byte [si], 0
    je .line
    call function_scan_line
    jc .invalid
    mov ax, [U(function_quote)]
    or al, [U(function_document)]
    test ax, ax
    jnz .copy
    mov bx, si
.scan_tail:
    cmp byte [bx], 0
    je .trim
    inc bx
    jmp .scan_tail
.trim:
    dec bx
    cmp bx, si
    jb .invalid
    cmp byte [bx], ' '
    jbe .trim
    cmp byte [bx], '}'
    je .inline_delimiter
    jmp near .copy
.inline_delimiter:
    dec bx
    cmp bx, si
    jb .invalid
    cmp byte [bx], ' '
    jbe .inline_delimiter
    cmp byte [bx], ';'
    jne .copy
    mov cx, bx
    sub cx, si
    rep movsb
    mov al, 10
    stosb
    jmp near .finish
.line:
    push di
    call disk_script_line
    pop di
    jc .invalid
    test ax, ax
    jz .invalid
    push si
    cmp byte [U(function_document)], 0
    jne .document
    mov ax, [U(function_quote)]
    test ax, ax
    jnz .scan
    call skip_spaces
    cmp byte [si], '{'
    je .group_start
    cmp byte [si], '}'
    jne .scan
    inc si
    call skip_spaces
    jz .group_end
    cmp byte [si], '#'
    je .group_end
    cmp word [si], ';;'
    jne .scan
    cmp byte [U(function_blocks)], 0
    jne .scan
    mov bx, [U(script_depth)]
    test bx, bx
    jz .scan
    test byte [U(script_arms)+bx-2], IF_CASE
    jz .scan
    ; The case parser handles the rest of this physical line.
    push di
    mov di, si
    xor ax, ax
    mov cx, -1
    repne scasb
    stosb
    pop di
    mov [U(script_inline_next)], si
    jmp .close
.group_end:
    cmp byte [U(function_blocks)], 0
    je .close
    dec byte [U(function_blocks)]
    jmp .scan
.group_start:
    inc si
    call skip_spaces
    jz .group_count
    cmp byte [si], '#'
    jne .scan
.group_count:
    inc byte [U(function_blocks)]
.scan:
    pop si
    call function_scan_line
    jc .invalid
    jmp .copy
.document:
    push di
    call function_document_line
    pop di
    pop si
.copy:
    cmp di, U(cc_source)+SHELL_FUNCTION_MAX
    jae .invalid
    lodsb
    test al, al
    jz .newline
    stosb
    jmp .copy
.newline:
    mov al, 10
    stosb
    jmp .line
.close:
    pop si
    cmp di, U(cc_source)
    jne .finish
    mov al, 10
    stosb
.finish:
    mov byte [di], 0
    mov cx, U(last_status)
    mov bx, [U(script_depth)]
    test bx, bx
    jz .store
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz .invalid
    test byte [U(script_arms)+bx-2], IF_SKIP
    jnz .skipped
    lea cx, [U(script_results)+bx-2]
.store:
    mov byte [U(functions_defined)], 1
    mov si, U(cc_source)
    jmp function_store
.skipped:
    mov ax, [U(last_status)]
    ret
.ordinary:
    mov ax, -1
    ret
.invalid:
    say function_body_error
    mov byte [U(script_stop)], 1
    mov ax, 2
    ret

; Track quoting and a here-document while copying physical body lines.
function_scan_line:
    push si
    push di
    mov dl, [U(function_quote)]
    mov bh, 1
    mov byte [U(function_continued)], 0
.next:
    lodsb
    test al, al
    jz .finish
    test dl, dl
    jnz .quoted
    cmp al, '#'
    jne .quote
    test bh, bh
    jnz .finish
.quote:
    xor bh, bh
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
    cmp al, 92
    je .escape
    cmp al, '<'
    jne .boundary
    cmp byte [si], '<'
    je .document
.boundary:
    cmp al, ' '
    jbe .space
    cmp al, ';'
    je .space
    cmp al, '|'
    je .space
    cmp al, '&'
    jne .next
.space:
    mov bh, 1
    jmp .next
.open:
    mov dl, al
    jmp .next
.quoted:
    cmp al, dl
    je .close
    cmp dl, 39
    je .next
    cmp al, 92
    jne .next
.escape:
    cmp byte [si], 0
    je .continued
    inc si
    jmp .next
.close:
    xor dl, dl
    jmp .next
.continued:
    mov byte [U(function_continued)], 1
.finish:
    mov [U(function_quote)], dl
    clc
.restore:
    pop di
    pop si
    ret
.document:
    cmp byte [U(function_document)], 0
    jne .invalid
    inc si
    cmp byte [si], '-'
    jne .delimiter
    inc si
    inc byte [U(function_document)]
.delimiter:
    inc byte [U(function_document)]
    call skip_spaces
    mov di, U(function_delimiter)
.decode:
    call shell_arg_byte
    jc .invalid
    jz .decoded
    cmp di, U(function_delimiter)+FILE_NAME-1
    jae .invalid
    stosb
    jmp .decode
.decoded:
    cmp di, U(function_delimiter)
    je .invalid
    mov byte [di], 0
    jmp .space
.invalid:
    stc
    jmp .restore

function_document_line:
    cmp byte [U(function_document)], 2
    jne .compare
.tabs:
    cmp byte [si], 9
    jne .compare
    inc si
    jmp .tabs
.compare:
    mov di, U(function_delimiter)
    call same
    jne .done
    mov byte [U(function_document)], 0
.done:
    ret

overlay_function_prepare:
    call function_key
    jc .ordinary
    cmp byte [si], ' '
    ja .ordinary
    call skip_spaces
    mov [U(dot_args)], si
    mov si, U(var_name)
    call function_find_record
    jnc .found
.ordinary:
    mov ax, -1
    ret
.found:
    lea si, [bx+2]
    push es
    mov es, [U(shell_var_segment)]
.skip_key:
    es lodsb
    test al, al
    jnz .skip_key
    mov di, U(cc_source)
.body:
    es lodsb
    test al, al
    jz .pinned
    mov [di], al
    inc di
    jmp .body
.pinned:
    ; Pin the body before a command can reuse compiler scratch.
    pop es
    mov cx, di
    sub cx, U(cc_source)
    mov si, U(cc_source)
    call script_input_snapshot
    test ax, ax
    js .no_space
    mov [U(function_descriptor)], ax
    call overlay_dot.argument_frame
    jc .close_error
    test ax, ax
    jnz .restore
    mov cx, [U(pipe_index)]
    cmp cx, [U(pipe_count)]
    jae .input
    or byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
.input:
    ; The freshly created body starts at offset zero.
    mov bx, [U(function_descriptor)]
    mov [U(src_handle)], bx
    mov [U(fat_block_index)], ax
    mov [U(fat_block_index)+2], ax
    mov word [U(stream_read)], U(script_stdin_chunk)
    jmp function_enter
.restore:
    xchg ax, cx
    call overlay_dot_finish
    jmp .release
.close_error:
    call .release
.no_space:
    say function_runtime_error
    mov ax, 2
    ret
.release:
    push ax
    mov bx, [U(function_descriptor)]
    sys SYS_FD_CLOSE
    pop ax
    ret

%include "shell-var-lookup.inc"
shell_var_lookup function_find_record

function_descriptor dw 0
function_quote db 0
function_continued db 0
function_document db 0
function_blocks db 0
function_delimiter times FILE_NAME db 0
function_body_error db "sh: invalid function body or over 2047 bytes",13,10,0
function_runtime_error db "sh: no space to call the function",13,10,0
