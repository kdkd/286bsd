; Use the browser's selection and filesystem operations with VGA rows.
%define DESK_COLS (VGA_WIDTH/8)
%define DESK_FIRST_FILE 3
%define DESK_FILE_ROWS 20
%define DESK_STATUS 23
%define DESK_KEYS 24
%define DESK_NORMAL 0x0102
%define DESK_SELECTED 0x0304
%define DESK_TITLE 0x0105
%define DESK_PATH 0x0605
%define DESK_PAPER 0x0207
%define DESK_CARET 0x0702
DESK_EDIT_WIDTH equ DESK_COLS
DESK_EDIT_ROWS equ DESK_KEYS-1
DESK_SCRATCH_BYTES equ DESK_COLS+2*FILE_NAME

cmd_desk:
    ; A make recipe can launch the desktop while its queue is live.
    mov bx, si
    sub sp, DESK_SCRATCH_BYTES
    mov si, U(desk_line)
    mov di, sp
    mov cx, DESK_SCRATCH_BYTES/2
    rep movsw
    mov si, bx
    mov byte [U(desk_mode)], 1
    mov byte [U(desk_clip_path)], 0
    call browse_start
    mov si, sp
    mov di, U(desk_line)
    mov cx, DESK_SCRATCH_BYTES/2
    rep movsw
    add sp, DESK_SCRATCH_BYTES
    ret

desk_begin_draw:
    cmp byte [U(desk_visible)], 0
    jne .header
    mov bx, VGA_ENTER
    sys SYS_VGA
    test ax, ax
    jnz .failed
    mov byte [U(desk_visible)], 1
    mov di, U(bmp_palette)
    xor ax, ax
    mov cx, BMP_PALETTE_BYTES/2
    rep stosw
    mov di, U(bmp_palette)
    mov si, U(desk_colors)
    mov cx, desk_colors_end-desk_colors
    rep movsb
    mov bx, VGA_PALETTE
    mov dx, U(bmp_palette)
    sys SYS_VGA
    test ax, ax
    jnz .failed
    mov bx, VGA_MOUSE_OPEN
    sys SYS_VGA
    mov byte [U(desk_mouse_enabled)], 0
    test ax, ax
    jnz .header
    inc byte [U(desk_mouse_enabled)]
.header:
    mov bx, VGA_MOUSE_HIDE
    sys SYS_VGA
    mov word [U(browse_width)], DESK_COLS
    mov word [U(browse_rows)], DESK_FILE_ROWS
    mov word [U(desk_row)], DESK_FIRST_FILE
    xor ax, ax
    xor bx, bx
    mov si, U(desk_title)
    mov dx, DESK_TITLE
    call desk_render
    mov ax, 1
    xor bx, bx
    mov si, U(browse_directory)
    mov dx, DESK_PATH
    call desk_render
    mov ax, 2
    call desk_blank
    clc
    ret
.failed:
    stc
    ret

desk_entry:
    xor bx, bx
    mov bl, al
    cmp dx, FS_DIR
    jne .colors
    mov bh, 1
.colors:
    mov dx, DESK_NORMAL
    cmp bl, '>'
    jne .draw
    mov dx, DESK_SELECTED
.draw:
    mov ax, [U(desk_row)]
    inc word [U(desk_row)]
    jmp desk_render

desk_end_draw:
    mov ax, [U(desk_row)]
.blank:
    cmp ax, DESK_STATUS
    jae .footer
    push ax
    call desk_blank
    pop ax
    inc ax
    jmp .blank
.footer:
    xor si, si
    xchg si, [U(browse_message)]
    test si, si
    jnz .status
    mov si, U(desk_motion)
.status:
    mov ax, DESK_STATUS
    xor bx, bx
    mov dx, DESK_TITLE
    call desk_render
    mov ax, DESK_KEYS
    xor bx, bx
    mov si, U(desk_actions)
    mov dx, DESK_TITLE
    call desk_render
    mov bx, VGA_DESK_PRESENT
    sys SYS_VGA
    test ax, ax
    jz .done
    stc
.done:
    ret

desk_blank:
    xor bx, bx
    mov si, U(empty_string)
    mov dx, DESK_NORMAL
    jmp desk_render

; AX is the row, SI the label, DX the colors. BL is an optional
; selection marker and BH requests a directory slash.
desk_render:
    push ax
    push dx
    mov di, U(desk_line)
    mov al, ' '
    mov cx, DESK_COLS
    rep stosb
    mov di, U(desk_line)
    test bl, bl
    jz .label
    mov [di], bl
    add di, 2
