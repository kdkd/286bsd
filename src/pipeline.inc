; Each stage runs to completion into a bounded buffer before the next starts.
; Operators are recognized as separate words, so C source can contain > and |.
%ifdef CF_COMMAND_OVERLAYS
    %define PIPE_MAX 7          ; Eight commands, seven connecting pipes.
    %define SUBSTITUTION_RUNNING 1
    %define SUBSTITUTION_INVALID 2
    %define SUBSTITUTION_CAPTURED 3
%else
    %define PIPE_MAX 3
%endif

run_line:
    mov si, U(line)
run_line_from:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    cmp word [U(script_here_length)], 0
    jne run_line_pipeline
    jmp run_command_list
run_line_segment:
    call probe_substitution
    jnc run_line_pipeline
    call substitute_assignment
    jmp script_check_failure
run_line_pipeline:
    call run_time_pipeline
    cmp word [U(script_here_length)], 0
    jne .drop
    cmp word [U(pipe_length)], PIPE_CAPACITY
    jbe .done
.drop:
    call drop_script_input
.done:
    ret

eval_run:
    mov byte [U(eval_active)], 1
    call run_line_from
    mov byte [U(eval_active)], 0
    ret

eval_active db 0

; AX is the exit status. Carry denotes invalid pipeline syntax.
; Keep the samples on the stack so timed shell code can itself use time.
run_time_pipeline:
    call skip_spaces
    call pipeline_bang
    jc .negate
    cmp word [si], 'ti'
    jne .ordinary
    cmp word [si+2], 'me'
    jne .ordinary
    cmp byte [si+4], ' '
    ja .ordinary
    add si, 4
    call skip_spaces
    cmp byte [si], 0
    je .usage
    sys SYS_MONOTONIC
    push dx
    push ax
    push cx
    call run_time_pipeline
    pushf
    push ax
    sys SYS_MONOTONIC
    push dx
    push ax
    push cx
    mov si, sp
    call time_report
    add sp, 6
    pop ax
    pop dx
    add sp, 6
    push dx
    popf
    ret
.usage:
    mov cx, -1
    call time_report
    stc
    jmp .checked
.ordinary:
    call run_pipeline
.checked:
    pushf
    call script_check_failure
    popf
    ret
.negate:
    inc si
    call skip_spaces
    cmp byte [si], 0
    je .bad_prefix
    cmp byte [si], '|'
    je .bad_prefix
    call pipeline_bang
    jc .bad_prefix
    ; Tested pipelines bypass errexit, including in commands they source.
    mov al, 1
    xchg al, [U(script_test_context)]
    push ax
    call run_time_pipeline
    pop dx
    mov [U(script_test_context)], dl
    jc .checked
    neg ax
    sbb ax, ax
    inc ax
    clc
    ret
.bad_prefix:
    call pipeline_syntax
    jmp .checked

; Carry is set for an unquoted ! token at a command boundary.
pipeline_bang:
    cmp byte [si], '!'
    jne .ordinary
    cmp byte [si+1], ' '+1
    ret
.ordinary:
    clc
    ret

run_pipeline:
%endif
    mov [U(pipeline_origin)], si
    call reset_pipeline
    call parse_operators
    jc pipeline_syntax
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    xchg ax, [U(script_here_length)]
    test ax, ax
    jz .valid
    cmp word [U(input_redirect_path)], 0
    jne pipeline_syntax
.valid:
    ; Commands in the pipeline use their own flags. Report parse success.
    call .perform
    clc
    ret
.perform:
    test ax, ax
    jz .input_file
    dec ax
    mov [U(pipe_length)], ax
    mov word [U(input_redirect_path)], U(pipe_disk_name)
    cmp ax, PIPE_CAPACITY
    ja .here_disk
    mov cx, ax
    mov si, U(capture_output)
    call load_pipe_input
    jmp .ready
.here_disk:
    mov word [U(input_disk_path)], U(pipe_disk_name)
    jmp .ready
.input_file:
%endif
    mov si, [U(input_redirect_path)]
    test si, si
    jz .ready
