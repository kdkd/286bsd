%define COPY_SKIP 1
%define COPY_ASK 2
%define COPY_TERMINAL 0x8000

cmd_cp:
    xor dx, dx
    jmp copy_start
cmd_mv:
    mov dx, 1
copy_start:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(copy_input)], -1
    mov byte [U(copy_input_owned)], 0
    mov byte [U(copy_reply_cr)], 0
    call copy_file
    push ax
    mov bx, [U(copy_input)]
    cmp bx, -1
    je .done
    test bx, bx
    jns .close_input
    mov al, [U(copy_reply_cr)]
    mov [U(after_cr)], al
.close_input:
    cmp byte [U(copy_input_owned)], 0
    je .done
    and bx, ~COPY_TERMINAL
    sys SYS_FD_CLOSE
.done:
    pop ax
    ret
%endif
copy_file:
    mov [U(file_append)], dx
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(copy_recursive)], 0
    mov byte [U(copy_preserve)], 0
    mov byte [U(copy_overwrite)], 0
.options:
    cmp byte [si], '-'
    jne .source_word
    cmp byte [si+1], ' '
    jbe .source_word
    cmp word [si], '--'
    je .end_options
    inc si
.flag:
    lodsb
    cmp al, 'f'
    je .overwrite
    cmp al, 'n'
    je .skip
    cmp al, 'i'
    je .ask
    cmp al, 'p'
    je .preserve
    cmp al, 'R'
    je .recursive
    cmp al, 'r'
    jne .usage
.recursive:
    cmp word [U(file_append)], 0
    jne .usage
    mov byte [U(copy_recursive)], 1
    jmp .more_flags
.preserve:
    cmp word [U(file_append)], 0
    jne .usage
    mov byte [U(copy_preserve)], 1
    jmp .more_flags
.overwrite:
    xor al, al
    jmp .policy
.skip:
    mov al, COPY_SKIP
    jmp .policy
.ask:
    mov al, COPY_ASK
.policy:
    mov [U(copy_overwrite)], al
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.end_options:
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
.source_word:
    mov bx, U(copy_operands)
.decode:
    push bx
    call shell_path_word
    pop bx
    jc .usage
    mov [bx], dx
    add bx, 2
    cmp byte [si], 0
    jne .decode
    cmp bx, U(copy_operands)+4
    jb .usage
    ja .directory_target
    push word [U(copy_operands)]
    mov si, dx
    jmp .target_path
.directory_target:
    push bx
    mov si, dx
    call resolve_path
    jc .not_directory
    call lookup_directory
    jc .not_directory
    mov si, U(path_buf)
    mov di, U(copy_directory)
    call copy_string
    pop bx
    sub bx, 2
    mov [U(copy_sources_end)], bx
    jmp copy_multiple
.not_directory:
    pop bx
    say copy_directory_required
    mov ax, 1
    ret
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
    jc .target_check
    push si
    call copy_into_directory
    pop si
    jc write_error
.target_check:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(copy_recursive)], 0
    je .target_ready
    push si
    call file_kind
    pop si
    jc file_error
    cmp dx, FS_DIR
    je copy_tree
%endif
.target_ready:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(copy_overwrite)], 0
    je .write_target
    push si
    mov si, U(file_target_path)
    call file_kind
    pop si
    jc .write_target
    push si
    call file_kind
    pop si
    jc file_error
    cmp word [U(file_append)], 0
    jne .skip_target
    cmp dx, FS_DIR
    je file_error
.skip_target:
    cmp byte [U(copy_overwrite)], COPY_SKIP
    je ok
    push si
    call copy_confirm
    pop si
    jnc .write_target
    ret
.write_target:
%endif
%ifdef CF_EXTENDED_IO
    cmp word [U(file_append)], 0
    jnz .resolve
    push si
    mov si, U(file_target_path)
    call spool_child_path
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
%ifdef CF_COMMAND_OVERLAYS
    jnc .disk_move
%else
    jnc spool_move
%endif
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
%ifdef CF_COMMAND_OVERLAYS
    mov di, U(cc_source)
    mov cx, FILE_CAPACITY
    call read_small_file
    mov si, U(cc_source)
    jnc .read
    jz file_error
    jmp write_error
