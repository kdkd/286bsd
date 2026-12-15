%define GREP_REGEX 32
%ifdef CF_COMMAND_OVERLAYS
    %define GREP_SHOW_PATH 1
    %define GREP_HIDE_PATH 2
    %define GREP_LIST_PATH 4
    %define GREP_SUPPRESS_ERRORS 8
    %define GREP_LIMIT 16
    %define GREP_LIST_WITHOUT_MATCH 32
    %define GREP_LINE_BOUNDARY 1
    %define GREP_WORD_BOUNDARY 2
    %define FILTER_READ_EOF .read_done
    %define FILTER_READ_STOP .read_done
%else
    %define FILTER_READ_EOF .result
    %define FILTER_READ_STOP .status
%endif

cmd_grep:
    mov byte [U(grep_flags)], 0
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(grep_pattern_ready)], 0
    mov byte [U(grep_output_flags)], 0
    mov byte [U(grep_pattern_mode)], 'G'
%else
    mov word [U(grep_lineno)], 0
    mov word [U(grep_lineno)+2], 0
%endif
.options:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, si
    xor dx, dx
    call shell_arg_byte
    cmp al, '-'
    jne .pattern_word
    call shell_arg_byte
    jc .usage
    jz .pattern_word
    cmp al, '-'
    jne .flag_byte
    call shell_arg_byte
    jc .usage
    jnz .usage
    call skip_spaces
    jmp .pattern
.pattern_word:
    mov si, bx
    jmp .pattern
.flag:
    call shell_arg_byte
    jc .usage
    jz .next_option
.flag_byte:
%else
    cmp byte [si], '-'
    jne .pattern
    inc si
.flag:
    lodsb
    cmp al, ' '
    je .next_option
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 'F'
    je .regex_option
    cmp al, 'E'
    je .regex_option
    cmp al, 'G'
    je .regex_option
    cmp al, 'x'
    je .whole
    cmp al, 'w'
    je .word_match
    cmp al, 'e'
    je .named_pattern
    cmp al, 'h'
    je .hide_path
    cmp al, 'H'
    je .show_path
    cmp al, 'l'
    je .list_path
    cmp al, 'L'
    je .list_without_match
    cmp al, 'm'
    je .match_limit
    cmp al, 's'
    je .suppress_errors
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
.regex_option:
    mov [U(grep_pattern_mode)], al
    jmp .flag
.whole:
    or byte [U(grep_boundaries)], GREP_LINE_BOUNDARY
    jmp .flag
.word_match:
    or byte [U(grep_boundaries)], GREP_WORD_BOUNDARY
    jmp .flag
.hide_path:
    or byte [U(grep_output_flags)], GREP_HIDE_PATH
    jmp .flag
.show_path:
    and byte [U(grep_output_flags)], ~GREP_HIDE_PATH
    or byte [U(grep_output_flags)], GREP_SHOW_PATH
    jmp .flag
.list_without_match:
    or byte [U(grep_output_flags)], GREP_LIST_WITHOUT_MATCH
.list_path:
    or byte [U(grep_output_flags)], GREP_LIST_PATH
    jmp .flag
.suppress_errors:
    or byte [U(grep_output_flags)], GREP_SUPPRESS_ERRORS
    jmp .flag
.match_limit:
    call grep_flag_argument
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call parse_decimal_count
    jc .invalid_limit
    cmp byte [si], 0
    pop si
    jne .usage
    mov [U(grep_max_matches)], ax
    mov [U(grep_max_matches)+2], dx
    or byte [U(grep_output_flags)], GREP_LIMIT
    jmp .options
.invalid_limit:
    pop si
    jmp .usage
.named_pattern:
    cmp byte [U(grep_pattern_ready)], 0
    jne .usage
    call grep_flag_argument
    call grep_decode_pattern
    jc .usage
    mov byte [U(grep_pattern_ready)], 1
    jmp .next_option
%endif
.pattern:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(grep_pattern_ready)], 0
    jne .prepare
    call grep_decode_pattern
    jc .usage
.prepare:
    mov word [U(search_term)], U(rx_pattern)
    cmp byte [U(grep_pattern_mode)], 'F'
    je .input
    cmp byte [U(grep_pattern_mode)], 'E'
    je .compile
    call grep_basic_pattern
    jc .bad_pattern
    test ax, ax
    jz .input
