%define GREP_EXTENDED 32

cmd_grep:
    mov byte [U(grep_flags)], 0
    mov word [U(grep_lineno)], 0
    mov word [U(grep_lineno)+2], 0
.options:
    cmp byte [si], '-'
    jne .pattern
    inc si
.flag:
    lodsb
    cmp al, ' '
    je .next_option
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
.pattern:
    cmp byte [si], 0
    je .usage
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(grep_flags)], GREP_EXTENDED
    jnz .regex
%endif
    call split_argument
    jnc .term
    mov bx, U(pipe_name)
.term:
    mov [U(search_term)], si
    mov si, bx
%ifdef CF_COMMAND_OVERLAYS
    jmp .input
.regex:
    call rx_compile_argument
    jc .bad_pattern
.input:
%endif
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    call disk_input_operand
.file:
%endif
    mov byte [U(search_found)], 0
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
    jc .status
%endif
    mov di, U(cc_source)
.advance:
    loop .byte
    jmp .chunk
.last:
    cmp di, U(cc_source)
    je .result
    call .emit_buffer
    jmp .result
.emit_buffer:
    mov si, U(cc_source)
    mov cx, di
    sub cx, si
    jmp grep_line
.buffered:
    pop si
    call open_file
    jc file_error
    jcxz .result
.line:
    mov di, si
    mov al, 10
    repne scasb
    push di
    push cx
    mov cx, di
    sub cx, si
    call grep_line
    pop cx
    pop si
%ifdef CF_ROOT
    jc .status
%endif
    jcxz .result
    jmp .line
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
    say grep_long_line
    mov ax, 2
    ret
%ifdef CF_COMMAND_OVERLAYS
.bad_pattern:
    say grep_bad_pattern
    mov ax, 2
    ret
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
grep_usage db "usage: grep [-Ecinqv] PATTERN [FILE]",13,10,0
grep_bad_pattern db "grep: invalid or too complex expression",13,10,0
%elifdef CF_ROOT
grep_usage db "usage: grep [-cinqv] WORD [FILE]",13,10,0
%else
grep_usage db "usage: grep [-inv] WORD [FILE]",13,10,0
%endif
%endmacro
