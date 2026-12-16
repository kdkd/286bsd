%ifdef CF_COMMAND_OVERLAYS
overlay_as:
    mov byte [U(asm_interrupted)], 0
    mov byte [U(asm_raw)], 0
    mov byte [U(asm_raw_stage)], 0
    call asm_pp_read_options
    jc .failed
    cmp word [si], '-b'
    jne .output
    cmp byte [si+2], ' '
    jne overlay_as_program.usage
    add si, 2
    call skip_spaces
    cmp word [si], '-o'
    jne overlay_as_program.usage
    inc byte [U(asm_raw)]
.output:
%else
cmd_as:
%endif
    cmp word [si], 0x6f2d
    je .program
%ifdef CF_COMMAND_OVERLAYS
    cmp si, [U(asm_pp_options)]
    jne overlay_as_program.usage
    call shell_path_operand
    jc overlay_as_program.usage
%endif
    call assemble_clock
    jc .failed
    mov ax, [U(asm_cursor)]
    sub ax, U(asm_output)
    call print_number
    say assembled_msg
    mov si, U(asm_output)
    mov cx, [U(asm_cursor)]
    sub cx, si
    jmp dump_bytes
.program:
%ifdef CF_COMMAND_OVERLAYS
    jmp overlay_as_program
%else
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
    call split_argument
    jc .usage
    mov [U(cc_output)], si
    mov si, bx
    call skip_spaces
    call assemble_clock
    jc .failed
    mov bx, U(asm_output)
    mov ax, [U(asm_cursor)]
    sub ax, bx
    xor cx, cx
    mov dx, U(asm_written)
    jmp save_native_program
.usage:
    say asm_usage
%endif
.failed:
asm_user_failure:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(asm_interrupted)], 0
    je .error
    mov byte [U(script_stop)], 1
    mov ax, 130
    ret
.error:
%endif
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
%ifdef CF_AS_STORAGE
asm_usage db "usage: as [-p] [-L|-O] [-DNAME[=N]] [-UNAME] [-I DIR] [[-b] -o PATH] SOURCE",13,10,0
%else
asm_usage db "usage: as [-p] [-DNAME[=NUMBER]] [-UNAME] [-I DIR] [[-b] -o PATH] SOURCE",13,10,0
%endif
asm_interrupted db 0
asm_progress_option db 0
asm_progress_left dw 0
asm_progress_layout db "as: layout pass",13,10,0
asm_progress_output db "as: output pass",13,10,0
asm_progress_prefix db "as: processed another ",0
asm_progress_suffix db " source lines",13,10,0
%else
asm_usage db "usage: as [-o PATH] SOURCE",13,10,0
%endif
asm_written db "as: wrote ",0
assembled_msg db " bytes assembled",13,10,0