%ifdef CF_COMMAND_OVERLAYS
    push si
    call open_file
    jc .disk_source
    cmp cx, PIPE_CAPACITY
    ja .large_input
    pop ax
    call load_pipe_input
    jmp .ready
.disk_source:
    pop si
    push si
    call resolve_path
    jc .input_error
    call stream_open
    jc .input_error
.large_input:
    pop si
    mov [U(input_disk_path)], si
    jmp .ready
.input_error:
    pop si
    jmp file_error
%else
    call open_file
    jc file_error
    cmp cx, PIPE_CAPACITY
    ja pipeline_overflow
    call load_pipe_input
%endif
.ready:
    mov si, [U(pipeline_origin)]
.stage:
    mov bx, [U(pipe_index)]
    cmp bx, [U(pipe_count)]
    jae .last
    shl bx, 1
    mov bx, [U(pipe_stages)+bx]
    mov [U(pipe_stage)], bx
    call capture_pipeline
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(input_disk_path)], 0
    cmp byte [U(substitution_active)], SUBSTITUTION_INVALID
    je substitute_syntax
    cmp byte [U(script_active)], 0
    je .captured
    cmp byte [U(script_stop)], 0
    je .captured
    mov ax, dx
    ret
.captured:
    test cx, cx
    jnz .spilled
%endif
    cmp ax, -1
    je pipeline_overflow
    mov cx, ax
    mov si, U(capture_output)
    call load_pipe_input
%ifdef CF_COMMAND_OVERLAYS
    jmp .advance
.spilled:
    mov [U(pipe_length)], ax
    mov byte [U(pipe_input_active)], 0
    mov word [U(input_disk_path)], U(pipe_disk_name)
.advance:
%endif
    mov si, [U(pipe_stage)]
    inc word [U(pipe_index)]
    jmp .stage
.last:
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(redirect_append)]
    test al, REDIRECT_STDERR | REDIRECT_QUIET
    jz .last_command
    and al, REDIRECT_QUIET
    xchg al, [U(stderr_to_null)]
    push ax
    call .last_command
    pop dx
    mov [U(stderr_to_null)], dl
    ret
.last_command:
    cmp byte [U(substitution_active)], 0
    jne capture_substitution
%endif
    cmp word [U(redirect_path)], 0
    jne .redirect
    jmp execute_line
.redirect:
    push si
    mov si, [U(redirect_path)]
    mov di, U(null_path)
    call same
    pop si
    je .discard
%ifdef CF_EXTENDED_IO
    push si
    mov si, [U(redirect_path)]
    call spool_target_path
    pop si
    jnc .spool
%endif
    call capture_command
    cmp ax, FILE_CAPACITY
    ja pipeline_overflow
    mov [U(redirect_length)], ax
    push dx                    ; preserve command status
    mov si, [U(redirect_path)]
    call update_file
    jc .write_error
    xor ax, ax
    test byte [U(redirect_append)], REDIRECT_APPEND
    je .offset
    mov ax, [di+FILE_LENGTH]
.offset:
    mov cx, [U(redirect_length)]
    mov dx, cx
    add dx, ax
    cmp dx, FILE_CAPACITY
    ja .write_error
    call mark_file_changed
    mov [di+FILE_LENGTH], dx
    add di, FILE_DATA
    add di, ax
    mov si, U(capture_output)
    rep movsb
    xor al, al
    stosb
    pop ax
    ; Redirections create files even if the command exits unsuccessfully.
    jmp commit_tmp
.write_error:
    pop dx
    jmp write_error
%ifdef CF_EXTENDED_IO
.spool:
    push si
    xor ax, ax
    mov al, [U(redirect_append)]
%ifdef CF_COMMAND_OVERLAYS
    and al, REDIRECT_APPEND | REDIRECT_STDERR
%endif
    mov si, ax
    mov cx, SPOOL_REDIRECT
    call spool_write_buffer
    pop si
    jnz write_error
    call execute_line
    push ax
    mov bx, 1
    sys SYS_CAPTURE
    test ax, ax
    pop ax
    jnz write_error
    jmp commit_tmp
%endif
.discard:
    mov bx, 2