.label:
    cmp di, U(desk_line)+DESK_COLS
    jae .write
    lodsb
    test al, al
    jz .suffix
    stosb
    jmp .label
.suffix:
    test bh, bh
    jz .write
    mov byte [di], '/'
.write:
    pop di
    pop si
    imul si, si, VGA_WIDTH*8
    mov dx, U(desk_line)
    mov cx, DESK_COLS
    mov bx, VGA_TEXT
    sys SYS_VGA
    ret

desk_leave:
    cmp byte [U(desk_visible)], 0
    je .done
    push ax
    push bx
    mov bx, VGA_LEAVE
    sys SYS_VGA
    mov byte [U(desk_visible)], 0
    mov byte [U(desk_mouse_enabled)], 0
    pop bx
    pop ax
.done:
    ret

; Return a redraw or open action for a mouse click in a visible file row.
desk_mouse_poll:
    cmp byte [U(desk_mouse_enabled)], 0
    je .ignore
    mov bx, VGA_MOUSE_STATE
    sys SYS_VGA
    cmp ax, -1
    je .ignore
    test ax, 0x100
    jz .ignore
    shr cx, 3
    sub cx, DESK_FIRST_FILE
    jc .ignore
    cmp cx, DESK_FILE_ROWS
    jae .ignore
    mov bx, cx
    add bx, [U(browse_top)]
    cmp bx, [U(browse_count)]
    jae .ignore
    sys SYS_TICKS
    mov dx, ax
    sub ax, [U(desk_mouse_when)]
    cmp ax, 50
    ja .select
    cmp bx, [U(desk_mouse_hit)]
    jne .select
    cmp bx, [U(browse_index)]
    jne .select
    mov word [U(desk_mouse_hit)], -1
    mov ax, 2
    ret
.select:
    mov [U(desk_mouse_hit)], bx
    mov [U(desk_mouse_when)], dx
    cmp bx, [U(browse_index)]
    je .ignore
    mov [U(browse_index)], bx
    mov ax, 1
    ret
.ignore:
    xor ax, ax
    ret

desk_open_file:
    mov di, si
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    sub di, 5
    cmp di, si
    jb .edit
    cmp byte [di], '.'
    jne .edit
    mov ax, [di+1]
    or ax, 0x2020
    cmp ax, 'bm'
    jne .edit
    mov al, [di+3]
    or al, 0x20
    cmp al, 'p'
    jne .edit
    call desk_leave
    call cmd_viewbmp
    jmp .return
.edit:
    mov byte [U(desk_editing)], 1
    call cmd_edit
    mov byte [U(desk_editing)], 0
.return:
    test ax, ax
    jz browse_start.draw
    mov word [U(browse_message)], U(desk_open_error)
    jmp browse_start.draw

; Paint the view on a scroll and otherwise update just the edited row and caret.
desk_edit_refresh:
    mov bx, VGA_MOUSE_HIDE
    sys SYS_VGA
    cmp byte [U(edit_redraw)], 0
    jne .full
    mov si, [U(desk_edit_caret)]
    mov di, DESK_PAPER
    call desk_edit_cell
    cmp byte [U(edit_line_dirty)], 0
    je .status
    mov ax, [U(edit_row)]
    sub ax, [U(edit_top)]
    inc ax
    mov di, [U(edit_start)]
    mov bx, [U(edit_end)]
    sub bx, di
    call desk_edit_row
    jmp .status
.full:
    xor ax, ax
    xor bx, bx
    mov si, U(ed_path)
    mov dx, DESK_PATH
    call desk_render
    mov dx, [U(edit_top)]
    call edit_seek_row
    mov ax, 1
.row:
    push ax
    call edit_line
    pop ax
    push ax
    push si
    push cx
    call desk_edit_row
    pop cx
    pop si
    pop ax
    inc ax
    cmp ax, DESK_KEYS
    jb .row
.status:
    mov si, [U(edit_status)]
    cmp si, [U(edit_painted_status)]
    je .caret_byte
    mov [U(edit_painted_status)], si
    call desk_edit_status
.caret_byte:
    mov bx, [U(edit_position)]
    mov al, ' '
    cmp bx, [U(edit_end)]
    jae .caret
    mov al, [bx]
    call edit_display_byte
