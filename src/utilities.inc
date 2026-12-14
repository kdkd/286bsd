cmd_shell:
%ifdef CF_COMMAND_OVERLAYS
    call script_input_if_redirected
    jmp script_nested_start
%else
    cmp byte [U(script_active)], 0
    jne .recursive
%endif
.shell_operands:
%ifdef CF_COMMAND_OVERLAYS
    call script_parse_operand
    test ax, ax
    jz .file
    jns .return
    cmp ax, -1
    je .usage
    cmp ax, -3
    je script_stdin
    mov di, si
    mov cx, -1
    xor al, al
    repne scasb
    dec di
    sub di, si
    xchg di, cx
.ram_input:
    mov [U(src_handle)], si
    mov [U(src_offset)], cx
    mov word [U(stream_read)], U(script_ram_chunk)
    jmp .stream_start
%else
    cmp byte [si], 0
    je .usage
    call .init
    cmp word [si], 0x632d
    jne .file
    cmp byte [si+2], ' '
    jne .usage
    add si, 3
    mov byte [U(script_active)], 1
    mov byte [U(script_stop)], 0
    call script_command
    jmp .return
.init:
    xor ax, ax
%ifdef SHELL_FULL
    mov word [U(script_if)], 1
%endif
    mov [U(last_status)], ax
    mov [U(script_parse)], al
    mov ax, [U(pipe_stage)]
    or ax, [U(redirect_path)]
    jne .initialized
    inc byte [U(script_parse)]
.initialized:
    ret
%endif
.file:
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc .usage
    mov cx, si
    mov si, dx
    jmp .file_args
.exec_file:
    call script_input_if_redirected
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    jmp script_nested_exec
.exec_args:
    call script_store_exec_args
    jmp .arguments_ready
.file_args:
    call script_store_args
.arguments_ready:
    test ax, ax
    jnz .return
%endif
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    call resolve_path
    jc .bad_path
    call stream_open
    jnc .stream_start
    mov si, U(path_buf)
    call open_resolved
    jc .bad_path
    jmp .ram_input
.bad_path:
    jmp .file_error
.stream_start:
    mov byte [U(script_active)], 1
.stream:
    call script_save_stream
    mov word [U(script_chunk_skip)], 0
%else
    push si
    call resolve_path
    jc .buffered
    call spool_stat
    jc .buffered
    pop si
    test ax, ax
    jz file_error
    mov [U(script_record)], ax
    mov [U(script_cookie)], dx
    mov word [U(script_offset)], 0
%endif
    xor ax, ax
%ifdef CF_COMMAND_OVERLAYS
    mov di, U(script_next)
    stosw
    stosw
    stosw
    stosw
    stosw
    mov [U(script_loop_parent)], ax
    mov [U(script_loop_fd)], ax
    mov [U(script_loop_next)], ax
%else
    mov [U(script_next)], ax
    mov [U(script_end)], ax
%endif
%ifndef CF_COMMAND_OVERLAYS
    mov byte [U(script_active)], 1
%endif
    mov [U(script_stop)], al
.spool_step:
    push ax
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(script_loop_next)], 0
    je .spool_line
    sys SYS_TTY_BREAK
    cmp al, 3
    je .spool_interrupt
.spool_line:
    mov si, [U(script_inline_next)]
    test si, si
    jz .spool_physical
    push si
.inline_end:
    lodsb
    test al, al
    jnz .inline_end
    cmp [si], al
    jne .inline_continue
    xor si, si
.inline_continue:
    mov [U(script_inline_next)], si
    pop si
    jmp .spool_selected
.spool_physical:
%endif
    call disk_script_line
    jc .spool_error
    test ax, ax
    jz .done
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [U(script_input_lineno)]
    mov [U(script_command_lineno)], dx
%endif
.spool_selected:
    call skip_spaces
    je .spool_skip
    cmp byte [si], '#'
    je .spool_skip
    pop ax
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
    xchg dx, [U(case_pipe_fd)]
    push dx
    push word [U(case_pipe_body)]
    call script_probe_function
    test ax, ax
    js .spool_here
    jmp .spool_close_case
.spool_here:
    call script_here_document
    cmp ax, 5
    je .spool_capture
    test ax, ax
    jnz .spool_close_case
    call script_command
    jmp short .spool_close_case
