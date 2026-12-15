; Each stage runs to completion into a bounded buffer before the next starts.
; Operators are recognized as separate words, so C source can contain > and |.
%ifdef CF_COMMAND_OVERLAYS
    %define PIPE_MAX 7          ; Eight commands, seven connecting pipes.
    %define SUBSTITUTION_RUNNING 1
    %define SUBSTITUTION_INVALID 2
    %define SUBSTITUTION_CAPTURED 3
    %define PIPE_EXPAND_INPUT 1
    %define PIPE_EXPAND_OUTPUT 2
    %define PIPE_EXPAND_ERROR 4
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
    je .command_list
    ; Keep the same branch size in NASM and the native assembler.
    jmp near run_line_pipeline
.command_list:
    jmp run_command_list
run_line_segment:
    call skip_spaces
    call script_group_start
    jc .group
    call probe_substitution
    jnc substitute_words
    call substitute_assignment
    jmp script_check_failure
.group:
    call prepare_group
    ; Syntax failures and first pipeline stages keep their existing path.
    test al, 1
    jnz .run_group
    test dh, dh
    jz .run_group
    push ax
    call load_pipeline_overlay
    pop ax
    jc .redirect_failed
    call overlay_group_output
    call overlay_execute.clear
    test ah, ah
    jz .run_group
    push dx
    push bx
    call .run_group
    pop bx
    mov [U(stdout_descriptor)], bl
    pop word [U(stderr_to_null)]
    mov bl, bh
    xor bh, bh
    test bl, bl
    jnz script_stdin.close_fd
    ret
.run_group:
    test al, al
    jnz .private_group
    jmp run_command_list
.private_group:
    cmp al, 2
    jb run_command_list.missing_command
    ja .piped_group
    call run_pinned_group
    jmp script_check_failure
.piped_group:
    cmp al, 3
    jne .redirect_failed
    call run_line_pipeline
    xor dx, dx
    mov [U(group_source)], dx
    mov [U(group_pipe_redirect)], dl
    ret
.redirect_failed:
    mov ax, 1
    jmp script_check_failure
run_subshell_group:
    push si
    xor di, di
    call subshell_save
    pop si
    test ax, ax
    jz restore_saved_shell.subshell_space
    push ax
    cmp si, U(long_eval_line)
    jne .command_list
    mov cx, [U(capture_script_bytes)]
    call eval_stream_run
    jmp short .restore
.command_list:
    call run_command_list
.restore:
    pop cx
restore_saved_shell:
    push ax
    call subshell_restore
    test ax, ax
    jz .restored
    sys SYS_FAULT
.restored:
    pop ax
    ret
.subshell_space:
    mov ax, 1
    ret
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
    mov cx, di
    sub cx, U(long_eval_line)
    mov si, U(long_eval_line)
    cmp cx, LINE_MAX
    ja .stream
    mov bx, si
.scan:
    mov al, [bx]
    inc bx
    cmp al, 10
    je .stream
    cmp al, 13
    je .stream
    test al, al
    jnz .scan
    mov di, U(eval_buffer)
    call copy_string
    mov si, U(eval_buffer)
    call run_line_from
    jmp short .finish
.stream:
    call eval_stream_run
.finish:
    dec byte [U(eval_depth)]
    jnz .restore
    ret
.restore:
    xchg ax, si
    call overlay_execute_3
    dw U(overlay_eval_restore)

eval_depth db 0
capture_script_bytes dw 0

; Pin the text before the evaluated commands reuse compiler scratch space.
eval_stream_run:
    mov si, U(long_eval_line)
    call script_input_snapshot
.pinned:
    test ax, ax
    js .no_space
    mov bx, ax
    push bx
    call script_child_frame
    pop bx
    test ax, ax
    jnz script_stdin.close_fd
    push bx
    mov si, bx
    call script_select_stdin
    test ax, ax
    js .restore_frame
    mov al, [U(dot_depth)]
    xchg al, [U(eval_source_depth)]
    push ax
    call script_source_stream
    pop dx
    mov [U(eval_source_depth)], dl
    cmp byte [U(eval_return_pending)], 0
    je .close
    mov byte [U(script_stop)], 1
    test dl, dl
    jz .clear_return
    cmp dl, [U(dot_depth)]
    je .close
.clear_return:
    mov byte [U(eval_return_pending)], 0
.close:
    jmp script_stdin.close
.restore_frame:
    mov cx, 1
    call script_dot_finish
    jmp .close
.no_space:
    jmp eval_stream_error

eval_source_depth db 0
eval_return_pending db 0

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
%ifndef CF_COMMAND_OVERLAYS
    jc pipeline_syntax
%else
    test ax, ax
    jz .parsed
    cmp ax, 2
    je pipeline_syntax
    stc
    ret
