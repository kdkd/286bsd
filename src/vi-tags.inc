; Use a numeric address from the current directory's tags file. The
; filename is literal and the address never passes through the editor parser.
vi_open_tag:
    call editor_interactive
    jne vi_usage_message
    add si, 2
    call skip_spaces
    call shell_path_word
    jc vi_usage_message
    jne vi_usage_message
    mov si, dx
    mov di, U(vi_tag_name)
    call copy_string
    call vi_find_tag
    jc .missing
    push ax
    call editor_resolve_path
    pop ax
    jc file_error
    call vi_start
    mov byte [U(vi_tag_open)], 1
    jmp edit_open_command.resolved
.missing:
    say vi_tag_missing
    mov ax, 1
    ret

; The editor's unused buffer holds one tag row. Keep partial rows across
; storage blocks and skip malformed or oversized rows.
%define TAG_ROW_MAX LINE_MAX
vi_tag_name equ ed_buffer+TAG_ROW_MAX+1

vi_find_tag:
    mov si, U(vi_tag_path)
    call resolve_path
    jc .bad_row
    call stream_open
    jc .small
    mov di, U(ed_buffer)
.read:
    push di
    call [U(stream_read)]
    pop di
    jc .bad_row
    jcxz .parse
    call .scan
    jc .read
    ret
.small:
    mov si, U(vi_tag_path)
    call open_file
    jc .bad_row
    mov di, U(ed_buffer)
    test cx, cx
    jz .bad_row
    call .scan
    jnc .found
    jmp short .parse
.scan:
    lodsb
    cmp al, 10
    je .newline
    test al, al
    jnz .room
    mov di, U(ed_buffer)+TAG_ROW_MAX
.room:
    cmp di, U(ed_buffer)+TAG_ROW_MAX
    jae .next
    stosb
.next:
    loop .scan
    stc
    ret
.newline:
    push si
    push cx
    call .parse
    jnc .matched
    pop cx
    pop si
    mov di, U(ed_buffer)
    jmp .next
.matched:
    add sp, 4
    clc
.found:
    ret
.parse:
    cmp di, U(ed_buffer)
    jbe .bad_row
    cmp di, U(ed_buffer)+TAG_ROW_MAX
    jae .bad_row
    cmp byte [di-1], 13
    jne .terminate
    dec di
.terminate:
    mov byte [di], 0
    mov si, U(ed_buffer)
    mov bx, U(vi_tag_name)
.name:
    lodsb
    test al, al
    jz .bad_row
    cmp al, 9
    je .separator
    cmp al, [bx]
    jne .bad_row
    inc bx
    jmp .name
.separator:
    cmp byte [bx], 0
    jne .bad_row
    mov bp, si
.path:
    lodsb
    test al, al
    jz .bad_row
    cmp al, 9
    jne .path
    mov byte [si-1], 0
    cmp byte [ds:bp], 0
    je .bad_row
    call parse_line_count.number
    jc .bad_row
    cmp byte [si], 0
    jne .bad_row
    test ax, ax
    jz .bad_row
    mov si, bp
    clc
    ret
.bad_row:
    stc
    ret

vi_tag_open db 0
vi_tag_path db "tags",0
vi_tag_missing db "vi: no matching numeric tag",13,10,0