.spool_capture:
    call substitute_group
    jc .spool_capture_result
    call substitute_assignment.captured
.spool_capture_result:
    mov bx, [U(script_depth)]
    test bx, bx
    jz .spool_capture_status
    mov [U(script_results)+bx-2], ax
.spool_capture_status:
    mov [U(last_status)], ax
    call script_check_failure
.spool_close_case:
    push ax
    mov bx, [U(case_pipe_fd)]
    and bh, 0x7f
    test bx, bx
    jz .spool_restore_case
    sys SYS_FD_CLOSE
.spool_restore_case:
    pop ax
    pop word [U(case_pipe_body)]
    pop word [U(case_pipe_fd)]
%else
    call script_command
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(script_here_length)], 0
    je .continue
    call drop_script_input
.continue:
%endif
    cmp byte [U(script_stop)], 0
    je .spool_step
    jmp .return
.spool_skip:
    pop ax
    jmp .spool_step
.spool_error:
    pop ax
%ifdef CF_COMMAND_OVERLAYS
    call script_read_error
%else
    say spool_script_error
%endif
    mov ax, 1
    mov byte [U(script_stop)], 1
    jmp .return
%ifdef CF_COMMAND_OVERLAYS
.spool_interrupt:
    pop ax
    say edit_interrupt
    call print_newline
    mov ax, 130
    mov byte [U(script_stop)], 1
    jmp .return
%endif
%ifndef CF_COMMAND_OVERLAYS
.buffered:
    pop si
%endif
%endif
%ifndef CF_COMMAND_OVERLAYS
    mov di, U(script_body)
    mov cx, FILE_CAPACITY
    call read_small_file
    jc file_error
    mov byte [di], 0
    mov byte [U(script_active)], 1
    mov byte [U(script_stop)], 0
    mov si, U(script_body)
    xor ax, ax
.next:
    push ax
    call skip_spaces
    cmp byte [si], 0
    je .done
    mov di, si
.end_line:
    mov al, [di]
    test al, al
    jz .execute
    cmp al, 10
    je .cut
    cmp al, 13
    je .cut
    inc di
    jmp .end_line
.cut:
    mov byte [di], 0
    inc di
.execute:
    push di
    cmp byte [si], '#'
    je .comment
    call script_command
    jmp .advance
.comment:
    mov bp, sp
    mov ax, [bp+2]
.advance:
    pop si
    add sp, 2
    cmp byte [U(script_stop)], 0
    je .next
    jmp .return
%endif
.done:
    pop ax
.return:
%ifdef CF_COMMAND_OVERLAYS
    call script_close_loop
    cmp word [U(script_depth)], 0
    je .trap
    cmp byte [U(script_stop)], 0
    jne .trap
    call script_conditional_error
.trap:
    cmp byte [U(script_active)], 1
    jne .cleanup
    cmp byte [U(script_exit_trap)], 1
    jne .cleanup
    call run_exit_trap
.cleanup:
    xor dl, dl
    xchg dl, [U(script_active)]
    cmp dl, 2
    jae .status
    mov word [U(script_arg_bytes)], 0
    mov byte [U(script_options)], 0
.status:
%else
    mov byte [U(script_active)], 0
%ifdef SHELL_FULL
    cmp word [U(script_if)], 1
    je .status
    cmp byte [U(script_stop)], 0
    je script_conditional_error
.status:
%endif
%endif
    ret
%ifndef CF_COMMAND_OVERLAYS
.recursive:
    say script_recursive
    mov ax, 1
    ret
%endif
.usage:
%ifdef CF_COMMAND_OVERLAYS
    jmp script_print_usage
%else
    say shell_usage
    mov ax, 1
    ret
%endif
%ifdef CF_COMMAND_OVERLAYS
.file_error:
    mov word [U(script_arg_bytes)], 0
    jmp file_error
cmd_shell_exec equ cmd_shell.exec_file

; The high bit marks a brace group that runs in the current shell.
; The prepared group owns its script descriptor until the line ends.
case_pipe_fd dw 0
case_pipe_body dw 0

run_case_pipe:
    mov ax, [U(case_pipe_fd)]
    test ax, ax
    js .brace
    call script_child_frame
    test ax, ax
    jnz .done
    xor di, di
    call subshell_save
    test ax, ax
    jz .space
    push ax
    call script_case_stdin
    call script_stdin.run
    pop cx
    call restore_saved_shell
    jmp script_dot_start.finish