.parsed:
    xor ax, ax
    xchg ax, [U(script_here_length)]
    test ax, ax
    jz .valid
    cmp word [U(input_redirect_path)], 0
    jne pipeline_syntax
.valid:
    cmp byte [U(redirect_expand)], 0
    je .with_status
    push ax
    sub sp, 3*FILE_NAME
    mov si, sp
    call expand_redirect_paths
    test ax, ax
    jz .expanded_names
    add sp, 3*FILE_NAME
    pop bx
    test bx, bx
    jz .expansion_failed
    call drop_script_input
.expansion_failed:
    stc
    ret
.expanded_names:
    mov bx, sp
    mov ax, [ss:bx+3*FILE_NAME]
    call .with_status
    add sp, 3*FILE_NAME+2
    clc
    ret
.with_status:
    ; The high byte records whether pipefail is disabled. The low byte is
    ; the rightmost failure. Captures return their status in DX.
    mov bx, -1
    test byte [U(script_options)], SCRIPT_PIPEFAIL
    jz .save_status
    inc bx
.save_status:
    push bx
    call .perform
    pop bx
    test bx, bx
    jle .status_ready
    cmp byte [U(substitution_active)], SUBSTITUTION_CAPTURED
    je .capture_status
    test ax, ax
    jnz .status_ready
    xchg ax, bx
    clc
    ret
.capture_status:
    test dx, dx
    jnz .status_ready
    mov dx, bx
.status_ready:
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
%ifdef CF_COMMAND_OVERLAYS
    jnz .named_or_descriptor
    mov si, [U(pipe_group_stdin)]
    mov [U(input_redirect_path)], si
    test si, si
.named_or_descriptor:
%endif
    jz .ready
%ifdef CF_COMMAND_OVERLAYS
    ; Descriptors use their small number in place of a pathname pointer.
    cmp si, VFS_SHELL_FD_LAST
    ja .named_input
    mov word [U(input_disk_path)], U(descriptor_input_name)
    jmp .ready
.named_input:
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
    jnc .large_input
    ; A native program can open a device as standard input even when
    ; it has no ordinary file stream for a shell builtin.
    mov si, U(path_buf)
    call lookup_system
    jc .input_error
    system_kind di
    cmp dx, FS_DEVICE
    jne .input_error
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
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(pipe_count)], 1
    jne .stage
    call try_native_pipeline
    cmp ax, -1
    jne .streamed
    mov si, [U(pipeline_origin)]
%endif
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
    test dl, dl
    jz .capture_length
    mov bx, sp
    mov [ss:bx+2], dl
.capture_length:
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
    and al, REDIRECT_FD_MASK
    jnz .stdout_duplicate
    cmp byte [U(stdout_descriptor)], 0
    je .stderr_scope
    cmp word [U(redirect_path)], 0
    jne .stdout_duplicate
    cmp byte [U(substitution_active)], 0
    je .stderr_scope
.stdout_duplicate:
    xchg al, [U(stdout_descriptor)]
    push ax
    call .stderr_scope
    pop bx
    mov [U(stdout_descriptor)], bl
    jmp short .refresh
.stderr_scope:
    test byte [U(redirect_append)], REDIRECT_STDERR | REDIRECT_ERROR_FD
    jz .last_command
    push si
    call open_stderr_redirect
    pop si
    jc .stderr_unavailable
    test ax, ax
    js .stderr_failed
    xchg ax, [U(stderr_to_null)]
    push ax
    push dx
    call .last_command
    pop bx
    pop word [U(stderr_to_null)]
    test bx, bx
    jz .refresh
    call script_stdin.close_fd
.refresh:
    jmp wait_refresh
.stderr_failed:
    neg ax
.stderr_unavailable:
    ret
.last_command:
    cmp byte [U(substitution_active)], 0
    jne capture_substitution
%endif
    cmp word [U(redirect_path)], 0
    jne .redirect
%ifdef CF_COMMAND_OVERLAYS
    jmp run_final_command
%else
    jmp execute_line
%endif
.redirect:
%ifdef CF_COMMAND_OVERLAYS
    jmp run_redirected_final
.streamed:
    ret
%else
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
    sys SYS_CAPTURE
    call execute_line
    push ax
    mov bx, 1
    sys SYS_CAPTURE
    pop ax
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
%include "native-pipeline.inc"

run_final_command:
    mov ax, [U(pipe_final_body)]
    test ax, ax
    jz execute_line
    xchg si, ax
    mov bx, [U(pipe_final_close)]
    mov byte [bx], 0
    jmp run_final_group