.caret:
    mov [U(desk_edit_char)], al
    mov ax, [U(edit_row)]
    sub ax, [U(edit_top)]
    inc ax
    imul si, ax, VGA_WIDTH*8
    mov ax, [U(edit_column)]
    sub ax, [U(edit_left)]
    shl ax, 3
    add si, ax
    mov [U(desk_edit_caret)], si
    mov di, DESK_CARET
    call desk_edit_cell
    mov bx, VGA_DESK_PRESENT
    sys SYS_VGA
    ret

desk_edit_row:
    push ax
    call edit_build_row
    mov si, U(ed_chunk)
    mov byte [si+bx], 0
    pop ax
    xor bx, bx
    mov dx, DESK_PAPER
    jmp desk_render

desk_edit_cell:
    mov cx, 1
    mov dx, U(desk_edit_char)
    mov bx, VGA_TEXT
    sys SYS_VGA
    ret

desk_edit_query:
    mov bx, VGA_MOUSE_HIDE
    sys SYS_VGA
    mov bx, [U(edit_query_used)]
    mov byte [U(ed_chunk)+bx], 0
    mov si, [U(edit_query_label)]
    mov di, U(desk_launch_path)
    call copy_string
    dec di
    mov si, U(ed_chunk)
    sub bx, DESK_COLS-6          ; show the end of a long query
    jbe .query_text
    add si, bx
.query_text:
    call copy_string
    mov si, U(desk_launch_path)
    call desk_edit_status
    mov bx, VGA_DESK_PRESENT
    sys SYS_VGA
    ret
desk_edit_status:
    cmp si, U(edit_keys)
    jne .draw
    mov si, U(desk_edit_keys)
.draw:
    mov ax, DESK_KEYS
    xor bx, bx
    mov dx, DESK_TITLE
    jmp desk_render

desk_edit_poll:
    cmp byte [U(desk_mouse_enabled)], 0
    je edit_wait
    mov bx, VGA_MOUSE_STATE
    sys SYS_VGA
    cmp ax, -1
    je edit_wait
    test ax, 0x100
    jz edit_wait
    shr cx, 3
    dec cx
    cmp cx, byte DESK_EDIT_ROWS
    jae edit_wait
    shr dx, 3
    add dx, [U(edit_left)]
    mov [U(edit_goal)], dx
    mov dx, cx
    add dx, [U(edit_top)]
    jmp edit_page

desk_run_file:
    call desk_leave
    say edit_clear
    mov si, U(browse_target)
    mov di, U(desk_launch_path)
    call copy_string
    mov si, U(desk_launch_path)
    mov [U(native_name)], si
    mov bx, U(empty_string)
    call run_native_path
    say desk_run_prompt
.wait:
    call readkey
    test al, al
    jnz browse_start.draw
    sys SYS_TTY_PAUSE
    jmp .wait

desk_copy_entry:
    xor bx, bx
    jmp desk_mark_entry
desk_cut_entry:
    mov bx, SPOOL_TRANSFER_MOVE
desk_mark_entry:
    cmp word [U(browse_kind)], 0
    je browse_start.wait
    mov si, U(browse_target)
    call spool_stat
    jc .import
    test ax, ax
    jnz .file
    test bx, bx
    jz desk_clip_unavailable
    mov dx, cx                 ; directory ID
.file:
    mov byte [U(desk_clip_import)], 0
    mov [U(desk_clip_mode)], bx
    mov [U(desk_clip_id)], dx
.save:
    mov di, U(desk_clip_path)
    call copy_string
    mov word [U(browse_message)], U(desk_clip_saved)
    jmp browse_start.draw
.import:
    test bx, bx
    jnz desk_clip_unavailable
    cmp word [U(browse_kind)], FS_DIR
    je desk_clip_unavailable
    mov byte [U(desk_clip_import)], 1
    mov word [U(desk_clip_mode)], 0
    jmp .save

desk_paste_entry:
    cmp byte [U(desk_clip_path)], 0
    je browse_start.wait
    mov si, U(browse_directory)
    call spool_stat
    jc desk_clip_unavailable
    test ax, ax
    jnz desk_clip_unavailable
    mov di, U(ed_path)
    call copy_string
    dec di
    push di
    mov si, U(desk_clip_path)
    mov di, si
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    dec di
    call bsd_last_slash
    mov si, di
    pop di
    path_components U(ed_path)
    jc .failed
    cmp byte [U(desk_clip_import)], 0
    jne .import
    mov di, [U(desk_clip_id)]
    mov dx, U(desk_clip_path)
    mov bx, [U(desk_clip_mode)]
    mov cx, SPOOL_TRANSFER
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .failed
    test bx, bx
    jz .copied
    mov byte [U(desk_clip_path)], 0
