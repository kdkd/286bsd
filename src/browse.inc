; Reuse ls directory enumeration so the browser sees every mounted filesystem.
cmd_browse:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(desk_mode)], 0
browse_start:
%endif
    call editor_interactive
    jne .usage
    call resolve_path
    jc file_error
    call lookup_directory
    jc not_directory
.directory:
    mov di, U(browse_directory)
    call copy_string
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(browse_message)], 0
%endif
.first:
    xor ax, ax
    mov [U(browse_index)], ax
    mov [U(browse_top)], ax
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(desk_mouse_hit)], -1
%endif
.draw:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    jne .graphical
%endif
    sys SYS_TERMSIZE
    cmp dx, 5
    jb .usage
    sub dx, 4
    mov [U(browse_rows)], dx
    mov [U(browse_width)], ax
    say edit_clear
    mov si, U(browse_directory)
    call browse_text
    say newline
    say newline
%ifdef CF_COMMAND_OVERLAYS
    jmp .entries
.graphical:
    call desk_begin_draw
    jc desk_error
.entries:
%endif
    mov word [U(browse_count)], 0
    mov word [U(browse_kind)], 0
    mov word [U(listing_consumer)], U(browse_entry)
    mov si, U(browse_directory)
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(ls_directory_only)], 0
    call ls_list
%else
    call cmd_ls
%endif
    mov word [U(listing_consumer)], 0
    test ax, ax
%ifdef CF_COMMAND_OVERLAYS
    jnz .read_error
%else
    jnz .done
%endif
    cmp word [U(browse_count)], 0
    je .keys
    mov ax, [U(browse_index)]
    cmp ax, [U(browse_count)]
    jae .first
.keys:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    jne .graphical_keys
%endif
    say newline
%ifdef CF_COMMAND_OVERLAYS
    xor si, si
    xchg si, [U(browse_message)]
    test si, si
    jnz .show_keys
%endif
    mov si, U(browse_keys)
.show_keys:
    call browse_text
%ifdef CF_COMMAND_OVERLAYS
    jmp .wait
.graphical_keys:
    call desk_end_draw
    jc desk_error
%endif
.wait:
    call readkey
    test al, al
    jnz .key
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    je .yield
    call desk_mouse_poll
    cmp ax, 1
    je .draw
    cmp ax, 2
    je .open
.yield:
    sys SYS_TTY_PAUSE
%else
    sys SYS_YIELD
%endif
    jmp .wait
.key:
    cmp byte [U(after_cr)], 0
    je .dispatch
    mov byte [U(after_cr)], 0
    cmp al, 10
    je .wait
.dispatch:
    cmp al, 'q'
    je .quit
    cmp al, 3
    jne .clipboard
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    jne desk_copy_entry
%endif
    jmp .quit
.clipboard:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    je .escape
    cmp al, 24
    je desk_cut_entry
    cmp al, 22
    je desk_paste_entry
    cmp al, 12
    je desk_go_to
.escape:
    cmp al, 27
    jne .motion
    cmp byte [U(desk_mode)], 0
    jne .quit
.motion:
%endif
    cmp al, KEY_UP
    je .up
    cmp al, KEY_DOWN
    je .down
%ifdef CF_COMMAND_OVERLAYS
    cmp al, KEY_PAGE_UP
    je .page_up
    cmp al, KEY_PAGE_DOWN
    je .page_down
    cmp al, 'n'
    je .rename
    cmp al, 'm'
    je .mkdir
%endif
    cmp al, KEY_LEFT
    je .parent
    cmp al, 'c'
    je .chdir
    cmp al, 'r'
    je .draw
%ifdef CF_EXTENDED_IO
    cmp al, 'x'
    je .run
%endif
    cmp al, 13
    jne .maybe_lf
    mov byte [U(after_cr)], 1
    jmp .open
.maybe_lf:
    cmp al, 10
    jne .wait
.open:
    mov ax, [U(browse_kind)]
    test ax, ax
    jz .wait
    mov si, U(browse_target)
    cmp ax, FS_DIR
    je .directory
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    jne desk_open_file
%endif
    jmp cmd_edit
