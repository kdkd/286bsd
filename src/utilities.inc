cmd_shell:
    cmp byte [U(script_active)], 0
    jne .recursive
    cmp byte [si], 0
    je .usage
    call .init
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
.options:
    cmp byte [si], '-'
    jne .operand
    inc si
    cmp byte [si], '-'
    je .end_options
.flag:
    lodsb
    cmp al, 'c'
    je .command
    call script_option_bit
    jc .usage
    or [U(script_options)], ah
    jmp .more_flags
.command:
    mov bl, 1
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.end_options:
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
.operand:
    cmp byte [si], 0
    je .usage
    test bl, bl
    jz .file
    call script_parse_command
    test ax, ax
    jnz .return
%else
    cmp word [si], 0x632d
    jne .file
    cmp byte [si+2], ' '
    jne .usage
    add si, 3
%endif
    mov byte [U(script_active)], 1
    mov byte [U(script_stop)], 0
    call script_command
    jmp .return
.init:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(script_depth)], 0
    mov byte [U(script_cr)], 0
    mov byte [U(script_case_open)], 0
    mov word [U(script_loop_next)], 0
    mov word [U(script_stream_read)], 0
    mov byte [U(script_options)], 0
    mov byte [U(script_test_context)], 0
%elifdef SHELL_FULL
    mov word [U(script_if)], 1
%endif
    xor ax, ax
    mov [U(last_status)], ax
    mov [U(script_parse)], al
    mov ax, [U(pipe_stage)]
    or ax, [U(redirect_path)]
    jne .initialized
    inc byte [U(script_parse)]
.initialized:
    ret
.file:
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc .usage
    mov cx, si
    mov si, dx
    jmp .file_args
.exec_file:
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    cmp byte [U(script_active)], 0
    jne .recursive
    call .init
.file_args:
    call script_store_args
    test ax, ax
    jnz .return
%endif
%ifdef CF_ROOT
    push si
    call resolve_path
    jc .buffered
%ifdef CF_COMMAND_OVERLAYS
    call stream_open
    jc .buffered
    add sp, 2
    call script_save_stream
    mov word [U(script_chunk_skip)], 0
%else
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
    mov [U(script_next)], ax
    mov [U(script_end)], ax
    mov byte [U(script_active)], 1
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
%endif
    call disk_script_line
    jc .spool_error
    test ax, ax
    jz .done
    call skip_spaces
    cmp byte [si], 0
    je .spool_skip
    cmp byte [si], '#'
    je .spool_skip
    pop ax
%ifdef CF_COMMAND_OVERLAYS
    call script_here_document
    test ax, ax
    jnz .return
%endif
    call script_command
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
    say spool_script_error
    mov ax, 1
    mov byte [U(script_stop)], 1
    jmp .return
%ifdef CF_COMMAND_OVERLAYS
.spool_interrupt:
    pop ax
    say edit_interrupt
    say newline
    mov ax, 130
    mov byte [U(script_stop)], 1
    jmp .return
%endif
.buffered:
    pop si
%endif
    mov di, U(script_body)
    mov cx, FILE_CAPACITY
    call read_small_file
%ifdef CF_COMMAND_OVERLAYS
    jc .file_error
%else
    jc file_error
%endif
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
.done:
    pop ax
.return:
    mov byte [U(script_active)], 0
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(script_arg_bytes)], 0
    mov byte [U(script_options)], 0
%endif
%ifdef SHELL_FULL
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(script_depth)], 0
%else
    cmp word [U(script_if)], 1
%endif
    je .status
    cmp byte [U(script_stop)], 0
    je script_conditional_error
.status:
%endif
    ret
.recursive:
    say script_recursive
    mov ax, 1
    ret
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
%endif

%ifdef CF_ROOT
; Keep the saved file position and input chunk across the commands the
; script runs. Commands may use the shell's ordinary disk stream buffers.
%define SCRIPT_CHUNK_BYTES (FILE_CAPACITY-LINE_MAX)
script_chunk equ script_body+LINE_MAX+1
disk_script_line:
    mov di, U(script_body)
.next_byte:
    mov si, [U(script_next)]
    cmp si, [U(script_end)]
    jb .read_byte
    push di
%ifdef CF_COMMAND_OVERLAYS
    call script_load_chunk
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
    cmp di, U(script_body)+LINE_MAX
    jae .error
    stosb
    jmp .next_byte
.eof:
    cmp di, U(script_body)
    jne .line
    xor ax, ax
    ret
.line:
    mov byte [di], 0
    mov si, U(script_body)
    mov ax, 1
    clc
    ret
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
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

script_invoke:
    cmp byte [U(script_parse)], 0
    je .ordinary
    call run_line_from
    jmp .status
.ordinary:
    call execute_line
%ifdef CF_COMMAND_OVERLAYS
    call script_check_failure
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

script_option_bit:
    mov ah, SCRIPT_XTRACE
    cmp al, 'x'
    je .done
    mov ah, SCRIPT_ERREXIT
    cmp al, 'e'
    je .done
    stc
.done:
    ret

; Validate every option before updating the active script's flags.
script_change_options:
    mov dl, [U(script_options)]
.next_group:
    lodsb
    mov dh, al
    cmp al, '-'
    je .begin
    cmp al, '+'
    jne .invalid
.begin:
    xor bx, bx
.flag:
    lodsb
    call script_option_bit
    jc .invalid
    or bl, ah
    cmp byte [si], ' '
    ja .flag
    cmp dh, '-'
    je .enable
    not bl
    and dl, bl
    jmp .rest
.enable:
    or dl, bl
.rest:
    call skip_spaces
    cmp byte [si], 0
    jne .next_group
    mov [U(script_options)], dl
    jmp ok
.invalid:
    mov ax, 2
    ret

script_options db 0
script_test_context db 0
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
    jne .done
    cmp byte [si+2], ' '
    jne .done
    add si, 2
    call skip_spaces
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

cmd_od:
    call open_file
    jc file_error
dump_bytes:
    xor di, di
    jcxz .done
.next:
    lodsb
    push ax
    shr al, 4
    call print_hex
    pop ax
    and al, 15
    call print_hex
    call print_space
    inc di
    test di, 15
    jnz .continue
    push si
    say newline
    pop si
.continue:
    loop .next
    test di, 15
    jz .done
    say newline
.done:
    jmp ok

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
    imul ax, ax, 10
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
script_recursive db "sh: nested scripts are unsupported",13,10,0
script_active db 0
script_stop db 0
script_parse db 0
%ifdef SHELL_FULL
%ifndef CF_COMMAND_OVERLAYS
script_if dw 1
%endif
%ifdef CF_COMMAND_OVERLAYS
script_conditional_msg db "sh: invalid or incomplete if block, case or for",13,10,0
%else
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
%else
script_record dw 0
script_cookie dw 0
script_offset dw 0
%endif
script_next dw 0
script_end dw 0
spool_script_error db "sh: bad script line or disk read",13,10,0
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
%ifdef CF_EXTENDED_IO
cmp_usage db "usage: cmp ["
%ifdef CF_COMMAND_OVERLAYS
    db "-l | "
%endif
    db "-s] FILE1 FILE2",13,10,0
%else
cmp_usage db "usage: cmp FILE1 FILE2",13,10,0
%endif
cmp_diff db "files differ",13,10,0
%ifndef CF_COMMAND_OVERLAYS
binary_tool_data
%endif
line_limit dw 0
line_target dw 0
line_mode db 0
search_term dw 0
%ifndef CF_COMMAND_OVERLAYS
search_found db 0
%endif