.compile:
    or byte [U(grep_flags)], GREP_REGEX
    call rx_compile
    jc .bad_pattern
.input:
    call skip_spaces
    xor dx, dx
    cmp byte [si], 0
    je .select_input
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    je .select_input
    or byte [U(grep_output_flags)], GREP_SHOW_PATH
    mov byte [U(grep_file_status)], 1
.multiple:
    push si
    call .select_input
    pop si
    test ax, ax
    jnz .failed_file
    test byte [U(grep_flags)], GREP_QUIET
    jnz .done
    cmp byte [U(grep_file_status)], 2
    je .next_file
    mov byte [U(grep_file_status)], 0
    jmp .next_file
.failed_file:
    cmp ax, 2
    jne .next_file
    mov byte [U(grep_file_status)], 2
.next_file:
    cmp byte [si], 0
    je .file_status
    call shell_path_word
    jnc .multiple
    jmp .usage
.file_status:
    xor ax, ax
    mov al, [U(grep_file_status)]
    ret
.select_input:
    mov si, dx
    test si, si
    jnz .check_dash
    mov si, U(empty_string)
    jmp .standard_input
.check_dash:
    cmp word [si], '-'
    jne .input_name
.standard_input:
    mov dx, U(grep_standard_input)
.input_name:
    mov [U(grep_input_name)], dx
    call disk_input_operand
.file:
    mov word [U(grep_lineno)], 0
    mov word [U(grep_lineno)+2], 0
    mov ax, [U(grep_max_matches)]
    mov [U(grep_matches_left)], ax
    mov ax, [U(grep_max_matches)+2]
    mov [U(grep_matches_left)+2], ax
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
    mov ax, U(cc_source)+CC_SOURCE_MAX+1
.read_limited:
    mov [U(filter_input_end)], ax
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
%ifdef CF_COMMAND_OVERLAYS
    call grep_skip_input
    jc .read_done
%endif
    mov di, U(cc_source)
.chunk:
    push di
    call [U(stream_read)]
    pop di
%ifdef CF_COMMAND_OVERLAYS
    jc .read_error
%else
    jc file_error
%endif
    jcxz .last
.byte:
%ifdef CF_COMMAND_OVERLAYS
    cmp di, [U(filter_input_end)]
%else
    cmp di, U(cc_source)+CC_SOURCE_MAX+1
%endif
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
%ifdef CF_COMMAND_OVERLAYS
    jc .read_error
    call grep_skip_input
    jc .read_done
%else
    jc file_error
%endif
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
.read_error:
    cmp word [U(filter_line_handler)], U(grep_line)
    jne file_error
    test byte [U(grep_output_flags)], GREP_SUPPRESS_ERRORS
    jnz .read_status
    cmp word [U(grep_input_name)], 0
    je .input_error
    say grep_read_error
    mov si, [U(grep_input_name)]
    call print
    say newline
    jmp .read_status
.input_error:
    call file_error
.read_status:
    mov ax, 2
    ret
%endif
.result:
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(grep_flags)], GREP_QUIET
    jnz .status
    test byte [U(grep_output_flags)], GREP_LIST_PATH
    jnz .report_path
%endif
    mov al, [U(grep_flags)]
    and al, GREP_QUIET | GREP_COUNT
    cmp al, GREP_COUNT
    jne .status
%ifdef CF_COMMAND_OVERLAYS
    call grep_print_prefix
%endif
    mov ax, [U(grep_lineno)]
    mov dx, [U(grep_lineno)+2]
    call print_dword
    say newline
%ifdef CF_COMMAND_OVERLAYS
    jmp .status
.report_path:
    mov al, [U(grep_output_flags)]
    and al, GREP_LIST_WITHOUT_MATCH
    shr al, 5
    xor al, [U(search_found)]
    je .status
    mov si, [U(grep_input_name)]
    test si, si
    jnz .print_path
    mov si, U(grep_standard_input)
.print_path:
    call print
    say newline
