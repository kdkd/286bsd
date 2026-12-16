cc_open_source:
%ifdef CF_COMMAND_OVERLAYS
    call cc_source_parent
%endif
    mov di, U(cc_source)
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [U(cc_macro_top)]
    sub cx, di
    dec cx
    push si
%else
    mov cx, CC_SOURCE_MAX
%endif
    call read_small_file
%ifdef CF_COMMAND_OVERLAYS
    pop si
    jnc .loaded
    jz .error
    call cc_read_indented_source
    jnc .loaded
    jz .error
    mov word [U(cc_diagnostic)], U(cc_source_large)
    ret
.loaded:
%else
    jc .error
%endif
    mov byte [di], 0
    mov si, U(cc_source)
    mov di, si
    call cc_preprocess
    jc .error
    mov si, U(cc_source)
%ifdef CF_COMMAND_OVERLAYS
    mov [U(cc_macro_floor)], di
    mov di, si
    call cc_preprocess_lines
    jc .error
    mov si, U(cc_source)
%endif
    clc
    ret
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Retry a large source as a stream. Ignore leading horizontal whitespace
; after a physical newline unless it follows a backslash. A spliced line
; can begin inside a literal or need its spaces to separate tokens.
; Discard the CR of a CRLF pair when both bytes are buffered.
cc_read_indented_source:
    call resolve_path
    jc .error
    call stream_open
    jc .error
    test dx, dx
    jnz .full
    mov di, U(cc_source)
    mov bp, [U(cc_macro_top)]
    dec bp
    mov dx, 1
.chunk:
    call cc_poll_break
    jc .error
    push bp
    push di
    push dx
    call [U(stream_read)]
    pop dx
    pop di
    pop bp
    jc .error
    jcxz .done
.byte:
    lodsb
    cmp al, 10
    je .newline
    test dl, dl
    jz .previous
    cmp al, ' '
    je .next
    cmp al, 9
    je .next
    xor dl, dl
.previous:
    cmp al, 13
    jne .non_cr
    cmp cx, 1
    je .put
    cmp byte [si], 10
    jne .put
    cmp di, U(cc_source)
    je .next
    cmp byte [di-1], 13
    jne .next
    jmp short .put
.non_cr:
    mov dh, al
.put:
    cmp di, bp
    jae .full
    stosb
.next:
    loop .byte
    jmp .chunk
.newline:
    xor dl, dl
    cmp dh, 92
    je .previous
    inc dl
    jmp .previous
.done:
    clc
    ret
.full:
    or ax, 1
    stc
    ret
.error:
    xor ax, ax
    stc
    ret
%endif

; Strip comments in place while leaving string and character literals intact.
cc_preprocess:
%ifdef CF_COMMAND_OVERLAYS
    call cc_splice_lines
%endif
    xor dx, dx                ; DL: quote delimiter; DH: escaped byte
.next:
    lodsb
    test al, al
    jz .done
    test dl, dl
    jnz .inside
    cmp al, '"'
    je .quote
    cmp al, 39
    je .quote
%ifndef CF_COMMAND_OVERLAYS
    cmp al, '#'
    je .directive
%endif
    cmp al, '/'
    jne .write
    cmp byte [si], '*'
    je .block_comment
    cmp byte [si], '/'
    je .line_comment
.write:
    stosb
    jmp .next
.quote:
    mov dl, al
    jmp .write
.inside:
    test dh, dh
    jz .quote_end
    xor dh, dh
    jmp .write
.quote_end:
    cmp al, 92
    jne .quote_close
    mov dh, 1
    jmp .write
.quote_close:
    cmp al, dl
    jne .write
    xor dl, dl
    jmp .write
%ifndef CF_COMMAND_OVERLAYS
; Older builds only recognize the historical lint guard.
.directive:
    dec si
    mov bx, U(cc_ifndef_lint)
    call asm_prefix
    jnc .skip_block
    lodsb
    jmp .write
.skip_block:
    lodsb
    test al, al
    jz .failure
    cmp al, '#'
    jne .skip_block
    dec si
    mov bx, U(cc_endif)
    call asm_prefix
    jnc .end_skip
    inc si
    jmp .skip_block
.end_skip:
    mov al, ' '
    jmp .write
%endif
.line_comment:
    lodsb
    test al, al
    jz .done
    cmp al, 10
    jne .line_comment
    jmp .write
.block_comment:
    inc si
.block_byte:
    lodsb
    test al, al
    jz .failure
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 10
    jne .block_close
    stosb
    jmp .block_byte
.block_close:
%endif
    cmp al, '*'
    jne .block_byte
    cmp byte [si], '/'
    jne .block_byte
    inc si
    mov al, ' '
    jmp .write
.done:
    stosb
    clc
    ret