%ifdef CF_EXTENDED_IO
.run:
    mov ax, [U(browse_kind)]
    test ax, ax
    jz .wait
    cmp ax, FS_DIR
    je .wait
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    jne desk_run_file
%endif
    say edit_clear
    mov si, U(browse_target)
    mov di, U(browse_directory)
    call copy_string             ; native_open_file can reuse browse_target
    mov si, U(browse_directory)
    mov [U(native_name)], si
    mov bx, U(empty_string)
    jmp run_native_path
%endif
.up:
    mov ax, [U(browse_index)]
    test ax, ax
    jz .wait
    dec ax
.select_up:
    mov [U(browse_index)], ax
    cmp ax, [U(browse_top)]
    jae .draw
    mov [U(browse_top)], ax
    jmp .draw
.down:
    mov ax, [U(browse_index)]
    inc ax
    cmp ax, [U(browse_count)]
    jae .wait
.select_down:
    mov [U(browse_index)], ax
    inc ax
    sub ax, [U(browse_rows)]
    jc .draw
    cmp ax, [U(browse_top)]
    jbe .draw
    mov [U(browse_top)], ax
    jmp .draw
%ifdef CF_COMMAND_OVERLAYS
.page_up:
    mov ax, [U(browse_top)]
    sub ax, [U(browse_rows)]
    jnc .top_up
    xor ax, ax
.top_up:
    mov [U(browse_top)], ax
    mov ax, [U(browse_index)]
    sub ax, [U(browse_rows)]
    jnc .select_up
    xor ax, ax
    jmp .select_up
.page_down:
    mov dx, [U(browse_count)]
    test dx, dx
    jz .wait
    sub dx, [U(browse_rows)]
    jnc .limit_top
    xor dx, dx
.limit_top:
    mov ax, [U(browse_top)]
    add ax, [U(browse_rows)]
    cmp ax, dx
    jbe .top_down
    mov ax, dx
.top_down:
    mov [U(browse_top)], ax
    mov ax, [U(browse_index)]
    add ax, [U(browse_rows)]
    cmp ax, [U(browse_count)]
    jb .select_down
    mov ax, [U(browse_count)]
    dec ax
    jmp .select_down

.rename:
    cmp word [U(browse_kind)], 0
    je .wait
    mov si, U(browse_target)
    call spool_child_path
    jc .rename_unavailable
    mov si, U(.rename_apply)
    jmp .name_prompt
.mkdir:
    mov si, U(.mkdir_apply)
.name_prompt:
    mov [U(browse_name_action)], si
    call desk_leave
    mov ax, [U(browse_width)]
    dec ax
    mov [U(edit_width)], ax
    mov ax, [U(browse_rows)]
    add ax, 3
    mov [U(edit_height)], ax
    mov ax, U(browse_name_label)
    mov dx, U(.name_commit)
    mov cx, U(.draw)
    jmp edit_query
.name_commit:
    jcxz .name_cancel
    mov si, U(ed_chunk)
    mov di, si
    mov al, '/'
    repne scasb
    je .invalid_name
    mov [di], cl                ; CX is zero after scanning the whole name.
    cmp word [si], '.'
    je .invalid_name
    cmp word [si], '..'
    jne .name_valid
    cmp byte [si+2], 0
    je .invalid_name
.name_valid:
    mov si, U(browse_directory)
    mov di, U(ed_path)
    call copy_string
    dec di
    mov ax, di
    add ax, [U(edit_query_used)]
    cmp ax, U(ed_path)+FILE_NAME-2
    ja .invalid_name
    mov al, '/'
    stosb
    mov si, U(ed_chunk)
    call copy_string
    jmp [U(browse_name_action)]
.rename_apply:
    mov dx, U(browse_target)
    mov si, U(ed_path)
    mov cx, SPOOL_RENAME_NOREPLACE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .rename_failed
    mov word [U(browse_message)], U(browse_renamed)
.name_cancel:
    jmp .draw
.mkdir_apply:
    mov si, U(ed_path)
    call mkdir_basic
    test ax, ax
    jnz .mkdir_failed
    mov word [U(browse_message)], U(browse_created)
    jmp .draw