.space:
    inc ax
    jmp script_dot_start.finish
.done:
    ret
.brace:
    xor ax, ax
    xchg ax, [U(case_pipe_fd)]
    and ah, 0x7f
    jmp eval_stream_run.pinned

; Keep the script source open while its commands use their own input.
script_stdin:
    call script_open_stdin
    test ax, ax
    js cmd_shell.file_error
    jnz .opened
    xchg ax, dx
    ret
.opened:
    mov bx, ax
    test dx, dx
    jz .execute
    push bx
    call .execute
.close:
    pop bx
.close_fd:
    push ax
    sys SYS_FD_CLOSE
    pop ax
    ret
.execute:
    mov si, bx
    call script_select_stdin
.run:
    test ax, ax
    js cmd_shell.file_error
    jmp cmd_shell.stream_start

; Return from each overlay before running commands that can load another.
mount_run_script:
    push bx
    call cmd_shell
    jmp script_stdin.close

script_nested_exec:
    mov di, U(cmd_shell.exec_args)
    jmp script_nested_invoke
script_nested_start:
    mov di, U(cmd_shell.shell_operands)
script_nested_invoke:
    ; Only an active interpreter needs its source and parser saved.
    cmp byte [U(script_active)], 0
    je .save_shell
    push di
    push cx
    call script_child_frame
    pop cx
    pop di
    test ax, ax
    jnz .done
.save_shell:
    push di
    push cx
    push si
    mov di, 1
    call subshell_save
    pop si
    pop cx
    pop di
    test ax, ax
    jz .full
    mov word [U(script_loop_parent)], 0
    mov word [U(script_loop_fd)], 0
    push ax
    call di
    pop cx
    call restore_saved_shell
    jmp script_dot_start.finish
.full:
    inc ax
    jmp script_dot_start.finish
.done:
    ret

function_enter:
    push bx
    call .with_input
    xchg ax, cx
    call script_dot_finish
    jmp script_stdin.close
.with_input:
    call script_input_if_redirected
    jmp script_source_body

script_source_stream:
    call script_source_body
script_dot_start:
.finish:
    xchg ax, cx
    jmp script_dot_finish

script_source_body:
    ; Bit 1 marks a sourced stream and bit 0 identifies the enclosing sh.
    mov bl, [U(script_active)]
    and bl, 1
    or bl, 2
    mov [U(script_active)], bl
    xor ax, ax
    mov [U(script_depth)], ax
    mov [U(script_cr)], al
    mov [U(script_loop_next)], ax
    mov byte [U(script_parse)], 1
    jmp cmd_shell.stream

dot_depth db 0
; The subshell frame saves these two flags together.
dot_exit db 0
functions_defined db 0

script_ram_chunk:
    mov si, [U(src_handle)]
    xor cx, cx
    xchg cx, [U(src_offset)]
    clc
    ret

; Pin CX bytes from SI as a private, seekable script input descriptor.
script_input_snapshot:
    mov di, si
    mov si, cx
    mov bx, VFS_FD_INTERNAL
    mov dx, EXEC_INPUT_PIPE
    xor cx, cx
    sys SYS_FD_OPEN
    ret

SCRIPT_LOOP_FRAME_BYTES equ script_chunk_origin_skip-script_loop_parent

; Save an enclosing loop before the new header can queue an inline body.
script_push_loop:
    pusha
    cmp word [U(script_loop_next)], 0
    je .start
    mov dx, U(script_loop_parent)
    mov cx, SCRIPT_LOOP_FRAME_BYTES
    mov bx, SCRIPT_FRAME_SAVE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    js .failed
    mov word [U(script_loop_parent)], 1
    mov word [U(script_loop_fd)], 0
.start:
    xor ax, ax
    mov [U(script_loop_inline)], ax
    inc ax
    mov [U(script_loop_next)], ax
    popa
    clc
    ret
.failed:
    popa
    stc
    ret

script_close_loop:
    call script_pop_loop
    cmp word [U(script_loop_next)], 0
    jne script_close_loop
    ret

