%define GREP_EXTENDED 32
%ifdef CF_COMMAND_OVERLAYS
    %define FILTER_READ_EOF .read_done
    %define FILTER_READ_STOP .read_done
%else
    %define FILTER_READ_EOF .result
    %define FILTER_READ_STOP .status
%endif

cmd_grep:
    mov byte [U(grep_flags)], 0
    mov word [U(grep_lineno)], 0
    mov word [U(grep_lineno)+2], 0
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(grep_pattern_ready)], 0
%endif
.options:
    cmp byte [si], '-'
    jne .pattern
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si+1], ' '
    jbe .pattern
    cmp byte [si+1], '-'
    jne .short_flags
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    jmp .pattern
.short_flags:
%endif
    inc si
.flag:
    lodsb
    cmp al, ' '
    je .next_option
%ifdef CF_COMMAND_OVERLAYS
    test al, al
    jz .options_end
    cmp al, 9
    je .next_option
    cmp al, 'F'
    je .fixed
    cmp al, 'x'
    je .whole
    cmp al, 'e'
    je .named_pattern
%endif
    mov di, U(grep_options)
    mov cx, grep_options_end-grep_options
    repne scasb
    jne .usage
    mov al, 1
    shl al, cl
    or [U(grep_flags)], al
    jmp .flag
.next_option:
    call skip_spaces
    jmp .options
%ifdef CF_COMMAND_OVERLAYS
.fixed:
    and byte [U(grep_flags)], ~GREP_EXTENDED
    jmp .flag
.whole:
    mov byte [U(grep_whole_line)], 1
    jmp .flag
.named_pattern:
    cmp byte [U(grep_pattern_ready)], 0
    jne .usage
    call skip_spaces
    call grep_decode_pattern
    jc .usage
    mov byte [U(grep_pattern_ready)], 1
    jmp .next_option
.options_end:
    dec si
%endif
.pattern:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(grep_pattern_ready)], 0
    jne .prepare
    call grep_decode_pattern
    jc .usage
.prepare:
    mov word [U(search_term)], U(rx_pattern)
    test byte [U(grep_flags)], GREP_EXTENDED
    jz .input
    call rx_compile
    jc .bad_pattern
.input:
    call skip_spaces
    cmp byte [si], 0
    je .select_input
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.select_input:
    call disk_input_operand
.file:
%else
    cmp byte [si], 0
    je .usage
    call split_argument
    jnc .term
    mov bx, U(pipe_name)
.term:
    mov [U(search_term)], si
    mov si, bx
    call skip_spaces
%endif
    mov byte [U(search_found)], 0
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(filter_line_handler)], U(grep_line)
    mov word [U(filter_line_limit_msg)], U(grep_long_line)
    call .read_input
    test ax, ax
    jnz .done
    jmp .result
.read_input:
%endif
    push si
    cmp byte [si], 0
    je .buffered
    cmp word [si], '-'
    je .buffered
    call resolve_path
    jc .buffered
    call stream_open
    jc .buffered
    pop si
    mov di, U(cc_source)
.chunk:
    push di
    call [U(stream_read)]
    pop di
    jc file_error
    jcxz .last
.byte:
    cmp di, U(cc_source)+CC_SOURCE_MAX+1
    jae .long_line
    lodsb
    stosb
    cmp al, 10
    jne .advance
    push si
    push cx
    call .emit_buffer
    pop cx
    pop si
%ifdef CF_ROOT
    jc FILTER_READ_STOP
%endif
    mov di, U(cc_source)
.advance:
    loop .byte
    jmp .chunk
.last:
    cmp di, U(cc_source)
    je FILTER_READ_EOF
    call .emit_buffer
    jmp FILTER_READ_EOF
.emit_buffer:
    mov si, U(cc_source)
    mov cx, di
    sub cx, si
%ifdef CF_COMMAND_OVERLAYS
    jmp word [U(filter_line_handler)]
%else
    jmp grep_line
%endif
.buffered:
    pop si
    call open_file
    jc file_error
    jcxz FILTER_READ_EOF
.line:
    mov di, si
    mov al, 10
    repne scasb
    push di
    push cx
    mov cx, di
    sub cx, si
%ifdef CF_COMMAND_OVERLAYS
    call word [U(filter_line_handler)]
%else
    call grep_line
%endif
    pop cx
    pop si
%ifdef CF_ROOT
    jc FILTER_READ_STOP
%endif
    jcxz FILTER_READ_EOF
    jmp .line
%ifdef CF_COMMAND_OVERLAYS
.read_done:
    xor ax, ax
    ret
%endif
.result:
%ifdef CF_ROOT
    mov al, [U(grep_flags)]
    and al, GREP_QUIET | GREP_COUNT
    cmp al, GREP_COUNT
    jne .status
    mov ax, [U(grep_lineno)]
    mov dx, [U(grep_lineno)+2]
    call print_dword
    say newline
.status:
%endif
    xor ax, ax
    cmp byte [U(search_found)], 0
    jne .done
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(grep_flags)], GREP_MANUAL
    jz .no_match
    say man_no_match
    xor ax, ax
.no_match:
%endif
    inc ax
.done:
    ret
.usage:
    say grep_usage
    mov ax, 2
    ret
.long_line:
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(filter_line_limit_msg)]
    call print
