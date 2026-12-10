cmd_cp:
    xor dx, dx
    jmp copy_file
cmd_mv:
    mov dx, 1
copy_file:
    mov [U(file_append)], dx
%ifdef CF_COMMAND_OVERLAYS
.options:
    cmp byte [si], '-'
    jne .source_word
    cmp byte [si+2], ' '
    ja .source_word
    cmp word [si], '--'
    je .end_options
    cmp word [si], '-f'
    jne .source_word
    add si, 2
    call skip_spaces
    jmp .options
.end_options:
    add si, 2
    call skip_spaces
.source_word:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    je .usage
    push dx                    ; decoded source
    push si                    ; destination before quote removal
    mov di, U(root_buffer_a)
    call copy_string
    mov si, U(root_buffer_a)
    call shell_path_word
    jc .legacy_target
    cmp byte [si], 0
    jne .legacy_target
    pop si
    mov si, dx
    jmp .target_path
.legacy_target:
    ; Earlier shells used the whole destination, including bare spaces.
    pop si
    cmp byte [si], 39
    je .quoted_target_error
    cmp byte [si], '"'
    je .quoted_target_error
    jmp .target_path
.quoted_target_error:
    pop si
    jmp .usage
%else
    call split_argument
    jc .usage
    push si
    mov si, bx
    call skip_spaces
%endif
.target_path:
    call resolve_path
    jc .bad_target
    call lookup_directory
    pushf
    mov si, U(path_buf)
    mov di, U(file_target_path)
    call copy_string
    popf
    pop si
    jc .target_ready
    push si
    call copy_into_directory
    pop si
    jc write_error
.target_ready:
%ifdef CF_EXTENDED_IO
    cmp word [U(file_append)], 0
    jnz .resolve
    push si
    mov si, U(file_target_path)
    mov di, U(spool_root_path)
    call match_child
    pop si
    jnc spool_copy_file
.resolve:
%endif
    call resolve_path
    jc file_error
%ifdef CF_ROOT
    cmp word [U(file_append)], 0
    je .ram
    call spool_stat
    jnc spool_move
.ram:
%endif
    call lookup_ram
    mov ax, di
    jnc .source
    xor ax, ax
.source:
    mov [U(file_original)], ax
    cmp word [U(file_append)], 0
    je .open
    test ax, ax
    jz write_error
.open:
    call open_resolved
    jc file_error
    cmp cx, FILE_CAPACITY
    ja write_error
    mov [U(file_source)], si
    mov [U(file_bytes)], cx
    mov si, U(file_target_path)
    cmp word [U(file_append)], 0
    je .target
    push si
    call resolve_path
    jc .bad_target
    mov di, U(tmp_dir)
    call match_child
    mov ax, [U(file_original)]
    jc .destination_private
    cmp ax, U(tmp_files)
    jb .cross_device
    jmp .same_device
.destination_private:
    cmp ax, U(tmp_files)
    jae .cross_device
.same_device:
    add sp, 2
    mov si, U(path_buf)
    call lookup_ram
    jc .new_name
    cmp di, [U(file_original)]
    je ok
    cmp byte [di+FILE_KIND], FS_DIR
    je write_error
    mov byte [di], 0
    jmp .rename
.new_name:
    call check_new_path
    jc write_error
.rename:
    mov di, [U(file_original)]
    call mark_file_changed
    call copy_string
    jmp ok
.target:
    call update_file
    jc write_error
    cmp di, [U(file_original)]
    je ok
    call mark_file_changed
    mov cx, [U(file_bytes)]
    mov si, [U(file_original)]
    mov ax, FS_TEXT
    test si, si
    jz .check_kind
    mov al, [si+FILE_KIND]
.check_kind:
%ifdef CF_COMMAND_OVERLAYS
    cmp al, FS_TEXT
    jne .copy_kind
    mov si, [U(file_source)]
    push ax
    call exec_lookup_image
    pop ax
    jc .copy_kind
    mov al, FS_EXECUTABLE
.copy_kind:
%endif
    mov [di+FILE_KIND], al
    mov [di+FILE_LENGTH], cx
    lea di, [di+FILE_DATA]
    mov si, [U(file_source)]
    rep movsb
    xor al, al
    stosb
    jmp ok
.bad_target:
    pop si
    jmp write_error
.cross_device:
    pop si
    say cross_device_msg
    mov ax, 1
    ret
.usage:
    say copy_usage
    mov ax, 1
    ret

; Append the source basename to a saved canonical directory.
copy_into_directory:
    push di
    call resolve_path
    jc .bad_source
    mov di, si
.end:
    cmp byte [di], 0
    je .basename
    inc di
    jmp .end
.basename:
    mov dx, di
    call bsd_last_slash
    mov si, di
    sub dx, si
    pop di
    jz .bad
    dec di
    cmp byte [di-1], '/'
    je .room
    mov byte [di], '/'
    inc di
.room:
    add dx, di
    cmp dx, U(file_target_path)+FILE_NAME-1
    ja .bad
    call copy_string
    clc
    ret
.bad_source:
    pop di
.bad:
    stc
    ret

cross_device_msg db "mv: cross-device move requires cp and rm",13,10,0
%ifdef CF_COMMAND_OVERLAYS
copy_usage db "usage: cp or mv [-f] SOURCE DESTINATION",13,10,0
%else
copy_usage db "usage: cp or mv SOURCE DESTINATION",13,10,0
%endif

%ifdef CF_EXTENDED_IO
; The destination is canonical. Read the source through its usual backend.
spool_copy_file:
    call resolve_path
    jc file_error
    mov di, U(file_target_path)
    call same
    je .same_file
    call stream_open
    jnc .stream
    call open_resolved
    jc file_error
    mov bx, cx
    mov cx, SPOOL_REPLACE
    mov dx, U(file_target_path)
    call spool_write_path
    jnz write_error
    jmp ok
.same_file:
    call spool_stat
    jc file_error
    jmp ok
.stream:
    test dx, dx
    jnz .too_large
    mov bp, SPOOL_REPLACE
.next:
    call [U(stream_read)]
    jc file_error
    jcxz .end
.write:
    mov bx, cx
    mov cx, bp
    mov dx, U(file_target_path)
    call spool_write_path
    jnz write_error
    test bx, bx
    jz ok
    mov bp, SPOOL_APPEND
    jmp .next
.end:
    cmp bp, SPOOL_REPLACE
    je .write
    jmp ok
.too_large:
    say spool_copy_limit
    mov ax, 1
    ret

spool_copy_limit db "cp: spool limit 65535",13,10,0
%endif