script_pop_loop:
    pusha
    xor bx, bx
    mov [U(script_loop_next)], bx
    xchg bx, [U(script_loop_fd)]
    test bx, bx
    jz .parent
    sys SYS_FD_CLOSE
.parent:
    cmp word [U(script_loop_parent)], 0
    je .done
    mov dx, U(script_loop_parent)
    mov cx, SCRIPT_LOOP_FRAME_BYTES
    mov bx, SCRIPT_FRAME_RESTORE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    js .corrupt
.done:
    popa
    ret
.corrupt:
    sys SYS_FAULT

; DI is the destination for the next word in a snapshotted list.
script_read_loop_word:
    mov dx, [U(script_loop_next)]
    sub dx, U(script_loop_words)
    xor cx, cx
    sys SYS_LSEEK
    test ax, ax
    js .error
    mov cx, [U(script_loop_end)]
    sub cx, [U(script_loop_next)]
    mov dx, di
    sys SYS_FD_READ
    cmp ax, cx
    jne .error
    xor al, al
    repne scasb
    jne .error
    sub di, dx
    add [U(script_loop_next)], di
    clc
    ret
.error:
    stc
    ret
%endif

%ifdef CF_ROOT
; Keep the saved file position and input chunk across the commands the
; script runs. Commands may use the shell's ordinary disk stream buffers.
%ifdef CF_COMMAND_OVERLAYS
    %define SCRIPT_CHUNK_BYTES (FILE_CAPACITY+1-SCRIPT_PATTERN_BYTES)
    script_chunk equ script_body+SCRIPT_PATTERN_BYTES
%else
    %define SCRIPT_CHUNK_BYTES (FILE_CAPACITY-LINE_MAX)
    script_chunk equ script_body+LINE_MAX+1
%endif
%ifdef CF_COMMAND_OVERLAYS
; A logical script position includes this offset, so loops can rewind.
script_stdin_chunk:
    mov bx, [U(src_handle)]
    mov dx, U(fat_block_index)
    xor cx, cx
    sys SYS_LSEEK32
    test ax, ax
    js source_chunk.error
    mov dx, U(root_buffer_a)
    mov cx, SCRIPT_CHUNK_BYTES
    sys SYS_FD_READ
    test ax, ax
    js source_chunk.error
    add [U(fat_block_index)], ax
    adc word [U(fat_block_index)+2], 0
    jmp source_chunk.result

%endif
disk_script_line:
%ifdef CF_COMMAND_OVERLAYS
    mov di, U(script_line_stream)
    call script_record_position
%endif
    mov di, U(script_body)
%ifdef CF_COMMAND_OVERLAYS
    mov cx, U(script_body)+LINE_MAX
%endif
disk_script_append:
.next_byte:
    mov si, [U(script_next)]
    cmp si, [U(script_end)]
    jb .read_byte
    push di
%ifdef CF_COMMAND_OVERLAYS
    push cx
    call script_load_chunk
    pop cx
    pop di
    jc .error
    cmp si, [U(script_end)]
    je .eof
%else
    mov bx, [U(script_record)]
    mov di, [U(script_cookie)]
    mov si, [U(script_offset)]
    mov dx, U(script_chunk)
    mov cx, SCRIPT_CHUNK_BYTES
    sys SYS_SPOOL_READ
    pop di
    test ax, ax
    js .error
    jz .eof
    add [U(script_offset)], ax
    mov si, U(script_chunk)
    add ax, si
    mov [U(script_end)], ax
%endif
.read_byte:
    lodsb
    mov [U(script_next)], si
%ifdef CF_COMMAND_OVERLAYS
    xor bl, bl
    xchg bl, [U(script_cr)]
    test bl, bl
    jz .terminator
    cmp al, 10
    je .next_byte
.terminator:
    cmp al, 13
    jne .lf
    mov byte [U(script_cr)], 1
    jmp .line
.lf:
%endif
    cmp al, 10
    je .line
    cmp al, 13
    je .line
    test al, al
    jz .error
%ifdef CF_COMMAND_OVERLAYS
    cmp di, cx
%else
    cmp di, U(script_body)+LINE_MAX
%endif
    jae .error
    stosb
    jmp .next_byte
.eof:
    cmp di, U(script_body)
    jne .line
    xor ax, ax
    ret
.line:
%ifdef CF_COMMAND_OVERLAYS
    inc word [U(script_input_lineno)]
    jnz .numbered
    dec word [U(script_input_lineno)]
.numbered:
%endif
    mov byte [di], 0
    mov si, U(script_body)
    mov ax, 1
    clc
    ret
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Record the stream, block skip, chunk index and CR state at the next byte.
script_record_position:
    mov dx, [U(script_next)]
    cmp dx, [U(script_end)]
    jb .loaded
    mov si, U(script_stream)
    mov ax, [U(script_chunk_skip)]
    xor dx, dx
    jmp .save
.loaded:
    sub dx, U(script_chunk)
    mov si, U(script_chunk_stream)
    mov ax, [U(script_chunk_origin_skip)]
.save:
    mov cx, STREAM_STATE_WORDS
    rep movsw
    stosw
    xchg ax, dx
    stosw
    mov al, [U(script_cr)]
    stosb
    mov ax, [U(script_input_lineno)]
    stosw
    ret

script_load_chunk:
    mov ax, [U(script_chunk_skip)]
    mov [U(script_chunk_origin_skip)], ax
    mov si, U(script_stream)
    mov di, U(script_chunk_stream)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    mov si, U(script_stream)
    mov di, U(stream_state)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    call [U(stream_read)]
    jc .failed
    mov ax, [U(script_chunk_skip)]
    sub cx, ax
    jc .failed
    add si, ax
    cmp cx, SCRIPT_CHUNK_BYTES
    jbe .advance
    ; A FAT or spool block can outlast the script's scratch buffer.
    add word [U(script_chunk_skip)], SCRIPT_CHUNK_BYTES
    mov cx, SCRIPT_CHUNK_BYTES
    jmp .store
.advance:
    mov word [U(script_chunk_skip)], 0
    push si
    push cx
    call script_save_stream
    pop cx
    pop si
.store:
    mov di, U(script_chunk)
    rep movsb
    mov [U(script_end)], di
    mov si, U(script_chunk)
    clc
.failed:
    ret

script_save_stream:
    mov si, U(stream_state)
    mov di, U(script_stream)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    ret
%endif
%endif

%ifdef CF_COMMAND_OVERLAYS
%include "script-command.inc"
%include "script-heredoc.inc"
%elifdef SHELL_FULL
; Each three-bit frame records whether this arm is skipped, whether
; else has been seen, and whether an outer frame is skipping the block.
script_command:
    cmp word [si], 'if'
    jne .then
    cmp byte [si+2], ' '
    je .open
.then:
    cmp word [si], 'th'
    jne .else
    cmp word [si+2], 'en'
    jne .ordinary
    cmp byte [si+4], 0
    jne .ordinary
    cmp word [U(script_if)], 1
    je script_conditional_error
    jmp .status
.else:
    cmp word [si], 'el'
    jne .fi
    cmp word [si+2], 'se'
    jne .ordinary
    cmp byte [si+4], 0
    jne .ordinary
    mov ax, [U(script_if)]
    cmp ax, 1
    je script_conditional_error
    test al, 2
    jnz script_conditional_error
    or al, 2
    test al, 4
    jnz .save
    xor al, 1
.save:
    mov [U(script_if)], ax
    jmp .status
.fi:
    cmp word [si], 'fi'
    jne .ordinary
    cmp byte [si+2], 0
    jne .ordinary
    cmp word [U(script_if)], 1
    je script_conditional_error
    mov ax, [U(script_if)]
    and al, 7
    cmp al, 1
    jne .close
    mov word [U(last_status)], 0
.close:
    shr word [U(script_if)], 3
.status:
    mov ax, [U(last_status)]
    ret
.ordinary:
    cmp word [U(script_if)], 1
    je script_invoke
    test byte [U(script_if)], 1
    jnz .status
    jmp script_invoke
.open:
    cmp word [U(script_if)], 0x1000
    jae script_conditional_error
    add si, 3
    call skip_spaces
    cmp byte [si], 0
    je script_conditional_error
    mov ax, [U(script_if)]
    test al, 1
    jz .condition
    cmp ax, 1
    je .condition
    shl ax, 3
    or al, 5
    jmp .save
.condition:
    call script_invoke
    mov dx, [U(script_if)]
    shl dx, 3
    test ax, ax
    jz .push
    inc dx