%ifdef CF_COMMAND_OVERLAYS
    call capture_redirect_flags
%endif
    sys SYS_CAPTURE
    call execute_line
    push ax
    mov bx, 1
    sys SYS_CAPTURE
    pop ax
    ret

reset_pipeline:
    xor ax, ax
    mov [U(pipe_length)], ax
    mov [U(pipe_input_active)], al
    mov [U(pipe_stage)], ax
    mov [U(pipe_count)], ax
    mov [U(pipe_index)], ax
    mov [U(input_redirect_path)], ax
%ifdef CF_COMMAND_OVERLAYS
    mov [U(input_disk_path)], ax
%endif
    mov [U(redirect_path)], ax
    mov [U(redirect_append)], al
    ret

load_pipe_input:
    mov [U(pipe_length)], cx
    mov byte [U(pipe_input_active)], 1
    mov di, U(pipe_input)
    rep movsb
    mov byte [di], 0
    ret

capture_command:
    mov cx, -1
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
    call capture_redirect_flags
    jmp capture_begin
%endif
capture_start:
    xor bx, bx
capture_begin:
    sys SYS_CAPTURE
    call execute_line
    mov dx, ax
    mov bx, 1
    sys SYS_CAPTURE
    ret

%ifdef CF_COMMAND_OVERLAYS
capture_redirect_flags:
    test byte [U(redirect_append)], REDIRECT_STDERR
    jz .done
    or bx, CAPTURE_STDERR_FLAG
.done:
    ret

; Recognize file commands that can consume redirected input incrementally.
disk_input_command:
    push si
    mov dx, [bx+2]
    mov si, U(disk_input_commands)
.next:
    lodsw
    cmp ax, dx
    je .found
    test ax, ax
    jnz .next
    pop si
    stc
    ret
.found:
    pop si
    clc
    ret

disk_input_operand:
    cmp word [U(input_disk_path)], 0
    je .done
    cmp byte [si], 0
    je .use_input
    cmp word [si], '-'
    jne .done
.use_input:
    mov si, [U(input_disk_path)]
.done:
    ret

; Read a complete signed 16-bit integer for test and script exit.
shell_signed_integer:
    xor bx, bx
    xor di, di
    cmp byte [si], '+'
    je .sign
    cmp byte [si], '-'
    jne .start
    inc di
.sign:
    inc si
.start:
    cmp byte [si], 0
    je .bad
.digit:
    lodsb
    sub al, '0'
    cmp al, 9
    ja .bad
    cmp bx, 3276
    ja .bad
    xor ah, ah
    imul bx, bx, byte 10
    add bx, ax
    cmp bx, 0x7fff
    jbe .next
    cmp bx, 0x8000
    jne .bad
    test di, di
    jz .bad
.next:
    cmp byte [si], 0
    jne .digit
    mov ax, bx
    test di, di
    jz .done
    neg ax
.done:
    clc
    ret
.bad:
    stc
    ret

; The shell handles its own standard streams before opening worker fds.
test_terminal_descriptor:
    test ax, ax
    jz .input
    cmp ax, 1
    je .output
    cmp ax, 2
    jne test_no
    cmp byte [U(stderr_to_null)], 0
    jne test_no
    mov ax, [U(pipe_index)]
    cmp ax, [U(pipe_count)]
    jb test_yes                 ; Only the final redirect can capture stderr.
    test byte [U(redirect_append)], REDIRECT_STDERR
    jz test_yes
.output:
    cmp word [U(redirect_path)], 0
    jne test_no
    cmp byte [U(substitution_active)], 0
    jne test_no
    mov ax, [U(pipe_index)]
    cmp ax, [U(pipe_count)]
    jb test_no
    jmp test_yes
.input:
    cmp byte [U(pipe_input_active)], 0
    jne test_no
    cmp word [U(input_disk_path)], 0
    jne test_no
    jmp test_yes

disk_input_error:
    say disk_input_message
    mov ax, 1
    ret

