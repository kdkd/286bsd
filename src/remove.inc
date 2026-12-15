%ifdef CF_COMMAND_OVERLAYS
%define REMOVE_FORCE 1
%define REMOVE_VERBOSE 2

cmd_rmdir:
    mov ax, U(remove_directory)
    xor bx, bx
    jmp remove_arguments

cmd_rm:
    mov ax, U(remove_file)
    mov bl, 1

remove_arguments:
    mov [U(remove_action)], ax
    mov byte [U(remove_flags)], 0
.options:
    cmp byte [si], '-'
    jne .paths
    cmp byte [si+1], ' '
    jbe .paths
    cmp word [si], '--'
    jne .flags
    cmp byte [si+2], ' '
    jbe .end_options
.flags:
    inc si
.flag:
    lodsb
    test bl, bl
    jnz .rm_flag
    cmp al, 'p'
    jne .usage
    mov word [U(remove_action)], U(remove_parents)
    jmp .more_flags
.rm_flag:
    cmp al, 'f'
    jne .verbose
    or byte [U(remove_flags)], REMOVE_FORCE
    jmp .more_flags
.verbose:
    cmp al, 'v'
    jne .recurse
    or byte [U(remove_flags)], REMOVE_VERBOSE
    jmp .more_flags
.recurse:
    cmp al, 'r'
    je .tree
    cmp al, 'R'
    jne .usage
.tree:
    mov word [U(remove_action)], U(remove_tree)
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.end_options:
    add si, 2
    call skip_spaces
.paths:
    cmp byte [si], 0
    jne .spelling
    test byte [U(remove_flags)], REMOVE_FORCE
    jne ok
    jmp .usage
.spelling:
    cmp word [U(remove_action)], U(remove_tree)
    je .words
    call shell_one_path
    jnc .one
.words:
    push si
.validate:
    xor dx, dx
    xor cx, cx
.byte:
    call shell_arg_byte
    jc .bad_word
    jz .checked
    inc cx
    jmp .byte
.checked:
    jcxz .bad_word
    call skip_spaces
    cmp byte [si], 0
    jne .validate
    pop si
    mov word [U(remove_result)], 0
.word:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call [U(remove_action)]
    pop si
    test ax, ax
    jz .next
    mov [U(remove_result)], ax
.next:
    cmp byte [si], 0
    jne .word
    mov ax, [U(remove_result)]
    ret
.one:
    jmp [U(remove_action)]
.bad_word:
    pop si
.usage:
    say remove_usage
    mov ax, 1
    ret

; Keep the existing whole-path spelling when an unquoted name has spaces.
shell_one_path:
    call shell_path_quoted
    jc .done
    mov di, si
.scan:
    mov al, [di]
    test al, al
    jz .done
    inc di
    cmp al, ' '
    ja .scan
    push si
    call file_kind
    pop si
.done:
    ret

remove_action dw 0
remove_name dw 0
remove_result dw 0
remove_flags db 0
remove_usage db "usage: rm [-fRrv] FILE ... or rmdir [-p] DIR ...",13,10,0

; Keep the traversal path separate from the canonical lookup scratch.
remove_tree_path equ root_buffer_a
remove_tree_record equ root_buffer_a+FILE_NAME

; The path resolver folds dots. Reject a final . or .. before resolving.
; DI returns the end of the final component, excluding trailing slashes.
remove_leaf_end:
    mov di, si
    xor al, al
    mov cx, FILE_NAME
    repne scasb
    jne .invalid
    dec di
.trailing_slash:
    cmp di, si
    jbe .invalid
    cmp byte [di-1], '/'
    jne .leaf
    dec di
    jmp .trailing_slash
.leaf:
    cmp byte [di-1], '.'
    jne .ready
    lea bx, [di-1]
    cmp bx, si
    je .invalid
    cmp byte [bx-1], '/'
    je .invalid
    cmp byte [bx-1], '.'
    jne .ready
    dec bx
    cmp bx, si
    je .invalid
    cmp byte [bx-1], '/'
    je .invalid
.ready:
    clc
    ret
.invalid:
    stc
    ret

remove_parents:
    call remove_leaf_end
    jc write_error
    mov cx, di
    sub cx, si
    mov di, U(remove_tree_path)
    rep movsb
.remove:
    mov byte [di], 0
    push di
    mov si, U(remove_tree_path)
    call remove_directory
    pop di
    test ax, ax
    jnz .done
.parent:
    dec di
    cmp di, U(remove_tree_path)
    jbe ok
    cmp byte [di], '/'
    jne .parent
.collapse:
    cmp byte [di-1], '/'
    jne .remove
    dec di
    cmp di, U(remove_tree_path)
    ja .collapse
    jmp ok
.done:
    ret

remove_tree:
    call remove_leaf_end
    jc write_error
    push si
    call resolve_path
    jc .bad_path
    call spool_stat
    jc .ram
    test ax, ax
    jnz .leaf
    test dx, dx
    jz .bad_path                  ; The /spool mount root is fixed.
    pop ax
    call remove_tree_copy
    jmp remove_tree_spool
.ram:
    call lookup_ram
    jc .leaf
    cmp byte [di+FILE_KIND], FS_DIR
    jne .leaf
    pop ax
    call remove_tree_copy
    jmp remove_tree_ram
.leaf:
    pop si
    jmp remove_file
.bad_path:
    pop si
    jmp write_error

remove_tree_copy:
    mov di, U(remove_tree_path)
    call copy_string
    lea bp, [di-1]
    ret

