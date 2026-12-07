%define EXEC_PATH_BYTES 96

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
    jcxz .missing
    dec si
    mov [U(exec_lookup_args)], si
    mov [U(exec_path_name_size)], cx
    mov si, U(exec_path)
.directory:
    cmp byte [si], 0
    je .missing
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
    dec si
.candidate:
    mov [U(exec_path_next)], si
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
%ifdef CF_EXTENDED_IO
    mov word [U(native_cf_record)], 0
%endif
    mov si, U(exec_lookup_path)
    call native_open_file
    jc .next
    call exec_lookup_image
    jnc .found
.next:
    mov si, [U(exec_path_next)]
    jmp .directory
.found:
    ret
.missing:
    stc
    ret

exec_path_set db 0
exec_path_name dw 0
exec_path_name_size dw 0
exec_path_next dw 0
exec_path times EXEC_PATH_BYTES db 0
