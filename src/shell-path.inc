%ifndef CF_COMMAND_OVERLAYS
%include "shell-export.inc"
%endif

path_exec_lookup:
    mov [U(exec_path_name)], si
    xor cx, cx
.name:
    lodsb
    cmp al, ' '
    jbe .name_end
    cmp al, '/'
    je .missing
    inc cx
    jmp .name
.name_end:
%ifdef CF_COMMAND_OVERLAYS
    test cx, cx
    jz .missing
%else
    jcxz .missing
%endif
    dec si
    mov [U(exec_lookup_args)], si
    mov [U(exec_path_name_size)], cx
    mov si, U(exec_path)
.directory:
%ifndef CF_COMMAND_OVERLAYS
    cmp byte [si], 0
    je .missing
%endif
    mov di, U(exec_lookup_path)
.copy_directory:
    lodsb
    test al, al
    jz .path_end
    cmp al, ':'
    je .candidate
    stosb
    jmp .copy_directory
.path_end:
%ifdef CF_COMMAND_OVERLAYS
    xor si, si
%else
    dec si
%endif
.candidate:
    mov [U(exec_path_next)], si
%ifdef CF_COMMAND_OVERLAYS
    cmp di, U(exec_lookup_path)
    je .basename
%endif
    cmp byte [di-1], '/'
    je .basename
    mov al, '/'
    stosb
.basename:
    mov cx, [U(exec_path_name_size)]
    mov ax, di
    add ax, cx
    cmp ax, U(exec_lookup_path)+FILE_NAME-1
    ja .next
    mov si, [U(exec_path_name)]
    rep movsb
    mov byte [di], 0
    mov si, U(exec_lookup_path)
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(exec_path_scripts)]
    call shell_probe_program
    jnc .found
%else
%ifdef CF_EXTENDED_IO
    mov word [U(native_cf_record)], 0
%endif
    call native_open_file
    jc .next
    call exec_lookup_image
    jnc .found
%endif
.next:
    mov si, [U(exec_path_next)]
%ifdef CF_COMMAND_OVERLAYS
    test si, si
    jz .missing
%endif
    jmp .directory
.found:
    ret
.missing:
    stc
    ret

exec_path_set db 0
%ifdef CF_COMMAND_OVERLAYS
exec_path_scripts db 0
%endif
exec_path_name dw 0
exec_path_name_size dw 0
exec_path_next dw 0
%ifndef CF_COMMAND_OVERLAYS
exec_path times EXEC_PATH_BYTES db 0
%endif

%ifdef CF_COMMAND_OVERLAYS
; Probe an explicit pathname in SI. AL permits a shell script.
; AX is one for a script, zero for a native image, and carry means missing.
shell_probe_program:
    push ax
    push si
    call spool_query_exec
    cmp ax, SPOOL_EXEC_DENY
    je .denied
    mov word [U(native_cf_record)], 0
    call native_open_file
    jc .script
    call exec_lookup_image
    jc .script
    add sp, 4
    clc
    ret
.script:
    pop si
    pop ax
    test al, al
    jz .missing
    call script_check_shebang
    test ax, ax
    jnz .missing
    inc ax
    clc
    ret
.denied:
    add sp, 4
.missing:
    stc
    ret

; Set carry if the command word contains a slash. Keep SI at its start.
shell_word_path:
    push si
    xor dx, dx
.byte:
    call shell_arg_byte
    jbe .absent
    cmp al, '/'
    jne .byte
    stc
    pop si
    ret
.absent:
    clc
    pop si
    ret
%endif