.failure:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_include_option:
    call skip_spaces
    call shell_path_word
    jc .done
    mov bx, [U(cc_include_next)]
    cmp bx, U(cc_include_paths_end)
    jae .full
    mov [bx], dx
    add bx, 2
    mov [U(cc_include_next)], bx
    clc
.done:
    ret
.full:
    stc
    ret

; Join physical lines before interpreting quotes, directives, and comments.
cc_splice_lines:
    push si
    push di
    mov di, si
.byte:
    lodsb
    cmp al, 92
    jne .copy
    cmp byte [si], 10
    je .splice
    cmp word [si], 0x0a0d
    jne .copy
    inc si
.splice:
    inc si
    jmp .byte
.copy:
    stosb
    test al, al
    jnz .byte
    pop di
    pop si
    ret

%include "cc-preprocess.inc"

; Translate a single command-line NAME or NAME=VALUE to a definition.
cc_define_option:
    call skip_spaces
    mov di, U(root_buffer_a)
    xor dx, dx
.byte:
    lodsb
    cmp al, ' '
    jbe .end
    cmp al, '='
    jne .put
    test dx, dx
    jnz .put
    inc dx
    mov al, ' '
.put:
    stosb
    jmp .byte
.end:
    dec si
    mov byte [di], 0
    push si
    mov si, U(root_buffer_a)
    call cc_define_macro
    pop si
    ret

cc_undef_directive:
    call cc_macro_identifier
    jc .done
    call cc_pp_end
    jnc cc_undef_macro
.done:
    ret

cc_undef_option:
    call cc_macro_identifier
    jc .done
    cmp byte [si], ' '
    jbe cc_undef_macro
    stc
.done:
    ret

; Close the gap left by a removed definition.
cc_undef_macro:
    call cc_lookup_macro
    jc .done
    push si
    push di
    push bx
    lea di, [bx+CC_MACRO_NAME]
    call cc_next_record_name
    mov si, bx
    pop di
    mov cx, [U(cc_macro_endptr)]
    sub cx, si
    dec byte [U(cc_macro_count)]
    rep movsb
    mov [U(cc_macro_endptr)], di
    pop di
    pop si
.done:
    clc
    ret
%else
cc_ifndef_lint db "#ifndef lint",0
cc_endif db "#endif",0
%endif

; Create or update an integer or string definition.
cc_define_macro:
    call cc_macro_identifier
    jnc .lookup
    ret
.lookup:
    call cc_lookup_macro
%ifdef CF_COMMAND_OVERLAYS
    ; Keep a new name out of lookup until its value has parsed.
    push word [U(cc_macro_endptr)]
    jnc .value
    call cc_copy_macro_name
    jc .table_full
    pop cx
    push ax
%else
    pushf
    jnc .value
    cmp byte [U(cc_macro_count)], CC_MACRO_SLOTS
    jae .discard
    push si
    push di
    mov si, U(cc_macro_ident)
    mov di, bx
    call copy_string
    pop di
    pop si
%endif
.value:
%ifdef CF_COMMAND_OVERLAYS
    call skip_spaces
    jne .value_start
    mov ax, 1
    xor dl, dl
    jmp .store
.value_start:
    cmp byte [si], '"'
    jne .number
    add word [U(literal_used)], 2
    inc si
    push bx
    call cc_literal
    pop bx
    jc .discard
    ; Retain the decoded length, including its terminating NUL.
    push di
    mov di, dx
    sub ax, di
    add ax, U(literal_buffer)
    mov [di-2], ax
    pop di
    mov ax, dx
    mov dl, 1
    jmp .end
.number:
    cmp byte [si], '('
    jne .literal_number
    push bx
    call cc_copy_macro_expression
    pop bx
    jc .discard
    mov dl, CC_MACRO_EXPRESSION
    jmp .store
.literal_number:
%endif
    push bx
    call cc_number
    pop bx
    jc .discard
%ifdef CF_COMMAND_OVERLAYS
    xor dl, dl
%endif
.end:
%ifdef CF_COMMAND_OVERLAYS
    call cc_pp_end
    jc .discard
%else
    cmp byte [si], ' '
    je .space
    cmp byte [si], 9
    jne .line
.space:
    inc si
    jmp .end
.line:
    cmp byte [si], 13
    je .store
    cmp byte [si], 10
    je .store
    cmp byte [si], 0
    jne .discard
%endif
.store:
    mov [bx+CC_MACRO_VALUE], ax
%ifdef CF_COMMAND_OVERLAYS
    mov [bx+CC_MACRO_KIND], dl
    pop ax
    cmp ax, [U(cc_macro_endptr)]
    je .done
    mov [U(cc_macro_endptr)], ax
%else
    popf
    jnc .done
%endif
    inc byte [U(cc_macro_count)]