disk_input_commands dw U(cmd_cat), U(cmd_cksum), U(cmd_cmp), U(cmd_cut), U(cmd_grep)
                    dw U(cmd_head), U(cmd_md5), U(cmd_more), U(cmd_less)
                    dw U(cmd_ar), U(cmd_command), U(cmd_od)
                    dw U(cmd_read), U(cmd_rev), U(cmd_run), U(cmd_sed), U(cmd_sort), U(cmd_strings)
                    dw U(cmd_tail), U(cmd_tee), U(cmd_tr), U(cmd_uniq), U(cmd_wc)
                    dw U(cmd_test), U(cmd_bracket), 0
disk_input_message db "sh: input needs a stream reader",13,10,0
input_disk_path dw 0
pipe_disk_name db "/.pipe",0
%endif

capture_pipeline:
    push si
    call pipe_line_limit
    mov cx, ax
    pop si
%ifdef CF_COMMAND_OVERLAYS
    mov bx, CAPTURE_SPILL_FLAG
    or bx, dx
    sys SYS_CAPTURE
    call execute_line
    mov dx, ax
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
    ret
%else
    jmp capture_start
%endif

; Keep only the prefix requested by a head consumer that reads stdin.
pipe_line_limit:
    mov si, [U(pipe_stage)]
%ifdef CF_COMMAND_OVERLAYS
.wrapper:
    mov bx, U(pipe_command_wrapper)
    call asm_prefix
    jc .unwrapped
    call skip_spaces
    cmp word [si], 0x2d2d
    jne .wrapper
    cmp byte [si+2], ' '
    jne .wrapper
    add si, 2
    call skip_spaces
    jmp .wrapper
.unwrapped:
%endif
    mov bx, U(head_short)
    call asm_prefix
    jnc .delimiter
    mov bx, U(head_full)
    call asm_prefix
    jc .unlimited
.delimiter:
    cmp byte [si], ' '
    ja .unlimited
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    mov bx, '-c'
    call line_flag
    jnc .line_count
    call line_byte_count
    jc .unlimited
    test dx, dx
    jnz .unlimited
    mov dx, CAPTURE_BYTE_FLAG
    jmp .input
.line_count:
%endif
    call parse_line_count
    jc .unlimited
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
.input:
%endif
    cmp byte [si], 0
    je .done
    mov di, U(pipe_name)
    push ax
    call same
    pop ax
    je .done
.unlimited:
    mov ax, -1
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
%endif
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
line_flag:
    cmp [si], bx
    jne .ordinary
    cmp byte [si+2], ' '
    ja .ordinary
    add si, 2
    call skip_spaces
    stc
    ret
.ordinary:
    clc
    ret

; Parse a complete unsigned decimal count into DX:AX.
line_byte_count:
    call parse_decimal_count
    jc .done
    cmp byte [si], ' '
    ja .bad
    call skip_spaces
    clc
.done:
    ret
.bad:
    stc
    ret

; Parse the digits, leaving SI on the first following byte.
parse_decimal_count:
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    ja .bad
    push bp
    xor bp, bp
    xor ax, ax
    mov bx, 10
.digit:
    mul bx
    push ax
    mov ax, bp
    mov bp, dx
    mul bx
    test dx, dx
    jnz .overflow
    add bp, ax
    jc .overflow
    pop ax
    xor ch, ch
    add ax, cx
    adc bp, 0
    jc .error
    inc si
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    jbe .digit
    mov dx, bp
    pop bp
    clc
    ret
.overflow:
    add sp, 2
.error:
    pop bp
.bad:
    stc
    ret

%endif

parse_operators:
    ; Only a space-delimited token is an operator.
    mov bx, si
    xor cx, cx
.scan:
    mov al, [si]
    test al, al
    jz .finish
    cmp al, ' '
%ifdef CF_COMMAND_OVERLAYS
    ja .token
%else
    jne .token
%endif
    inc si
    mov cx, 1
    jmp .scan
.token:
    test cx, cx
    jz .ordinary
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '2>'
    je .stderr_operator
%endif
    cmp al, '|'
    je .operator
    cmp al, '<'
    je .operator
    cmp al, '>'
    jne .ordinary
.operator:
    call parse_operand
    jc .error
    test dx, dx
    jz .ordinary
    mov di, si