%else
    say grep_long_line
%endif
    mov ax, 2
    ret
%ifdef CF_COMMAND_OVERLAYS
.bad_pattern:
    say grep_bad_pattern
    mov ax, 2
    ret
%endif
%undef FILTER_READ_EOF
%undef FILTER_READ_STOP
%ifdef CF_COMMAND_OVERLAYS
filter_read_lines equ overlay_grep.read_input
filter_line_handler dw 0
filter_line_limit_msg dw 0
%endif

; Carry stops the input reader immediately after a quiet match.
grep_line:
%ifdef CF_ROOT
    test byte [U(grep_flags)], GREP_COUNT
    jnz .match
%endif
    add word [U(grep_lineno)], 1
    adc word [U(grep_lineno)+2], 0
.match:
    push si
    push cx
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(grep_flags)], GREP_NAME
    jnz .name
    test byte [U(grep_flags)], GREP_EXTENDED
    jz .literal
    call rx_match
    jmp .tested
.name:
    call grep_name_match
    jmp .tested
.literal:
    cmp byte [U(grep_whole_line)], 0
    je .contains
    call grep_match_whole
    jmp .tested
.contains:
%endif
    call contains_text
.tested:
    pushf
    test byte [U(grep_flags)], GREP_INVERT
    jnz .inverted
    popf
    jc .skip
    jmp .selected
.inverted:
    popf
    jnc .skip
.selected:
    mov byte [U(search_found)], 1
%ifdef CF_ROOT
    test byte [U(grep_flags)], GREP_QUIET
    jnz .quiet_match
    test byte [U(grep_flags)], GREP_COUNT
    jnz .count_match
%endif
    test byte [U(grep_flags)], GREP_NUMBER
    jz .output
    mov ax, [U(grep_lineno)]
    mov dx, [U(grep_lineno)+2]
    call print_dword
    mov al, ':'
    call print_char
.output:
    pop cx
    pop dx
%ifdef CF_ROOT
    call write_span
    clc
    ret
.count_match:
    add word [U(grep_lineno)], 1
    adc word [U(grep_lineno)+2], 0
%else
    jmp write_span
%endif
.skip:
    add sp, 4
%ifdef CF_ROOT
    clc
    ret
.quiet_match:
    add sp, 4
    stc
%endif
    ret

%ifdef CF_COMMAND_OVERLAYS
grep_decode_pattern:
    cmp byte [si], 0
    je .invalid
    mov di, U(rx_pattern)
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .done
    jz .end
    cmp di, U(rx_pattern)+LINE_MAX
    jae .invalid
    stosb
    jmp .byte
.end:
    stosb
    clc
.done:
    ret
.invalid:
    stc
    ret

; BX is the byte just beyond the line's content, without LF or CRLF.
grep_text_end:
    mov bx, si
    add bx, cx
    jcxz .done
    cmp byte [bx-1], 10
    jne .done
    dec bx
    cmp bx, si
    je .done
    cmp byte [bx-1], 13
    jne .done
    dec bx
.done:
    ret

grep_match_whole:
    call grep_text_end
    mov di, bx
    mov bx, [U(search_term)]
.byte:
    mov al, [bx]
    test al, al
    jz .end
    cmp si, di
    je .miss
    mov ah, [si]
    test byte [U(grep_flags)], GREP_INSENSITIVE
    jz .compare
    call grep_lower
    xchg al, ah
    call grep_lower
.compare:
    cmp al, ah
    jne .miss
    inc bx
    inc si
    jmp .byte
.end:
    cmp si, di
    je .match
.miss:
    stc
    ret
.match:
    clc
    ret

grep_pattern_ready db 0
grep_whole_line db 0

; A whatis line starts with its exact name followed by a section in parentheses.
grep_name_match:
    mov bx, [U(search_term)]
.compare:
    jcxz .miss
    mov al, [bx]
    test al, al
    jz .section
    call grep_lower
    mov ah, al
    lodsb
    call grep_lower
    cmp al, ah
    jne .miss
    inc bx
    loop .compare
    jmp .miss
.section:
    cmp byte [si], '('
    jne .miss
    clc
    ret
.miss:
    stc
    ret
%endif

%macro grep_data 0
grep_lineno dd 0
; The rightmost option corresponds to bit zero in grep_flags.
grep_options:
%ifdef CF_COMMAND_OVERLAYS
    db "E"
%endif
%ifdef CF_ROOT
    db "qc"
%endif
    db "ivn"
grep_options_end:
%assign grep_max_bytes CC_SOURCE_MAX+1
%defstr grep_max_text grep_max_bytes
grep_long_line db "grep: line exceeds ",grep_max_text," bytes",13,10,0
%endmacro

%macro grep_usage_data 0
%ifdef CF_COMMAND_OVERLAYS
grep_usage db "usage: grep [-EFcinqvx] PATTERN [FILE]",13,10
           db "       grep [-EFcinqvx] -e PATTERN [FILE]",13,10,0
grep_bad_pattern db "grep: invalid or too complex expression",13,10,0
%elifdef CF_ROOT
grep_usage db "usage: grep [-cinqv] WORD [FILE]",13,10,0
%else
grep_usage db "usage: grep [-inv] WORD [FILE]",13,10,0
%endif
%endmacro