.copied:
    mov word [U(browse_message)], U(desk_clip_pasted)
    jmp browse_start.draw
.import:
    call desk_import_file
    jnc .copied
.failed:
    mov word [U(browse_message)], U(desk_clip_failed)
    jmp browse_start.draw

desk_clip_unavailable:
    mov word [U(browse_message)], U(desk_clip_scope)
    jmp browse_start.draw

desk_go_to:
    call desk_leave
    sys SYS_TERMSIZE
    dec ax
    mov [U(edit_width)], ax
    dec dx
    mov [U(edit_height)], dx
    mov ax, U(desk_go_label)
    mov dx, U(.apply)
    mov cx, U(browse_start.draw)
    jmp edit_query
.apply:
    test cx, cx
    jz browse_start.draw
    mov bx, cx
    mov si, U(ed_chunk)
    mov byte [si+bx], 0
    call resolve_path
    jc .missing
    call lookup_directory
    jnc browse_start.directory
.missing:
    mov word [U(browse_message)], U(desk_go_error)
    jmp browse_start.draw

; Stream a source file into an unnamed spool extent. Publish only at EOF.
desk_import_file:
    mov si, U(desk_clip_path)
    call resolve_path
    jc .done
    push si
    mov dx, U(ed_path)
    mov cx, SPOOL_STAGE_OPEN
    sys SYS_SPOOL_DIRECTORY
    pop si
    test ax, ax
    jnz .failed
    push si
    call stream_open
    pop si
    jnc .sized_stream
    call open_resolved
    jc .abort
.buffer:
    jcxz .publish
    mov bx, cx
    cmp bx, 512
    jbe .buffer_write
    mov bx, 512
.buffer_write:
    sub cx, bx
    mov dx, si
    add si, bx
    push cx
    call .write
    pop cx
    jz .buffer
    jmp .abort
.sized_stream:
    test dx, dx
    jnz .abort
.stream:
    call [U(stream_read)]
    jc .abort
    jcxz .publish
    mov dx, si
    mov bx, cx
    call .write
    jz .stream
    jmp .abort
.publish:
    mov dx, U(ed_path)
    mov cx, SPOOL_STAGE_PUBLISH
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jz .done
.abort:
    mov cx, SPOOL_STAGE_ABORT
    sys SYS_SPOOL_DIRECTORY
.failed:
    stc
.done:
    ret
.write:
    mov cx, SPOOL_STAGE_WRITE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    ret

desk_error:
    call desk_leave
    say desk_unavailable
    mov ax, 1
    ret

desk_mode db 0
desk_visible db 0
desk_editing db 0
desk_edit_caret dw 0
desk_edit_char db 0
desk_mouse_enabled db 0
desk_mouse_hit dw -1
desk_mouse_when dw 0
desk_row dw 0
desk_line equ sort_table
desk_launch_path equ desk_line+DESK_COLS
desk_clip_path equ desk_launch_path+FILE_NAME
desk_clip_mode dw 0
desk_clip_id dw 0
desk_clip_import db 0
desk_title db "286BSD Files  Ctrl-L Path  Enter Open",0
desk_motion db "Ctrl-C Copy  Ctrl-X Cut  Ctrl-V Paste",0
desk_actions db "N Rename M Mkdir C Chdir X Run Q Quit",0
desk_unavailable db "desk: requires the local color VGA console",13,10,0
desk_open_error db "Cannot open selected file",0
desk_run_prompt db 13,10,"Press a key to return to Files",13,10,0
desk_edit_keys db "Ctrl-W Save  Ctrl-X Exit  Ctrl-F Find",0
desk_clip_saved db "Selection on clipboard",0
desk_clip_pasted db "Pasted",0
desk_clip_failed db "Paste failed. Check source and name",0
desk_clip_scope db "Cut and paste use /spool",0
desk_go_label db "Path: ",0
desk_go_error db "Directory not found",0
desk_colors:
    db 0,0,0                    ; black
    db 220,231,243              ; ordinary text
    db 20,33,52                 ; file list background
    db 255,255,255              ; selected text
    db 39,87,162                ; selected file row
    db 32,52,80                 ; title and controls background
    db 141,197,236              ; current path
    db 224,229,232              ; editor paper
desk_colors_end:
