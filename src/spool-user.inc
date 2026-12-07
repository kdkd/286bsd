; A directory result of zero identifies /spool itself.
spool_stat:
    cmp word [si], '/s'
    jne .missing
    cmp word [si+2], 'po'
    jne .missing
    mov dx, si
    xor cx, cx
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    je .missing
    clc
    ret
.missing:
    stc
    ret

spool_move:
    mov dx, si
    mov si, U(file_target_path)
    mov cx, SPOOL_RENAME
    sys SYS_SPOOL_DIRECTORY
spool_path_result:
    test ax, ax
    jnz write_error
    jmp ok

spool_directory_edit:
    push si
    call spool_child_path
    pop si
    jc .done
    mov dx, si
    sys SYS_SPOOL_DIRECTORY
    clc
.done:
    ret

spool_ls:
%ifdef CF_COMMAND_OVERLAYS
    pusha
    mov dx, si
    mov cx, SPOOL_MTIME
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    je .restore
    mov [U(ls_date)], dx
    mov [U(ls_time)], ax
.restore:
    popa
%endif
    test ax, ax
    jz .directory
    mov dx, FS_TEXT
    jmp show_entry
.directory:
%ifdef CF_COMMAND_OVERLAYS
    call ls_directory_mode
    jnz ls_report_directory
%endif
    mov [U(root_buffer_a)], cx
    mov [U(root_buffer_a)+2], dx
    xor bx, bx
.next:
    mov dx, U(src_record)
%ifdef CF_COMMAND_OVERLAYS
    mov cx, SPOOL_LIST_MTIME
%else
    mov cx, 1
%endif
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz ls_scan_error
    cmp byte [U(src_record)], 0
    je .advance
    mov al, [U(src_record)+SPOOL_PARENT_SLOT]
    and al, SPOOL_SLOT_MASK
    cmp al, [U(root_buffer_a)+2]
    jne .advance
    mov ax, [U(src_record)+SPOOL_PARENT_ID]
    cmp ax, [U(root_buffer_a)]
    jne .advance
%ifdef CF_COMMAND_OVERLAYS
    mov [U(ls_time)], si
    mov [U(ls_date)], di
%endif
    mov si, U(src_record)
    mov cx, [U(src_record)+SPOOL_LENGTH]
    mov dx, FS_TEXT
    test byte [U(src_record)+SPOOL_PARENT_SLOT], SPOOL_DIR
    jz .show
    mov dx, FS_DIR
.show:
    call show_entry
.advance:
    inc bx
    cmp bx, SPOOL_COUNT
    jb .next
    jmp ok

; Buffer a file for shell consumers that expect contiguous input.
spool_open_small:
    call spool_stat
    jc .done
    test ax, ax
    jz .missing
%ifdef CF_EXTENDED_IO
    cmp cx, EXEC_INLINE_MAX
%else
    cmp cx, FILE_CAPACITY
%endif
    ja .missing
    mov bx, ax
    mov di, dx
    push si
%ifdef CF_EXTENDED_IO
    push cx
%endif
    xor si, si
    mov dx, U(root_buffer_a)
%ifdef CF_EXTENDED_IO
    jcxz .copied
.read:
    sys SYS_SPOOL_READ
    test ax, ax
    jle .short
    add si, ax
    add dx, ax
    sub cx, ax
    jnz .read
.copied:
    pop cx
%else
    sys SYS_SPOOL_READ
    cmp ax, cx
    jne .short
%endif
    pop si
%ifdef CF_EXTENDED_IO
    mov [U(native_cf_record)], bx
    mov [U(native_cf_cookie)], di
%endif
    mov si, U(root_buffer_a)
    mov bx, cx
    mov byte [si+bx], 0
    clc
.done:
    ret
.short:
%ifdef CF_EXTENDED_IO
    pop cx
%endif
    pop si
.missing:
    stc
    ret

spool_stream_open:
    test ax, ax
    jz spool_stat.missing
    mov [U(src_handle)], ax
    mov [U(spool_cookie)], dx
    mov word [U(src_offset)], 0
    mov word [U(stream_read)], U(spool_chunk)
%ifdef CF_EXTENDED_IO
    xor dx, dx
%endif
    ret

spool_chunk:
    mov bx, [U(src_handle)]
    mov di, [U(spool_cookie)]
    mov si, [U(src_offset)]
    mov cx, 512
    mov dx, U(root_buffer_a)
    sys SYS_SPOOL_READ
    cmp ax, -1
    je .failed
    mov cx, ax
    add [U(src_offset)], ax
    mov si, U(root_buffer_a)
    clc
    ret
.failed:
    stc
    ret

spool_root_path db "/spool",0
%ifndef CF_COMMAND_OVERLAYS
spool_cookie dw 0
%endif

; Resolve a shell operand and check that it names a child of /spool.
spool_target_path:
    call resolve_path
    jnc spool_child_path
    ret
spool_child_path:
    mov di, U(spool_root_path)
    jmp match_child

spool_write_buffer:
    mov dx, U(path_buf)
spool_write_path:
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    ret

%ifdef CF_EXTENDED_IO
native_cf_record dw 0
native_cf_cookie dw 0

; Find the tail boundary by reading blocks backward from the file end.
spool_tail:
    call spool_stream_open
    jc stream_tail.error
stream_tail:
    mov bp, [U(line_limit)]
    test bp, bp
    je ok
    jcxz .print
    mov [U(src_offset)], cx
    call .backward
    jc .error
    cmp byte [si], 10
    jne .scan
    dec si
    dec cx
    jcxz .earlier
.scan:
    cmp byte [si], 10
    jne .previous
    dec bp
    jz .boundary
.previous:
    dec si
    loop .scan
.earlier:
    cmp word [U(src_offset)], 0
    je .print
    call .backward
    jc .error
    jmp .scan
.boundary:
    inc si
    sub si, U(root_buffer_a)
    add [U(src_offset)], si
.print:
    jmp stream_cat
.error:
    jmp file_error
.backward:
    mov si, [U(src_offset)]
    mov cx, si
    dec cx
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(stream_read)], U(source_chunk)
    jne .spool
    and cx, KERNEL_COPY_LIMIT-1
    jmp .aligned
.spool:
%endif
    and cx, 511
.aligned:
    inc cx
    sub si, cx
    mov [U(src_offset)], si
%ifdef CF_COMMAND_OVERLAYS
    push si
    push cx
    call [U(stream_read)]
    pop ax
    pop word [U(src_offset)]
    jc .short
    cmp ax, cx
    jne .short
%else
    mov bx, [U(src_handle)]
    mov di, [U(spool_cookie)]
    mov dx, U(root_buffer_a)
    sys SYS_SPOOL_READ
    cmp ax, cx
    jne .short
    mov si, dx
%endif
    add si, cx
    dec si
    clc
    ret
.short:
    stc
    ret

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
    cmp cx, SPOOL_MAX
    ja .too_large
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

spool_copy_limit db "cp: spool limit 32767",13,10,0
%endif