%endif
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
filter_read_limited equ overlay_grep.read_limited
filter_input_end dw 0
filter_line_handler dw 0
filter_line_limit_msg dw 0
grep_input_name dw 0
grep_output_flags db 0
grep_file_status db 0
grep_max_matches dd 0
grep_matches_left dd 0
grep_read_error db "grep: cannot read ",0
grep_standard_input db "(standard input)",0

; A zero match limit still opens the input and reports open failures.
grep_skip_input:
    cmp word [U(filter_line_handler)], U(grep_line)
    jne .continue
    test byte [U(grep_output_flags)], GREP_LIMIT
    jz .continue
    push ax
    mov ax, [U(grep_matches_left)]
    or ax, [U(grep_matches_left)+2]
    pop ax
    jnz .continue
    stc
    ret
.continue:
    clc
    ret

grep_print_prefix:
    mov al, [U(grep_output_flags)]
    and al, GREP_SHOW_PATH | GREP_HIDE_PATH
    cmp al, GREP_SHOW_PATH
    jne .done
    mov si, [U(grep_input_name)]
    call print
    mov al, ':'
    call print_char
.done:
    ret
%endif

; Carry stops the input reader once the output mode has enough matches.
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
    test byte [U(grep_flags)], GREP_REGEX
    jz .literal
    call rx_match
    jmp .tested
.name:
    call grep_name_match
    jmp .tested
.literal:
    test byte [U(grep_boundaries)], GREP_LINE_BOUNDARY
    jz .contains
    call grep_match_whole
    jmp .tested
.contains:
    test byte [U(grep_boundaries)], GREP_WORD_BOUNDARY
    jz .substring
    call grep_match_word
    jmp .tested
.substring:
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
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(grep_output_flags)], GREP_LIST_PATH
    jnz .quiet_match
%endif
    test byte [U(grep_flags)], GREP_COUNT
    jnz .count_match
%endif
%ifdef CF_COMMAND_OVERLAYS
    call grep_print_prefix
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
%ifdef CF_COMMAND_OVERLAYS
    jmp .selected_done
%else
    clc
    ret
%endif
.count_match:
    add word [U(grep_lineno)], 1
    adc word [U(grep_lineno)+2], 0
%ifdef CF_COMMAND_OVERLAYS
    add sp, 4
.selected_done:
    test byte [U(grep_output_flags)], GREP_LIMIT
    jz .continue
    sub word [U(grep_matches_left)], 1
    sbb word [U(grep_matches_left)+2], 0
    mov ax, [U(grep_matches_left)]
    or ax, [U(grep_matches_left)+2]
    jnz .continue
    stc
    ret
%endif
%else
    jmp write_span
%endif
.skip:
    add sp, 4
%ifdef CF_ROOT
.continue:
    clc
    ret
.quiet_match:
    add sp, 4
    stc
%endif
    ret

%ifdef CF_COMMAND_OVERLAYS
; Preserve the quote around the rest of an option's attached argument.
grep_flag_argument:
    test dl, dl
    jz skip_spaces
    mov bx, si
    push dx
    call shell_arg_byte
    pop dx
    jz skip_spaces
    lea si, [bx-1]
    mov [si], dl
    ret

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

; Translate only the operators that differ from extended regexps.
; Return zero for a literal pattern so long words use the string matcher.
grep_basic_pattern:
    push si
    mov si, U(rx_pattern)
    lodsb
    cmp al, '^'
    je .normalize
    cmp al, '*'
    je .scan
    dec si
.scan:
    lodsb
    test al, al
    jz .last
    mov di, U(grep_basic_specials)
    mov cx, 4
    repne scasb
    jne .scan
.normalize:
    mov si, U(rx_pattern)
    mov di, U(root_buffer_a)
    call copy_string
    mov si, U(root_buffer_a)
    mov di, U(rx_pattern)
    mov bh, 1                  ; 1 at branch start, 2 after an anchor.
.byte:
    lodsb
    test al, al
    jz .finish
    cmp al, '['
    je .class
    cmp al, 92
    je .escaped
    cmp al, '.'
    je .ordinary
    cmp al, '$'
    je .end_anchor
    cmp al, '^'
    je .start_anchor
    cmp al, '*'
    je .repeat
    call rx_extended_operator
    je .protect
    jmp .ordinary