.push:
    mov [U(script_if)], dx
    xor ax, ax
    ret

script_conditional_error:
    mov byte [U(script_stop)], 1
    say script_conditional_msg
    mov ax, 2
    ret
%else
script_command:
%endif

%ifdef CF_COMMAND_OVERLAYS
script_probe_function:
    push si
.probe_function:
    lodsb
    test al, al
    jz .not_function
    cmp al, '('
    jne .probe_function
    cmp byte [si], ')'
    jne .not_function
    pop si
    push si
    call function_collect
    pop si
    test ax, ax
    js .done
    mov [U(last_status)], ax
    ret
.not_function:
    pop si
    mov ax, -1
.done:
    ret
%endif

script_invoke:
    cmp byte [U(script_parse)], 0
    je .ordinary
    call run_line_from
    jmp .status
.ordinary:
%ifdef CF_COMMAND_OVERLAYS
    call run_command_list.direct
%else
    call execute_line
%endif
.status:
    mov [U(last_status)], ax
    ret

%ifdef CF_COMMAND_OVERLAYS
; Called only for a command that ran outside a conditional list test.
script_check_failure:
    test ax, ax
    jz .done
    cmp byte [U(script_active)], 0
    je .done
    test byte [U(script_options)], SCRIPT_ERREXIT
    jz .done
    cmp byte [U(script_test_context)], 0
    jne .done
    mov byte [U(script_stop)], 1
.done:
    ret

script_options db 0
script_test_context db 0
script_group_scope db 0
script_exit_trap db 0          ; 1 is installed, 2 is running

run_exit_trap:
    mov byte [U(script_exit_trap)], 0
    push ax
    call script_take_trap
    test ax, ax
    jnz .missing
    pop ax
    mov [U(last_status)], ax
    push ax
    mov byte [U(script_exit_trap)], 2
    mov byte [U(script_stop)], 0
    call run_line_from
    mov byte [U(script_exit_trap)], 0
    pop dx
    cmp byte [U(script_stop)], 0
    jne .done
    mov ax, dx
.done:
    ret
.missing:
    pop ax
    ret
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "env.inc"
%include "log-user.inc"
%include "manual.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "line-tools.inc"
%endif

parse_line_count:
    mov ax, 10
    cmp word [si], 0x6e2d
%ifdef CF_COMMAND_OVERLAYS
    jne .short_option
%else
    jne .done
%endif
    cmp byte [si+2], ' '
    jne .done
    add si, 2
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    jmp .number
.short_option:
    cmp byte [si], '-'
    jne .done
    mov cl, [si+1]
    sub cl, '0'
    cmp cl, 9
    ja .done
    inc si
%endif
.number:
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    ja .error
    xor ax, ax
    mov bx, 10
.digit:
    mul bx
    test dx, dx
    jnz .error
    xor ch, ch
    add ax, cx
    jc .error
    inc si
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    jbe .digit
    cmp byte [si], 0
    je .done
    cmp byte [si], ' '
    jne .error
    call skip_spaces
.done:
    clc
    ret
.error:
    stc
    ret

%define GREP_NUMBER 1
%define GREP_INVERT 2
%define GREP_INSENSITIVE 4
%define GREP_COUNT 8
%define GREP_QUIET 16
%define GREP_NAME 64
%define GREP_MANUAL 128

%ifndef CF_COMMAND_OVERLAYS
%include "grep.inc"
%endif

contains_text:
    jcxz .missing
.candidate:
    push si
    push cx
    mov bx, [U(search_term)]
.compare:
    mov al, [bx]
    test al, al
    jz .found
    jcxz .mismatch
    test byte [U(grep_flags)], GREP_INSENSITIVE
    jz .exact
    call grep_lower
    mov ah, al
    mov al, [si]
    call grep_lower
    cmp al, ah
    jmp .matched
.exact:
    cmp al, [si]
.matched:
    jne .mismatch
    inc si
    inc bx
    dec cx
    jmp .compare
.mismatch:
    pop cx
    pop si
    inc si
    loop .candidate
.missing:
    stc
    ret
.found:
    pop cx
    pop si
    clc
    ret

grep_lower:
    cmp al, 'A'
    jb .done
    cmp al, 'Z'
    ja .done
    or al, 0x20
.done:
    ret