.trim:
    dec di
    cmp di, bx
    jbe .error
    cmp byte [di], ' '
    je .trim
    inc di
    mov byte [di], 0
.dispatch:
%ifdef CF_COMMAND_OVERLAYS
    cmp al, '2'
    je .stderr_suffix
%endif
    cmp al, '<'
    je .input
    cmp al, '|'
    jne .redirect
    mov bx, [U(pipe_count)]
    cmp bx, PIPE_MAX
    jae .error
    shl bx, 1
    mov [U(pipe_stages)+bx], dx
    inc word [U(pipe_count)]
    mov bx, dx
    mov si, dx
%ifdef CF_COMMAND_OVERLAYS
    call pipeline_bang
    jc .error
%endif
    xor cx, cx
    jmp .scan
.input:
    cmp word [U(pipe_count)], 0
    jne .error
    mov [U(input_redirect_path)], dx
    mov si, dx
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc .error
%else
.input_path:
    cmp byte [si], 0
    je .finish
    cmp byte [si], ' '
    je .input_trailing
    inc si
    jmp .input_path
.input_trailing:
    mov byte [si], 0
    inc si
    call skip_spaces
%endif
    mov al, [si]
    test al, al
    jz .finish
    cmp al, '|'
    je .input_next
    cmp al, '>'
    je .input_next
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '2>'
    je .stderr_suffix
%endif
    jmp .error
.input_next:
    call parse_operand
    jc .error
    test dx, dx
    jz .error
    jmp .dispatch
%ifdef CF_COMMAND_OVERLAYS
.stderr_operator:
    mov di, si
    jmp .trim
%endif
.redirect:
    cmp byte [si+1], '>'
    jne .target
    mov byte [U(redirect_append)], REDIRECT_APPEND
.target:
    mov [U(redirect_path)], dx
    mov si, dx
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc .error
    cmp byte [si], 0
    je .finish
    mov di, U(redirect_stderr)
    call same
    jne .check_stderr_suffix
    or byte [U(redirect_append)], REDIRECT_STDERR
    jmp .finish
.check_stderr_suffix:
    cmp word [si], '2>'
    jne .error
.stderr_suffix:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .error
    cmp byte [si], 0
    jne .error
    mov si, dx
    mov di, U(null_path)
    call same
    jne .error
    or byte [U(redirect_append)], REDIRECT_QUIET
    jmp .finish
%else
.path:
    cmp byte [si], 0
    je .finish
    cmp byte [si], ' '
    je .trailing
    inc si
    jmp .path
.trailing:
    mov byte [si], 0
    inc si
    call skip_spaces
    cmp byte [si], 0
    jne .error
%endif
.finish:
    clc
    ret
.error:
    stc
    ret
.ordinary:
    xor cx, cx
%ifdef CF_COMMAND_OVERLAYS
    push si
    xor dx, dx
.quoted_word:
    call shell_arg_byte
    jc .plain_word
    jnz .quoted_word
    add sp, 2
    jmp .scan
.plain_word:
    pop si
.nonblank:
    cmp byte [si], ' '
    jbe .scan
    inc si
    jmp .nonblank

; Decode a pathname in place. Return the path in DX and the remainder in SI.
; On success ZF is set when the remainder is empty.
shell_path_word:
    call shell_path_raw
    jmp shell_word_spaces

; The pathname tools also accept an explicitly empty operand.
shell_string_word:
    xor ah, ah
    call shell_decode_in_place
shell_word_spaces:
    jc .done
    call skip_spaces
    clc
.done:
    ret

; A command with one pathname accepts a literal unquoted remainder.
; Explicit quoting or escaping requires exactly one decoded operand.
shell_path_operand:
    call shell_path_quoted
    jnc .done
    call shell_path_word
    jc .done
    mov si, dx
    je .done
    stc
.done:
    ret

; Consume just the delimiter after the path, preserving any further whitespace.
; On success ZF is set when the path ends at NUL without a delimiter.
shell_path_raw:
    mov ah, 1
shell_decode_in_place:
    push si
    mov di, si
    call shell_decode_word
    pop dx
    jc .empty_path
    test ah, ah
    jz .nonempty_token
    cmp di, dx
    je .empty_path
