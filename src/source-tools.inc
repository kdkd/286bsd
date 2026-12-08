%macro srcmount_code 0
cmd_srcmount:
    sys SYS_SRC_MOUNT
    cmp ax, -1
    je .missing
    push ax
    say src_mounted
    pop ax
    call print_number
    say src_entries
    jmp ok
.missing:
    say src_error
    mov ax, 1
    ret

src_mounted db "Mounted read-only /usr/src overlay, ",0
src_entries db " entries",13,10,0
src_error db "srcmount: no usable DOS source or marked disk",13,10,0
%endmacro
%ifndef CF_COMMAND_OVERLAYS
srcmount_code
%endif

; SI is an absolute path. Return the cached record in the shell buffer and
; its ordinal in BX. Shell callers can choose listing or streaming reads.
source_find:
    mov bx, SRC_LOOKUP

source_entry:
    mov dx, U(src_record)
    sys SYS_SRC_ENTRY
    cmp ax, -1
    je .missing
    clc
    ret
.missing:
    stc
    ret

; Copy a file into ES:DI with capacity CX. Return the end in DI and size in
; CX. On error CF is set, with ZF clear when the file exceeds capacity.
read_small_file:
    push si
    push di
    push cx
    call open_file
    pop ax
    pop di
    jc .disk
    add sp, 2
    cmp cx, ax
    ja .bad
    push cx
    rep movsb
    jmp .done
.disk:
    pop si
    push di
    push ax
    call resolve_path
    jc .bad_path
    call stream_open
    jc .bad_path
    pop dx
    pop di
    xor ax, ax
.read:
    push ax
    push di
    push dx
    call [U(stream_read)]
    pop dx
    pop di
    pop ax
    jc .read_error
    jcxz .stream_done
    sub dx, cx
    jb .bad
    add ax, cx
    rep movsb
    jmp .read
.stream_done:
    mov cx, ax
    clc
    ret
.done:
    pop cx
    clc
    ret
.bad_path:
    add sp, 4
.read_error:
    xor cx, cx
.bad:
    stc
    ret

source_ls:
    xor bx, bx
.next:
    call source_entry
    jc .done
    xor dx, dx
    mov dl, [U(src_record)]
    mov si, U(src_record)+1
    mov cx, [U(src_record)+SRC_LENGTH]
    call ls_child
    inc bx
    jmp .next
.done:
    jmp ok

stream_cat:
    mov byte [U(src_paged)], 0
    mov word [U(src_lines)], 0
    jmp source_stream

stream_head:
    mov byte [U(src_paged)], 0
    mov ax, [U(line_limit)]
    test ax, ax
    jz ok
    mov [U(src_lines)], ax
    jmp source_stream

stream_more:
    mov byte [U(src_paged)], 1
    mov ax, [U(page_left)]
    mov [U(src_lines)], ax
    jmp source_stream

; Initialize a reader from a canonical pathname. On AT CF, DX:CX is length.
stream_open:
%ifdef CF_COMMAND_OVERLAYS
    cmp si, U(pipe_disk_name)
    je .pipe
%endif
%ifdef CF_ROOT
    call spool_stat
    jnc spool_stream_open
    call fat_stat
    jnc fat_stream_open
%endif
%ifdef CF_COMMAND_OVERLAYS
    call lookup_system
    jc .source
    cmp word [di], SYSTEM_FILE_TAG
    jb .source
    mov bx, [di+SYSTEM_FILE_KEY]
    or bh, SRC_ROOT_HANDLE >> 8
    mov cx, [di+SYSTEM_FILE_LENGTH]
    jmp .prepare
.source:
%endif
    call source_find
    jc .missing
    cmp byte [U(src_record)], FS_SOURCE
    jne .missing
%ifdef CF_EXTENDED_IO
    mov cx, [U(src_record)+SRC_LENGTH]
%endif
.prepare:
    mov [U(src_handle)], bx
    mov word [U(src_offset)], 0
    mov word [U(stream_read)], U(source_chunk)
%ifdef CF_EXTENDED_IO
    xor dx, dx
%else
    clc
%endif
    ret
.missing:
    stc
    ret
%ifdef CF_COMMAND_OVERLAYS
.pipe:
    xor bx, bx
    mov [U(src_handle)], bx
    mov [U(src_offset)], bx
    mov word [U(stream_read)], U(spool_chunk)
    mov cx, [U(pipe_length)]
    xor dx, dx
    ret
%endif

source_chunk:
    mov bx, [U(src_handle)]
    mov si, [U(src_offset)]
    mov cx, KERNEL_COPY_LIMIT
    mov dx, U(root_buffer_a)
    sys SYS_SRC_READ
    cmp ax, -1
    je .error
    add [U(src_offset)], ax
    mov cx, ax
    mov si, U(root_buffer_a)
    clc
    ret
.error:
    stc
    ret

; A chunk reader returns SI/CX, carry on I/O failure and CX zero at EOF.
source_stream:
    call [U(stream_read)]
    jc file_error
    jcxz .eof
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(src_paged)], 0
    je .chunk
    call more_skip_lines
    jcxz source_stream
%endif
.chunk:
    mov dx, si
    cmp word [U(src_lines)], 0
    je .emit
.scan:
    lodsb
    dec cx
    cmp al, 10
    jne .continue
    dec word [U(src_lines)]
    jz .last
.continue:
    jcxz .length
    jmp .scan
.length:
    mov cx, si
    sub cx, dx
.emit:
    call write_span
    jmp source_stream
.last:
    push cx
    push si
    mov cx, si
    sub cx, dx
    call write_span
    pop si
    pop cx
    cmp byte [U(src_paged)], 0
    je ok
    jcxz .preload
.pause:
    call more_pause
    jc ok
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(page_back)], 0
    jne more_interactive.reload
%endif
    mov ax, [U(page_left)]
    mov [U(src_lines)], ax
    jmp .chunk
.preload:
    call [U(stream_read)]
    jc file_error
    jcxz .eof
    jmp .pause
.eof:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(src_paged)], 0
    je ok
    mov ax, [U(src_lines)]
    jmp more_finish
%endif
    jmp ok

stream_state:
src_handle dw 0
src_offset dw 0
stream_read dw 0
%ifdef CF_COMMAND_OVERLAYS
spool_cookie dw 0
fat_cluster dw 0
fat_length dd 0
fat_block_index dd 0
stream_state_end:
%define STREAM_STATE_WORDS ((stream_state_end-stream_state)/2)
%endif
src_lines dw 0
src_paged db 0