grep_flags db 0
%ifndef CF_COMMAND_OVERLAYS
grep_data
%endif
%ifdef CF_EXTENDED_IO
%ifndef CF_COMMAND_OVERLAYS
%include "cmp.inc"
%endif
%else

cmd_cmp:
    call split_argument
    jc .usage
    mov [U(line_target)], bx
    call open_file
    jc file_error
    cmp si, U(root_buffer_a)
    jne .first
    ; The second stock file can reuse the root read buffer. cmp has no
    ; compiler source in flight, so keep the first there for this command.
    push cx
    mov di, U(cc_source)
    rep movsb
    mov si, U(cc_source)
    pop cx
.first:
    push si
    push cx
    mov si, [U(line_target)]
    call skip_spaces
    call open_file
    pop dx
    pop di
    jc file_error
    cmp cx, dx
    jne .different
    test cx, cx
    jz ok
    repe cmpsb
    je ok
.different:
    say cmp_diff
    mov ax, 1
    ret
.usage:
    say cmp_usage
    mov ax, 2
    ret
%endif

%macro pathname_last_slash 0
bsd_last_slash:
    cmp di, si
    jbe .done
    cmp byte [di-1], '/'
    je .done
    dec di
    jmp bsd_last_slash
.done:
    ret
%endmacro

%ifndef CF_COMMAND_OVERLAYS
%include "pathname-tools.inc"
%else
pathname_last_slash
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "od.inc"
%endif

print_hex:
    add al, '0'
    cmp al, '9'
    jbe print_char
    add al, 'a'-'9'-1
    jmp print_char

%ifndef CF_COMMAND_OVERLAYS
%include "binary-tools.inc"
%endif

decimal_argument:
    xor ax, ax
    cmp byte [si], 0
    je .bad
.next:
    mov bl, [si]
    test bl, bl
    jz .good
    sub bl, '0'
    cmp bl, 9
    ja .bad
    imul ax, ax, byte 10
    xor bh, bh
    add ax, bx
    cmp ax, 999
    ja .bad
    inc si
    jmp .next
.good:
    clc
    ret
.bad:
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
shell_usage db "usage: sh FILE or sh -c COMMAND",13,10,0
%endif
%ifndef CF_COMMAND_OVERLAYS
script_recursive db "sh: nested scripts are unsupported",13,10,0
%endif
script_active db 0
script_stop db 0
script_parse db 0
%ifdef SHELL_FULL
%ifndef CF_COMMAND_OVERLAYS
script_if dw 1
script_conditional_msg db "sh: invalid or incomplete if block",13,10,0
%endif
%endif
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
script_stream times STREAM_STATE_WORDS dw 0
script_stream_read equ script_stream+stream_read-stream_state
script_chunk_skip dw 0
script_cr db 0
script_arg_bytes dw 0
script_arg_count dw 0
getopts_offset db 1
%else
script_record dw 0
script_cookie dw 0
script_offset dw 0
%endif
script_next dw 0
script_end dw 0
%ifdef CF_COMMAND_OVERLAYS
script_inline_next dw 0
script_input_lineno dw 0
script_command_lineno dw 0
var_expansion_error db "sh: invalid or long parameter expansion",13,10,0
var_assignment_error db "sh: expected NAME or NAME=value",13,10,0
var_lineno db "LINENO",0
%endif
%ifndef CF_COMMAND_OVERLAYS
spool_script_error db "sh: bad script line or disk read",13,10,0
%endif
%endif
%ifndef CF_COMMAND_OVERLAYS
manual_data
%endif
; A temporary pathname for man and the spool copy command.
; Path scratch used by command lookup, file tools, and make's first target.
man_path times FILE_NAME db 0
%ifndef CF_COMMAND_OVERLAYS
grep_usage_data
%endif
%ifndef CF_COMMAND_OVERLAYS
%ifdef CF_EXTENDED_IO
cmp_usage db "usage: cmp [-s] FILE1 FILE2",13,10,0
%else
cmp_usage db "usage: cmp FILE1 FILE2",13,10,0
%endif
cmp_diff db "files differ",13,10,0
binary_tool_data
%endif
line_limit dw 0
line_target dw 0
line_mode db 0
search_term dw 0
%ifndef CF_COMMAND_OVERLAYS
search_found db 0
%endif