.mkdir_failed:
    mov word [U(browse_message)], U(browse_mkdir_failed)
    jmp .draw
.invalid_name:
    mov word [U(browse_message)], U(browse_invalid_name)
    jmp .draw
.rename_failed:
    mov word [U(browse_message)], U(browse_rename_failed)
    jmp .draw
.rename_unavailable:
    mov word [U(browse_message)], U(browse_rename_unavailable)
    jmp .draw
%endif
.parent:
    mov si, U(browse_directory)
    mov di, si
    cmp word [si], '/'
    je .wait
    xor al, al
    mov cx, FILE_NAME
    repne scasb
    dec di
    call bsd_last_slash
    cmp di, U(browse_directory)+1
    je .parent_end
    dec di
.parent_end:
    mov byte [di], 0
    jmp .first
.chdir:
%ifdef CF_COMMAND_OVERLAYS
    call desk_leave
%endif
    say edit_clear
    mov si, U(browse_directory)
    jmp cmd_cd
.quit:
%ifdef CF_COMMAND_OVERLAYS
    call desk_leave
%endif
    say edit_clear
    jmp ok
.usage:
    say browse_usage
    mov ax, 1
%ifdef CF_COMMAND_OVERLAYS
    jmp .done
.read_error:
    call file_error
%endif
.done:
%ifdef CF_COMMAND_OVERLAYS
    call desk_leave
%endif
    ret

; SI names a directory entry and DX is its kind. Preserve ls scan state.
browse_entry:
    pusha
    mov ax, [U(browse_count)]
    inc word [U(browse_count)]
    sub ax, [U(browse_top)]
    jc .done
    cmp ax, [U(browse_rows)]
    jae .done
    add ax, [U(browse_top)]
    push dx
    push si
    cmp ax, [U(browse_index)]
    jne .unselected
    call browse_select
    mov al, '>'
    jmp .marker
.unselected:
    mov al, ' '
.marker:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_mode)], 0
    jne .graphical
%endif
    call print_char
    call print_space
    pop si
    pop dx
    push dx
    call browse_text
    pop dx
    cmp dx, FS_DIR
    jne .newline
    mov al, '/'
    call print_char
.newline:
    say newline
%ifdef CF_COMMAND_OVERLAYS
    jmp .done
.graphical:
    pop si
    pop dx
    call desk_entry
%endif
.done:
    popa
    xor ax, ax
    ret

browse_select:
    mov bp, dx
    push si
    mov si, U(browse_directory)
    mov di, U(browse_target)
    call copy_string
    dec di
    pop si
    path_components U(browse_target)
    jc .done
    mov [U(browse_kind)], bp
.done:
    ret

; Leave room for the selection marker and a trailing directory slash.
browse_text:
    mov cx, [U(browse_width)]
    sub cx, 4
    jbe .done
    mov dx, si
    xor bx, bx
.next:
    cmp byte [si+bx], 0
    je write_bytes
    inc bx
    loop .next
    jmp write_bytes
.done:
    ret

browse_usage db "usage: browse [DIRECTORY] on an interactive terminal",13,10,0
%ifdef CF_COMMAND_OVERLAYS
browse_keys db "Arrows/PgUp/PgDn  Enter Open  X Run  N Rename  M Mkdir  C Cd  R  Q",0
browse_name_label db "Name: ",0
browse_renamed db "Renamed",0
browse_rename_failed db "Cannot rename: check the name and destination",0
browse_rename_unavailable db "Rename is available in /spool",0
browse_created db "Created directory",0
browse_mkdir_failed db "Cannot create directory",0
browse_invalid_name db "Invalid entry name or path too long",0
browse_message dw 0
browse_name_action dw 0
%else
browse_keys db "Up/Down Select  Left Parent  Enter Open  "
%ifdef CF_EXTENDED_IO
            db "X Run  "
%endif
            db "C Chdir  R Refresh  Q Quit",0
%endif
browse_width dw 0
browse_rows dw 0
browse_index dw 0
browse_top dw 0
browse_count dw 0
browse_kind dw 0
%ifndef CF_COMMAND_OVERLAYS
listing_consumer dw 0
%endif
browse_directory equ man_path
browse_target equ ed_buffer