; Keep the output descriptor live while an inner pipeline uses capture.
run_redirected_final:
    push si
    ; The resident open path also works during recovery from overlay errors.
    test byte [U(script_options)], SCRIPT_NOCLOBBER
    jnz .guarded
    mov si, [U(redirect_path)]
    call resolve_path
    jc .bad_path
    mov dx, si
    mov bx, VFS_FD_INTERNAL
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
    test byte [U(redirect_append)], REDIRECT_APPEND
    jz .open
    mov cx, O_WRONLY | O_CREAT | O_APPEND
.open:
    sys SYS_FD_OPEN
    test ax, ax
    jns .opened
.bad_path:
    pop si
    jmp write_error
.guarded:
    call open_stdout_redirect
    pop si
    jc .open_failed
    test ax, ax
    jns .bind
    neg ax
.open_failed:
    ret
.opened:
    pop si
.bind:
    push ax
    push word [U(stderr_to_null)]
    test byte [U(redirect_append)], REDIRECT_STDERR
    jz .stdout
    mov byte [U(stderr_to_null)], 0
    mov [U(stderr_descriptor)], al
.stdout:
    shl al, REDIRECT_FD_SHIFT
    xchg al, [U(stdout_descriptor)]
    xor ah, ah
    xchg ah, [U(redirect_write_failed)]
    push ax
    call run_final_command
    pop dx
    mov [U(stdout_descriptor)], dl
    xchg dh, [U(redirect_write_failed)]
    pop word [U(stderr_to_null)]
    pop bx
    shr dx, 8
    push dx
    push ax
    sys SYS_FD_CLOSE
    pop dx
    pop bx
    or ax, bx
    xchg ax, dx
    jnz write_error
    ; The descriptor writes live RAM files while the shell reads snapshots.
    call wait_refresh
    jmp commit_tmp

; The return address points to the command body. A final pipeline stage
; can keep an input descriptor open across the commands of a script.
script_input_if_redirected:
    pop di
    mov ax, [U(input_redirect_path)]
    or ax, [U(pipe_stage)]
    jz .ordinary
    mov ax, [U(pipe_index)]
    cmp ax, [U(pipe_count)]
    je run_with_script_input
.ordinary:
    jmp di

run_final_group:
    mov di, U(run_pinned_group)
run_with_script_input:
    push di
    push si
    push cx
    call script_pin_input
    pop cx
    pop si
    pop di
    test ax, ax
    js file_error
    xchg ax, [U(pipe_group_stdin)]
    push ax
    push dx
    call di
    pop cx
    pop bx
    xchg bx, [U(pipe_group_stdin)]
    jcxz .done
    jmp script_stdin.close_fd
.done:
    ret

run_pinned_group:
    cmp word [U(case_pipe_fd)], 0
    je .ordinary
    cmp si, [U(case_pipe_body)]
    jne .ordinary
    jmp run_case_pipe
.ordinary:
    jmp run_subshell_group

%endif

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
    mov [U(pipe_final_body)], ax
%endif
    mov [U(redirect_path)], ax
%ifdef CF_COMMAND_OVERLAYS
    mov [U(redirect_append)], ax   ; Clear both redirection flag bytes.
    mov [U(redirect_error_fd)], al
%else
    mov [U(redirect_append)], al
%endif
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
    push bx
    mov dx, [bx+2]
    call load_pipeline_overlay
    jc .restore
    call overlay_disk_input
    call overlay_execute.clear
    neg ax
.restore:
    pop bx
    pop si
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

; Read a complete signed 16-bit integer for shell arithmetic and descriptors.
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

input_disk_path dw 0
pipe_disk_name db "/.pipe",0
; The two internal streams are distinguished by pointer identity.
descriptor_input_name equ pipe_disk_name+1
%endif

capture_pipeline:
    push si
    call pipe_line_limit
    mov cx, ax
    pop si
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
    xchg al, [U(stdout_descriptor)]
    push ax
    push word [U(stderr_to_null)]
    mov bx, CAPTURE_SPILL_FLAG
    or bx, dx
    xor ax, ax
    mov al, [U(group_pipe_redirect)]
    test al, al
    jz .begin
    and al, GROUP_QUIET
    jnz .redirect
    or bx, CAPTURE_STDERR_FLAG
.redirect:
    mov [U(stderr_to_null)], ax
.begin:
    sys SYS_CAPTURE
    xor ax, ax
    xchg ax, [U(group_source)]
    test ax, ax
    jz .plain
    mov byte [si], 0
    mov si, ax
    inc byte [U(group_capture_active)]
    call run_subshell_group
    dec byte [U(group_capture_active)]
    jmp .captured
.plain:
    call execute_line
.captured:
    mov byte [U(group_pipe_redirect)], 0
    mov dx, ax
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
    pop bx
    mov [U(stderr_to_null)], bx
    pop bx
    mov [U(stdout_descriptor)], bl
    ret
