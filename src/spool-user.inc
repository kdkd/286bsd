; A directory result of zero identifies /spool itself.
spool_stat:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si+1], 'u'
    je .query
%endif
    cmp word [si], '/s'
    jne .missing
%ifndef CF_COMMAND_OVERLAYS
    cmp word [si+2], 'po'
    jne .missing
%endif
.query:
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

%ifdef CF_COMMAND_OVERLAYS
; Return zero when the path has no explicit spool execute setting.
spool_query_exec:
    push si
    push bx
    push cx
    push dx
    push di
    call resolve_path
    jc .default
    mov dx, si
    call spool_child_path
    jc .default
    xor bx, bx
    mov cx, SPOOL_EXEC_MODE
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    jne .done
.default:
    xor ax, ax
.done:
    pop di
    pop dx
    pop cx
    pop bx
    pop si
    ret
%endif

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

%ifdef CF_COMMAND_OVERLAYS
spool_is_usr_root:
    cmp byte [si+4], 0
    jne .done
    cmp word [si+2], 'sr'
    jne .done
    cmp word [si], '/u'
.done:
    ret
%endif

spool_ls:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(spool_ls_kind)], FS_TEXT
    pusha
    mov dx, si
    mov cx, SPOOL_MTIME
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    je .restore
    mov [U(ls_date)], dx
    mov [U(ls_time)], ax
    mov [U(spool_ls_kind)], cl
.restore:
    popa
%endif
    test ax, ax
    jz .directory
    mov dx, FS_TEXT
%ifdef CF_COMMAND_OVERLAYS
    mov dl, [U(spool_ls_kind)]
%endif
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
    ; Only the merged /usr root hides reserved spool names.
    cmp word [U(path_buf)+3], 'r'
    jne .list
    mov cl, SPOOL_LIST_USR_MTIME
.list:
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
%ifdef CF_COMMAND_OVERLAYS
    mov ax, cx
%endif
    mov cx, [U(src_record)+SPOOL_LENGTH]
    mov dx, FS_TEXT
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, SPOOL_EXEC_ALLOW
    jne .kind
    mov dx, FS_SPOOL_EXECUTABLE
.kind:
%endif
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

%ifdef CF_COMMAND_OVERLAYS
spool_ls_kind db 0
%endif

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
%ifdef CF_COMMAND_OVERLAYS
    pusha
    mov dx, si
    mov cx, SPOOL_CHECK_PATH
    sys SYS_SPOOL_DIRECTORY
    cmp ax, 1
    popa
    cmc
    ret
%else
    mov di, U(spool_root_path)
    jmp match_child
%endif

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
%endif