.nonempty_token:
    cmp si, dx
    je .empty_path
    cmp byte [si], 0
    je .terminate
    lea si, [si+1]
.terminate:
    mov byte [di], 0
    clc
    ret
.empty_path:
    stc
    ret

; Decode a word into ES:DI, stopping before the source delimiter.
shell_decode_word:
    xor dx, dx
.read:
    call shell_arg_byte
    jc .done
    jz .done
    stosb
    jmp .read
.done:
    ret

; Ordinary single-path commands also accept an unquoted path with spaces.
; Set carry when an explicit quote or escape needs the word decoder.
shell_path_quoted:
    push si
.scan:
    lodsb
    test al, al
    jz .done
    cmp al, 39
    je .quoted
    cmp al, '"'
    je .quoted
    cmp al, 92
    jnz .scan
.quoted:
    stc
.done:
    pop si
    ret
%else
    inc si
    jmp .scan
%endif

%ifdef CF_COMMAND_OVERLAYS
; Read a literal byte. DL is the active quote and DH marks escaped bytes.
; ZF marks the ending delimiter, CF marks an unfinished quote or escape.
shell_arg_byte:
    xor dh, dh
.next:
    mov al, [si]
    test al, al
    jz .end
    test dl, dl
    jnz .quoted
    cmp al, ' '
    jbe .end
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
.escape_check:
    cmp al, 92
    jne .literal
    inc si
    inc dh
    mov al, [si]
    test al, al
    jz .bad
.literal:
    inc si
    test al, al
    ret
.open:
    mov dl, al
    inc si
    jmp .next
.quoted:
    cmp al, dl
    je .close
    cmp dl, 39
    je .literal
    jmp .escape_check
.close:
    xor dl, dl
    inc si
    jmp .next
.end:
    xor al, al
    test dl, dl
    jnz .bad
    ret
.bad:
    stc
    ret

%include "command-list.inc"
%endif

; SI points to a candidate operator. DX is zero for an ordinary word,
; otherwise it points to the nonempty operand after the operator.
parse_operand:
    xor dx, dx
    mov di, si
    inc di
    cmp byte [di], '>'
    jne .terminated
    cmp al, '>'
    jne .word
    inc di
.terminated:
    cmp byte [di], 0
    je .error
    cmp byte [di], ' '
%ifdef CF_COMMAND_OVERLAYS
    jbe .operand
    cmp word [U(script_here_length)], 0
    je .word
    cmp al, '|'
    je .word
    cmp byte [di], '<'
    je .word
    cmp byte [di], '>'
    je .word
.operand:
%else
    jne .word
%endif
    push si
    mov si, di
    call skip_spaces
    cmp byte [si], 0
    je .error_pop
    mov dx, si
    pop si
.word:
    clc
    ret
.error_pop:
    pop si
.error:
    stc
    ret

pipeline_syntax:
    say pipeline_usage
    mov ax, 2
%ifdef CF_COMMAND_OVERLAYS
    stc
%endif
    ret
pipeline_overflow:
    say pipeline_full
    mov ax, 1
    ret

pipeline_usage db "sh: up to "
%ifdef CF_COMMAND_OVERLAYS
    db "eight pipeline commands. Put spaces around operators.",13,10,0
%else
    db "four pipeline commands, with < FILE before and > FILE or >> FILE after",13,10,0
%endif
pipeline_full db "sh: pipe or output file full",13,10,0
%ifdef CF_COMMAND_OVERLAYS
redirect_stderr db "2>&1",0
stderr_to_null db 0
%endif
pipe_name db "-",0
head_short db "head",0
head_full db "/usr/bin/head",0
%ifdef CF_COMMAND_OVERLAYS
pipe_command_wrapper db "command ",0
%endif
pipe_length dw 0
pipeline_origin dw 0
pipe_stage dw 0
pipe_count dw 0
pipe_index dw 0
pipe_stages times PIPE_MAX dw 0
input_redirect_path dw 0
redirect_path dw 0
redirect_length dw 0
redirect_append db 0