%else
    jmp capture_start
%endif

%ifdef CF_COMMAND_OVERLAYS
pipe_line_limit:
    mov si, [U(pipe_stage)]
    cmp word [si], 'he'
    je .load
    cmp word [si], 'co'
    je .load
    cmp byte [si], '/'
    jne .unlimited
.load:
    call load_pipeline_overlay
    jc .unlimited
    call overlay_pipe_limit
    jmp overlay_execute.clear
.unlimited:
    mov ax, -1
    xor dx, dx
    ret

load_pipeline_overlay:
    mov bx, CF_PIPELINE_OVERLAY
    sys SYS_SHELL_OVERLAY
    test ax, ax
    js .unavailable
    mov byte [U(overlay_current)], CF_PIPELINE_OVERLAY+1
    ret
.unavailable:
    stc
    ret
%else
; Keep only the prefix requested by a head consumer that reads stdin.
pipe_line_limit:
    mov si, [U(pipe_stage)]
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
    call parse_line_count
    jc .unlimited
    cmp byte [si], 0
    je .done
    mov di, U(pipe_name)
    push ax
    call same
    pop ax
    je .done
.unlimited:
    mov ax, -1
.done:
    ret
%endif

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

%ifdef CF_COMMAND_OVERLAYS
; Ordinary commands do not need to load the pipeline parser.
parse_operators:
    push si
.scan:
    lodsb
    test al, al
    jz .ordinary
    cmp al, '|'
    je .parse
    cmp al, '<'
    je .parse
    cmp al, '>'
    jne .scan
.parse:
    pop si
    jmp parse_overlay_operators
.ordinary:
    pop si
    jmp ok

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
    jnc shell_single_path.done

shell_single_path:
    call shell_path_word
    jc .done
    mov si, dx
    je .done
    stc
.done:
    ret

; Keep spaces inside a bare compiler source path. Ignore trailing
; delimiters from empty shell expansions. Explicit quoting is exact.
shell_source_path:
    push si
    call shell_path_scan
    mov di, si
    pop si
    jc shell_single_path
.trim:
    dec di
    cmp di, si
    jbe .end
    cmp byte [di-1], ' '
    jbe .trim
.end:
    mov byte [di], 0
    clc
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
    jbe .done
    stosb
    jmp .read
.done:
    ret

; Ordinary single-path commands also accept an unquoted path with spaces.
; Set carry when an explicit quote or escape needs the word decoder.
shell_path_quoted:
    push si
    call shell_path_scan
    pop si
    ret

shell_path_scan:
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
    ret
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
    test dl, dl
    jz .escape
    ; Other bytes keep their backslash inside double quotes.
    mov al, [si+1]
    cmp al, '"'
    je .escape
    cmp al, '$'
    je .escape
    cmp al, 96
    je .escape
    cmp al, 92
    je .escape
    mov al, 92
    jmp short .literal
.escape:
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

%ifndef CF_COMMAND_OVERLAYS
%include "pipeline-parse.inc"
%endif

pipeline_syntax:
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    je .ordinary
    call group_capture_error
    stc
    ret
.ordinary:
    call pipeline_syntax_message
    mov ax, 2
    stc
%else
    say pipeline_usage
    mov ax, 2
%endif
    ret
%ifndef CF_COMMAND_OVERLAYS
pipeline_overflow:
    say pipeline_full
    mov ax, 1
    ret

pipeline_usage db "sh: up to four pipeline commands, with < FILE before and > FILE or >> FILE after",13,10,0
pipeline_full db "sh: pipe or output file full",13,10,0
%endif
%ifdef CF_COMMAND_OVERLAYS
redirect_stderr db "2>&1",0
stderr_to_null db 0
stderr_descriptor db 0
stdout_descriptor db 0
redirect_write_failed db 0
%endif
pipe_name db "-",0
%ifndef CF_COMMAND_OVERLAYS
head_short db "head",0
head_full db "/usr/bin/head",0
%endif
pipe_length dw 0
pipeline_origin dw 0
pipe_stage dw 0
pipe_count dw 0
pipe_index dw 0
pipe_stages times PIPE_MAX dw 0
input_redirect_path dw 0
redirect_path dw 0
%ifdef CF_COMMAND_OVERLAYS
redirect_error_path dw 0
%else
redirect_length dw 0
%endif
redirect_append db 0
%ifdef CF_COMMAND_OVERLAYS
redirect_expand db 0
redirect_error_fd db 0
pipe_final_body dw 0
pipe_final_close dw 0
PIPE_STATE_BYTES equ $-pipe_length
group_source dw 0
group_pipe_redirect db 0
group_capture_active db 0
pipe_group_stdin dw 0
%endif
