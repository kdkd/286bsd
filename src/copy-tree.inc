%define COPY_TREE_DEPTH 16
%define COPY_DIRENT_HEADER 8
%define COPY_DIRENT_MAX (COPY_DIRENT_HEADER+FILE_NAME)

copy_tree:
    call resolve_path
    jc file_error
    mov di, U(copy_tree_source)
    call copy_string
    mov si, U(file_target_path)
    mov di, U(copy_tree_source)
    call same
    je .inside
    call match_child
    jnc .inside
    mov si, U(file_target_path)
    mov di, U(copy_tree_target)
    call copy_string
    mov byte [U(copy_tree_depth)], 0
    mov word [U(copy_tree_status)], 0
    call copy_tree_walk
    cmp ax, 130
    je .done
    or ax, [U(copy_tree_status)]
.done:
    ret
.inside:
    say copy_tree_inside
    mov ax, 1
    ret

; Reopen the parent at its saved directory position after each child.
; Every traversal holds at most one descriptor, regardless of depth.
copy_tree_walk:
    cmp byte [U(copy_tree_depth)], COPY_TREE_DEPTH
    jae .too_deep
    inc byte [U(copy_tree_depth)]
    mov si, U(copy_tree_target)
    call mkdir_ensure
    test ax, ax
    jnz .return
    mov ax, 2                   ; Skip . and ..
.next:
    call copy_tree_read
    test ax, ax
    js .read_error
    jz .stamp
    push ax
    mov di, U(copy_tree_source)
    call copy_tree_append
    jc .long_path
    push ax
    mov di, U(copy_tree_target)
    call copy_tree_append
    jc .long_target
    push ax
    mov al, [U(copy_tree_dirent)+6]
    cmp al, DIR_TYPE_DIR
    je .directory
    cmp al, DIR_TYPE_REG
    jne .special
    mov si, U(copy_tree_target)
    mov di, U(file_target_path)
    call copy_string
    mov si, U(copy_tree_source)
    call copy_file.target_ready
    jmp .restore_target
.directory:
    call copy_tree_walk
    jmp .restore_target
.special:
    say copy_tree_special
    mov ax, 1
.restore_target:
    pop di
    mov byte [di], 0
.restore_source:
    pop di
    mov byte [di], 0
.child_done:
    cmp ax, 130
    je .interrupt
    or [U(copy_tree_status)], ax
    pop ax
    jmp .next
.interrupt:
    add sp, 2
    jmp .return
.long_target:
    say copy_tree_path_error
    mov ax, 1
    jmp .restore_source
.long_path:
    say copy_tree_path_error
    mov ax, 1
    jmp .child_done
.read_error:
    say copy_tree_io
    mov ax, 1
    jmp .return
.stamp:
    mov si, U(copy_tree_source)
    call copy_read_attributes
    mov si, U(copy_tree_target)
    call copy_apply_attributes
.return:
    dec byte [U(copy_tree_depth)]
    ret
.too_deep:
    say copy_tree_depth_error
    mov ax, 1
    ret

; Append the checked directory entry name to DI. Return the old NUL in AX.
copy_tree_append:
    xor ax, ax
    mov cx, FILE_NAME
    repne scasb
    jne .full
    mov al, [U(copy_tree_dirent)+7]
    inc ax
    cmp ax, cx
    ja .full
    mov byte [di-1], '/'
    mov cx, ax
    lea ax, [di-1]
    mov si, U(copy_tree_dirent)+COPY_DIRENT_HEADER
    rep movsb
    clc
    ret
.full:
    stc
    ret

; AX holds the directory position. Return the next position, zero at EOF,
; or minus one on failure. Grow the buffer only enough for one entry.
copy_tree_read:
    push ax
    mov bx, VFS_FD_AUTO
    mov dx, U(copy_tree_source)
    xor cx, cx
    sys SYS_FD_OPEN
    pop dx
    test ax, ax
    js .done
    mov bx, ax
    mov cx, SEEK_SET
    sys SYS_LSEEK
    test ax, ax
    js .close
    mov cx, 12
.entry:
    mov dx, U(copy_tree_dirent)
    mov si, U(copy_tree_base)
    sys SYS_GETDIRENTRIES
    test ax, ax
    jns .read
    add cx, 4
    cmp cx, COPY_DIRENT_MAX
    jbe .entry
    jmp .close
.read:
    jz .close
    xor dx, dx
    mov cx, SEEK_CUR
    sys SYS_LSEEK
.close:
    push ax
    sys SYS_FD_CLOSE
    pop ax
.done:
    ret

copy_recursive db 0
copy_tree_depth db 0
copy_tree_status dw 0
copy_tree_base dd 0
copy_tree_dirent equ copy_directory+FILE_NAME
copy_tree_source equ copy_tree_dirent+COPY_DIRENT_MAX
copy_tree_target equ copy_tree_source+FILE_NAME
%if FILE_CAPACITY+1+LINE_MAX+1+3*FILE_NAME+COPY_DIRENT_MAX > CC_SOURCE_MAX+1
    %error Copy workspace exceeds the idle compiler buffer
%endif
copy_tree_inside db "cp: destination is within the source directory",13,10,0
copy_tree_io db "cp: cannot read directory",13,10,0
copy_tree_special db "cp: unsupported directory entry",13,10,0
copy_tree_path_error db "cp: recursive path too long",13,10,0
copy_tree_depth_error db "cp: recursive depth limit reached",13,10,0