.done:
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.table_full:
    mov word [U(cc_diagnostic)], U(cc_macro_full)
%endif
.discard:
    pop ax
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Keep the replacement list above the source text, where header reads
; and in-place preprocessing cannot overwrite it.
cc_copy_macro_expression:
    mov bx, si
    xor dx, dx
.scan:
    lodsb
    cmp al, '('
    je .open
    cmp al, ')'
    je .close
    test al, al
    jnz .scan
    stc
    ret
.open:
    inc dx
    jmp .scan
.close:
    dec dx
    jnz .scan
    mov cx, si
    sub cx, bx
    call cc_pp_end
    jc .done
    mov ax, [U(cc_macro_top)]
    sub ax, cx
    dec ax
    cmp ax, [U(cc_macro_floor)]
    jb .full
    mov [U(cc_macro_top)], ax
    push si
    push di
    mov si, bx
    mov di, ax
    rep movsb
    mov byte [di], 0
    pop di
    pop si
    clc
.done:
    ret
.full:
    stc
    ret

cc_macro_floor dw 0
cc_macro_top dw 0
cc_macro_endptr dw 0
%endif

; BX is the matching entry or the next unoccupied slot.
cc_lookup_macro:
    push si
    push di
    mov si, U(cc_macro_ident)
    mov bx, U(cc_macros)
%ifndef CF_COMMAND_OVERLAYS
    xor cx, cx
%endif
.next:
%ifdef CF_COMMAND_OVERLAYS
    cmp bx, [U(cc_macro_endptr)]
    jae .missing
    lea di, [bx+CC_MACRO_NAME]
    call same
    je .done
    call cc_next_record_name
%else
    cmp cl, [U(cc_macro_count)]
    jae .missing
    mov di, bx
    call same
    je .done
    add bx, CC_MACRO_RECORD_BYTES
    inc cx
%endif
    jmp .next
.missing:
    stc
.done:
    pop di
    pop si
    ret

%ifdef CF_COMMAND_OVERLAYS
; Return the literal address in DX and its byte length in AX.
cc_string_macro:
    push si
    call cc_macro_identifier
    jc .missing
    call cc_lookup_macro
    jc .missing
    cmp byte [bx+CC_MACRO_KIND], 1
    jne .missing
    mov dx, [bx+CC_MACRO_VALUE]
    mov bx, dx
    mov ax, [bx-2]
    add sp, 2
    clc
    ret
.missing:
    pop si
    stc
    ret
%endif

cc_macro_count db 0
%ifdef CF_COMMAND_OVERLAYS
cc_predefined_macros:
    dw 1
    db 0
    db "__286BSD__",0
    dw 1
    db 0
    db "__i286__",0
cc_predefined_macros_end:
%else
cc_define_token db "#define",0
%endif
; Check a system include and record its path in dependency mode.
cc_open_header:
    call skip_spaces
    cmp byte [si], '<'
    jne .missing
    inc si
%ifdef CF_COMMAND_OVERLAYS
    call cc_match_header
    jc .missing
    push si
    mov si, U(root_buffer_a)
    call cc_dependency_header
    pop si
    ret
%else
    push di
    call cc_match_header
    jnc .found
    pop di
.missing:
    stc
    ret
.found:
    push si
    push di
    mov di, U(root_buffer_a)
    mov si, U(cc_include_dir)
    call copy_string
    dec di
    pop si
    call copy_string
    mov byte [di-2], 0
    mov si, U(root_buffer_a)
    call open_file
    pop si
    pop di
    ret
%endif
%ifdef CF_COMMAND_OVERLAYS
.missing:
    stc
    ret
%endif

; Resolve CF headers through the root filesystem catalog.
cc_match_header:
%ifdef CF_COMMAND_OVERLAYS
    push di
    push si
    mov dx, si
    mov di, U(root_buffer_a)
    mov si, U(cc_include_dir)
    call copy_string
    dec di
    mov si, dx
.name:
    lodsb
    cmp al, '>'
    je .lookup
    cmp al, ' '
    jbe .invalid
    cmp di, U(root_buffer_a)+FILE_NAME
    jae .invalid
    stosb
    jmp .name
.lookup:
    mov byte [di], 0
    push si
    mov si, U(root_buffer_a)
    call file_kind
    pop bx
    jc .invalid
    cmp dx, FS_DIR
    je .invalid
    pop si
    mov si, bx
    pop di
    clc
    ret
.invalid:
    pop si
    pop di
    stc
    ret
%else
    mov di, U(cc_headers)
.next:
    mov bx, di
    call asm_prefix
    jnc .done
.skip:
    mov al, [di]
    inc di
    test al, al
    jnz .skip
    cmp byte [di], 0
    jne .next
    stc
.done:
    ret
%endif

cc_include_dir db "/usr/include/",0

