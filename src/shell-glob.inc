; Work on expanded words, then put the result back in the buffer that
; survives loading the selected command's overlay.
expand_pathnames:
    mov si, U(shell_expanded)
    test byte [U(script_options)], SCRIPT_NOGLOB
    jnz ok
    call command_list_raw
    mov si, U(shell_expanded)
    jnc ok
    mov di, U(var_input)
    mov byte [U(glob_first_word)], 1
.next_word:
    mov al, [si]
    test al, al
    jz .done
    cmp al, ' '
    ja .word
    call glob_output_byte
    jc .error
    inc si
    jmp .next_word
.word:
    mov [U(glob_word)], si
    xor dx, dx
.measure:
    call shell_arg_byte
    jc .original_line
    jnz .measure
    mov [U(glob_word_end)], si
    xor al, al
    xchg al, [U(glob_first_word)]
    test al, al
    jnz .copy
    call glob_expand_word
    jc .error
    test ax, ax
    jz .next_word
.copy:
    mov si, [U(glob_word)]
    mov cx, [U(glob_word_end)]
    sub cx, si
.copy_byte:
    lodsb
    call glob_output_byte
    jc .error
    loop .copy_byte
    jmp .next_word
.done:
    mov byte [di], 0
    mov si, U(var_input)
    mov di, U(shell_expanded)
    call copy_string
.original_line:
    mov si, U(shell_expanded)
    jmp ok
.error:
    say glob_too_long
    mov ax, 2
    ret

; Only unprotected wildcard bytes can match the final path component.
; Any directory prefix is decoded and copied verbatim into the result.
glob_expand_word:
    mov si, [U(glob_word)]
    push di
    mov bp, U(var_name)
    mov [U(glob_prefix)], bp
    mov di, U(glob_pattern)
    xor bx, bx
    xor dx, dx
.scan:
    call shell_arg_byte
    jc .no_match
    jz .scanned
    mov [ds:bp], al
    inc bp
    cmp al, '/'
    jne .pattern
    test bl, bl
    jnz .no_match
    mov [U(glob_prefix)], bp
    mov di, U(glob_pattern)
    jmp .scan
.pattern:
    cmp al, '*'
    je .metachar
    cmp al, '?'
    je .metachar
    cmp al, '['
    je .metachar
    cmp al, 92
    je .escape
    test dx, dx
    jz .pattern_byte
    cmp al, ']'
    je .escape
    cmp al, '-'
    je .escape
    cmp al, '!'
    jne .pattern_byte
    jmp .escape
.metachar:
    test dx, dx
    jnz .escape
    mov bl, 1
.pattern_byte:
    stosb
    jmp .scan
.escape:
    mov byte [di], 92
    inc di
    jmp .pattern_byte
.scanned:
    test bl, bl
    jz .no_match
    mov byte [di], 0
    mov di, [U(glob_prefix)]
    mov byte [di], 0
    mov si, U(var_name)
    call resolve_path
    jc .no_match
    call lookup_directory
    jc .no_match
    mov word [U(glob_head)], 0
    mov word [U(glob_next)], U(glob_records)
    mov byte [U(ls_directory_only)], 0
    mov word [U(listing_consumer)], U(glob_match_entry)
    mov si, U(var_name)
    call ls_list
    mov word [U(listing_consumer)], 0
    pop di
    mov bx, [U(glob_head)]
    test bx, bx
    jz .literal
.emit:
    mov al, '"'
    call glob_output_byte
    jc .error
    mov si, U(var_name)
    call glob_quote_text
    jc .error
    lea si, [bx+2]
    call glob_quote_text
    jc .error
    mov al, '"'
    call glob_output_byte
    jc .error
    mov bx, [bx]
    test bx, bx
    jz .expanded
    mov al, ' '
    call glob_output_byte
    jnc .emit
.error:
    stc
    ret
.no_match:
    pop di
.literal:
    mov ax, 1
    clc
    ret
.expanded:
    mov si, [U(glob_word_end)]
    jmp ok

glob_quote_text:
    lodsb
    test al, al
    jz .done
    cmp al, '"'
    je .escape
    cmp al, 92
    jne .literal
.escape:
    push ax
    mov al, 92
    call glob_output_byte
    pop ax
    jc .done
.literal:
    call glob_output_byte
    jnc glob_quote_text
.done:
    ret

; Each quoted result needs at least three bytes. The fixed-size records
; fit in the source buffer up to the number that could fit on a line.
glob_match_entry:
    pusha
    cmp byte [si], '.'
    jne .pattern
    cmp byte [U(glob_pattern)], '.'
    jne .done
.pattern:
    push si
    mov di, U(glob_pattern)
    call glob_path_match
    pop si
    jc .done
    mov bp, [U(glob_next)]
    cmp bp, U(glob_records)+(LINE_MAX/3+1)*(FILE_NAME+2)
    jae .done
    lea di, [bp+2]
    call copy_string
    mov bx, U(glob_head)
.position:
    mov di, [bx]
    test di, di
    jz .insert
    inc di
    inc di
    lea si, [bp+2]
.compare:
    lodsb
    cmp al, [di]
    jb .insert
    ja .advance
    inc di
    test al, al
    jnz .compare
    jmp .done
.advance:
    mov bx, [bx]
    jmp .position
.insert:
    mov ax, [bx]
    mov [bp], ax
    mov [bx], bp
    add word [U(glob_next)], FILE_NAME+2
.done:
    popa
    xor ax, ax
    ret

glob_output_byte:
    cmp di, U(var_input)+LINE_MAX
    jae .full
    stosb
    clc
    ret
.full:
    stc
    ret

%include "glob.inc"
shell_glob glob_path_match, 1, 0
%unmacro shell_glob 3
glob_pattern equ cc_source
glob_records equ glob_pattern+2*LINE_MAX+1
%if glob_records+(LINE_MAX/3+1)*(FILE_NAME+2) > var_value
    %error Shell pathname expansion overlaps the variable value buffer
%endif
glob_word dw 0
glob_word_end dw 0
glob_prefix dw 0
glob_head dw 0
glob_next dw 0
glob_first_word db 0
glob_too_long db "sh: pathname expansion too long",13,10,0