.start_anchor:
    cmp bh, 1
    jne .protect
    mov bh, 2
    jmp .store
.repeat:
    test bh, bh
    jz .ordinary
    jmp .protect
.end_anchor:
    cmp byte [si], 0
    je .ordinary
    cmp word [si], 0x295c       ; \)
    je .ordinary
    cmp word [si], 0x7c5c       ; \|
    je short .ordinary
    jmp .protect
.escaped:
    lodsb
    test al, al
    jz short .invalid
    call rx_extended_operator
    jne .protect
    cmp al, '('
    je .branch
    cmp al, '|'
    jne .ordinary
.branch:
    mov bh, 1
    jmp .store
.protect:
    push ax
    mov al, 92
    call .emit
    pop ax
    jc .invalid
    jmp .ordinary
.class:
    call .emit
    jc .invalid
    cmp byte [si], '^'
    jne .class_item
    lodsb
    call .emit
    jc .invalid
.class_item:
    cmp word [si], '[:'
    je .class_name
    lodsb
    test al, al
    jz .invalid
    cmp al, 92
    jne .class_byte
    call .emit
    jc .invalid
    lodsb
    test al, al
    jz .invalid
.class_byte:
    call .emit
    jc .invalid
    cmp byte [si], ']'
    jne .class_item
    lodsb
    jmp .ordinary
.class_name:
    lodsb
    call .emit
    jc .invalid
    lodsb
    call .emit
    jc .invalid
.class_name_byte:
    lodsb
    test al, al
    jz .invalid
    call .emit
    jc .invalid
    cmp al, ':'
    jne .class_name_byte
    cmp byte [si], ']'
    jne .invalid
    lodsb
    jmp .class_byte
.ordinary:
    xor bh, bh
.store:
    call .emit
    jnc .byte
.invalid:
    pop si
    stc
    ret
.emit:
    cmp di, U(rx_pattern)+LINE_MAX
    jae .too_long
    stosb
    clc
    ret
.too_long:
    stc
    ret
.finish:
    stosb
    mov ax, 1
    pop si
    clc
    ret
.last:
    cmp si, U(rx_pattern)+1
    je .literal_pattern
    cmp byte [si-2], '$'
    je .normalize
.literal_pattern:
    xor ax, ax
    pop si
    ret

grep_basic_specials db ".[*", 92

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

grep_match_word:
    push bp
    mov bp, si
    call grep_text_end
    mov di, bx
.find:
    mov cx, di
    sub cx, si
    jnz .contains
    mov bx, [U(search_term)]
    cmp byte [bx], 0
    jne .miss
    jmp .left
.contains:
    call contains_text
    jc .miss
.left:
    cmp si, bp
    je .right
    mov al, [si-1]
    call grep_word_byte
    jc .next
.right:
    sub bx, [U(search_term)]
    add bx, si
    cmp bx, di
    je .match
    mov al, [bx]
    call grep_word_byte
    jnc .match
.next:
    cmp si, di
    je .miss
    inc si
    jmp .find
.match:
    pop bp
    clc
    ret
.miss:
    pop bp
    stc
    ret

; Carry marks an ASCII word byte. Leave the candidate pointers intact.
grep_word_byte:
    cmp al, '_'
    je .word
    cmp al, '0'
    jb .other
    cmp al, '9'
    jbe .word
    or al, 0x20
    sub al, 'a'
    cmp al, 'z'-'a'+1
    ret
.word:
    stc
    ret
.other:
    clc
    ret

grep_pattern_ready db 0
grep_boundaries db 0
grep_pattern_mode db 0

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
grep_usage db "usage: grep [-EFGHLchilnqsvwx] [-m COUNT] PATTERN [FILE ...]",13,10
           db "       grep [-EFGchilnqsvx] [-m COUNT] -e PATTERN [FILE ...]",13,10,0
grep_bad_pattern db "grep: invalid or too complex expression",13,10,0
%elifdef CF_ROOT
grep_usage db "usage: grep [-cinqv] WORD [FILE]",13,10,0
%else
grep_usage db "usage: grep [-inv] WORD [FILE]",13,10,0
%endif
%endmacro