.read:
%else
    call open_resolved
    jc file_error
    cmp cx, FILE_CAPACITY
    ja write_error
%endif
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
%ifdef CF_COMMAND_OVERLAYS
.disk_move:
    cmp byte [U(copy_overwrite)], COPY_SKIP
    jne spool_move
    mov dx, si
    mov si, U(file_target_path)
    mov cx, SPOOL_RENAME_NOREPLACE
    sys SYS_SPOOL_DIRECTORY
    jmp spool_path_result
%endif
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

%ifdef CF_COMMAND_OVERLAYS
copy_multiple:
    mov word [U(copy_source_next)], U(copy_operands)
    mov word [U(copy_result)], 0
.next:
    mov bx, [U(copy_source_next)]
    cmp bx, [U(copy_sources_end)]
    jae .done
    mov si, [bx]
    add bx, 2
    mov [U(copy_source_next)], bx
    push si
    mov si, U(copy_directory)
    mov di, U(file_target_path)
    call copy_string
    pop si
    push si
    call copy_into_directory
    pop si
    jc .bad
    call copy_file.target_check
    jmp .complete
.bad:
    call write_error
.complete:
    cmp ax, 130
    je .interrupted
    or [U(copy_result)], ax
    jmp .next
.done:
    mov ax, [U(copy_result)]
.interrupted:
    ret

copy_source_next dw 0
copy_sources_end dw 0
copy_result dw 0
copy_directory_required db "cp or mv: target must be a directory",13,10,0
; cp and tee use the first FILE_CAPACITY+1 bytes for file contents.
copy_operands equ cc_source+FILE_CAPACITY+1
copy_directory equ copy_operands+LINE_MAX+1
%endif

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
copy_usage db "usage: cp [-finpRr] SOURCE ... DESTINATION",13,10
           db "       mv [-fin] SOURCE ... DESTINATION",13,10,0
%else
copy_usage db "usage: cp or mv SOURCE DESTINATION",13,10,0
%endif

%ifdef CF_EXTENDED_IO
; The destination is canonical. Read the source through its usual backend.
spool_copy_file:
%ifdef CF_COMMAND_OVERLAYS
    call copy_read_attributes
%endif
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
    call spool_copy_mode
    mov dx, U(file_target_path)
    call spool_write_path
    jnz write_error
    jmp .complete
.same_file:
    call spool_stat
    jc file_error
    jmp ok
.stream:
    test dx, dx
    jnz .too_large
    call spool_copy_mode
    mov bp, cx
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
    jz .complete
    mov bp, SPOOL_APPEND
    jmp .next
.end:
    cmp bp, SPOOL_APPEND
    jne .write
.complete:
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(file_target_path)
    jmp copy_apply_attributes
%else
    jmp ok
%endif
.too_large:
    say spool_copy_limit
    mov ax, 1
    ret

spool_copy_limit db "cp: spool limit 65535",13,10,0

spool_copy_mode:
    mov cx, SPOOL_REPLACE
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(copy_overwrite)], COPY_SKIP
    jne .done
    mov cx, SPOOL_CREATE
.done:
%endif
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; Save the available source metadata before the copy changes path state.
copy_read_attributes:
    xor ax, ax
    mov [U(touch_reference_date)], ax
    mov [U(copy_exec_mode)], al
    cmp byte [U(copy_preserve)], 0
    je .done
    call spool_query_exec
    mov [U(copy_exec_mode)], al
    push si
    call file_mtime
    pop si
    jc .done
    mov [U(touch_reference_time)], ax
    mov [U(touch_reference_date)], dx
.done:
    ret

copy_apply_attributes:
    xor bx, bx
    mov bl, [U(copy_exec_mode)]
    mov ax, [U(touch_reference_date)]
    or ax, bx
    je ok
    push si
    call spool_child_path
    pop si
    jc ok
    test bx, bx
    jz .stamp
    mov dx, si
    mov cx, SPOOL_EXEC_MODE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz write_error
.stamp:
    cmp word [U(touch_reference_date)], 0
    je ok
    mov cx, SPOOL_TOUCH_REFERENCE_EXISTING
    jmp touch_reference.update

copy_preserve db 0
copy_exec_mode db 0
copy_overwrite db 0
%include "copy-confirm.inc"
%endif