; CX and DX identify the spool parent. Keep its slot and generation
; on the stack while walking a child. Each unlink uses the usual commit.
remove_tree_spool:
    xor bx, bx
.scan:
    push cx
    push dx
    mov dx, U(remove_tree_record)
    mov cx, 1
    sys SYS_SPOOL_DIRECTORY
    pop dx
    pop cx
    test ax, ax
    jnz write_error
    cmp byte [U(remove_tree_record)], 0
    je .next
    mov al, [U(remove_tree_record)+SPOOL_PARENT_SLOT]
    and al, SPOOL_SLOT_MASK
    cmp al, dl
    jne .next
    cmp [U(remove_tree_record)+SPOOL_PARENT_ID], cx
    jne .next
    push bx
    push cx
    push dx
    push bp
    mov si, U(remove_tree_record)
    call remove_tree_append
    jc .error
    test byte [U(remove_tree_record)+SPOOL_PARENT_SLOT], SPOOL_DIR
    jz .file
    call spool_stat
    jc .error
    test ax, ax
    jnz .error
    cmp cx, [U(remove_tree_record)+SPOOL_ID]
    jne .error
    call remove_tree_spool
    jmp .child_done
.file:
    call remove_file
    jmp .child_done
.error:
    call write_error
.child_done:
    pop bp
    pop dx
    pop cx
    pop bx
    mov byte [ds:bp], 0
    test ax, ax
    jnz .done
.next:
    inc bx
    cmp bx, SPOOL_COUNT
    jb .scan
    mov si, U(remove_tree_path)
    jmp remove_directory
.done:
    ret

remove_tree_ram:
    mov bx, U(files)
.scan:
    mov si, bx
    mov di, U(remove_tree_path)
    call match_child
    jc .next
    mov di, si
.component:
    mov al, [di]
    inc di
    cmp al, '/'
    je .next
    test al, al
    jnz .component
    push bx
    push bp
    call remove_tree_append
    jc .error
    cmp byte [bx+FILE_KIND], FS_DIR
    jne .file
    call remove_tree_ram
    jmp .child_done
.file:
    call remove_file
    jmp .child_done
.error:
    call write_error
.child_done:
    pop bp
    pop bx
    mov byte [ds:bp], 0
    test ax, ax
    jnz .done
.next:
    add bx, FILE_SIZE
    cmp bx, U(files_end)
    jb .scan
    mov si, U(remove_tree_path)
    jmp remove_directory
.done:
    ret

; Append a single name, including its NUL, within the path limit.
remove_tree_append:
    cmp word [si], '.'
    je .invalid
    cmp word [si], '..'
    jne .append
    cmp byte [si+2], 0
    je .invalid
.append:
    mov di, bp
    mov al, '/'
    stosb
    mov cx, U(remove_tree_path)+FILE_NAME
    sub cx, di
    jbe .invalid
.byte:
    lodsb
    cmp al, '/'
    je .invalid
    stosb
    test al, al
    jz .done
    loop .byte
.invalid:
    stc
    ret
.done:
    lea bp, [di-1]
    mov si, U(remove_tree_path)
    clc
    ret

remove_spool_result:
    test ax, ax
    jnz write_error
remove_success:
    test byte [U(remove_flags)], REMOVE_VERBOSE
    je ok
    mov si, [U(remove_name)]
    call print
    say newline
    jmp ok
%else
%define remove_directory cmd_rmdir
%define remove_file cmd_rm
%define remove_spool_result spool_path_result
%define remove_success ok
%endif

remove_directory:
%ifdef CF_COMMAND_OVERLAYS
    mov [U(remove_name)], si
    call remove_leaf_end
    jc write_error
%endif
    call resolve_path
    jc write_error
%ifdef CF_ROOT
    mov cx, SPOOL_RMDIR
    call spool_directory_edit
    jnc remove_spool_result
%endif
    call lookup_ram
    jc write_error
    cmp byte [di+FILE_KIND], FS_DIR
    jne not_directory
    push di
    mov bx, U(files)
.children:
    mov si, bx
    mov di, U(path_buf)
    call match_child
    jnc .nonempty
    add bx, FILE_SIZE
    cmp bx, U(files_end)
    jb .children
    pop di
    call mark_file_changed
    mov byte [di], 0
    jmp remove_success
.nonempty:
    pop di
    say dir_nonempty
    mov ax, 1
    ret

remove_file:
%ifdef CF_COMMAND_OVERLAYS
    mov [U(remove_name)], si
%endif
    call resolve_path
    jc file_error
%ifdef CF_ROOT
    call spool_stat
    jc .ram
    mov dx, si
    mov cx, 2
    sys SYS_SPOOL_DIRECTORY
    jmp remove_spool_result
.ram:
%endif
    call lookup_ram
    jc .program
    cmp byte [di+FILE_KIND], FS_DIR
    je write_error
    call mark_file_changed
    mov byte [di], 0
    jmp remove_success
.program:
    mov di, U(executable_directory)
    call match_child
    jc .missing
    mov di, U(binary_name)
    call same
    jne .missing
    cmp byte [U(executable_ready)], 0
    je .missing
    mov byte [U(executable_ready)], 0
    jmp remove_success
.missing:
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(remove_name)]
    call file_kind
    jnc write_error
    mov si, [U(remove_name)]
    call resolve_path
    jc file_error
    call source_find
    jnc write_error
    test byte [U(remove_flags)], REMOVE_FORCE
    je file_error
    jmp ok
%else
    jmp file_error
%endif

%ifndef CF_COMMAND_OVERLAYS
%undef remove_path
%endif
