; Complete the final unquoted token at the interactive shell prompt.
%ifdef CF_COMMAND_OVERLAYS
overlay_complete:
    mov bx, [U(edit_pos)]
%else
complete_line:
    cmp byte [U(completion_enabled)], 0
    je .done
%endif
    cmp bx, [U(edit_size)]
    jne .done
    lea di, [bx+U(line)]
    mov dx, di
.token:
    cmp di, U(line)
    je .scan
    cmp byte [di-1], ' '
    je .scan
    dec di
    jmp .token
.scan:
    mov bp, di
    mov bx, di
    mov si, di
.byte:
    lodsb
    test al, al
    jz .prefix
    cmp al, '"'
    je .done
    cmp al, 39
    je .done
    cmp al, '/'
    jne .byte
    mov bx, si
    jmp .byte
.prefix:
    mov [U(completion_prefix)], bx
    sub dx, bx
    mov [U(completion_length)], dx
    mov word [U(completion_matches)], 0
    mov si, U(line)
    call skip_spaces
    cmp si, bp
    jne .files
    cmp bx, bp
    jne .files
    mov bx, U(commands)
.command:
    call command_short_name
    test di, di
%ifdef CF_COMMAND_OVERLAYS
    jz .programs
%else
    jz .append
%endif
    mov si, di
    xor dx, dx                 ; a command name needs a space before its arguments
    call completion_entry
    add bx, COMMAND_ENTRY_BYTES
    jmp .command
%ifdef CF_COMMAND_OVERLAYS
.programs:
    cmp byte [U(exec_path_set)], 0
    je .append
    cmp word [U(completion_length)], 0
    je .append
    mov word [U(listing_consumer)], U(completion_executable)
    call refresh_files
    mov si, U(exec_path)
.directory:
    mov di, si
.path_byte:
    mov al, [di]
    test al, al
    jz .list_path
    cmp al, ':'
    je .list_path
    inc di
    jmp .path_byte
.list_path:
    mov byte [di], 0
    push ax
    push di
    call completion_list_directory
    pop di
    pop ax
    stosb
    mov si, di
    test al, al
    jnz .directory
    jmp short .append
%endif
.files:
    mov di, U(man_path)
    mov si, bp
    mov cx, bx
    sub cx, bp
    cmp cx, FILE_NAME
    jae .done
    rep movsb
    mov byte [di], 0
    call refresh_files
    mov si, U(man_path)
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(listing_consumer)], U(completion_entry)
    call completion_list_directory
    jmp short .append
%else
    call resolve_path
    jc .done
    call lookup_directory
    jc .done
    mov word [U(listing_consumer)], U(completion_entry)
    mov si, U(man_path)
    call cmd_ls
%endif
.append:
    mov word [U(listing_consumer)], 0
    cmp word [U(completion_matches)], 0
    je .done
    mov si, U(completion_suffix)
    mov di, U(line)
    add di, [U(edit_size)]
    mov dx, di
.copy:
    cmp word [U(edit_size)], LINE_MAX
    jae .finish
    lodsb
    test al, al
    jnz .put
    cmp word [U(completion_matches)], 1
    jne .finish
    cmp word [U(completion_kind)], FS_DIR
    je .slash
    cmp word [U(completion_kind)], 0
    jne .finish
    mov al, ' '
    jmp .trailer
.slash:
    mov al, '/'
.trailer:
    stosb
    inc word [U(edit_size)]
    jmp .finish
.put:
    stosb
    inc word [U(edit_size)]
    jmp .copy
.finish:
    mov byte [di], 0
    mov ax, [U(edit_size)]
    mov [U(edit_pos)], ax
    mov bx, di
    sub bx, dx
    jmp write_bytes
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
; Fixed commands were already considered. Disk entries must be executable.
completion_executable:
    cmp dx, FS_EXECUTABLE
    je .match
    cmp dx, FS_SPOOL_EXECUTABLE
    jne ok
.match:
    call completion_simple_name
    jc ok
    xor dx, dx
%endif
; Keep only the longest common suffix shared by the matching entries.
completion_entry:
    pusha
    mov di, [U(completion_prefix)]
    mov cx, [U(completion_length)]
    jcxz .matches
    repe cmpsb
    jne .done
.matches:
    mov di, U(completion_suffix)
    cmp word [U(completion_matches)], 0
    jne .common
    inc word [U(completion_matches)]
    mov [U(completion_kind)], dx
    call copy_string
    jmp .done
.common:
    lodsb
    cmp al, [di]
    jne .cut
    inc di
    test al, al
    jnz .common
    jmp .done
.cut:
    mov byte [di], 0
    mov word [U(completion_matches)], 2
.done:
    popa
    xor ax, ax
    ret

%ifndef CF_COMMAND_OVERLAYS
completion_enabled db 0
%endif
completion_prefix dw 0
completion_length dw 0
completion_matches dw 0
completion_kind dw 0
completion_suffix equ ed_buffer
