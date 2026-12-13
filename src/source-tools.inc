%include "source-mount.inc"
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
%ifdef CF_COMMAND_OVERLAYS
    push bp
    xor bp, bp
    mov bx, SRC_INDEX_COUNT
    call source_entry
    jc .linear
    test ax, ax
    jz .linear
    mov si, U(path_buf)
    mov di, si
.length:
    inc di
    cmp byte [di], 0
    jne .length
    mov dx, di
    sub dx, si
    call source_children_start
    jc .linear
    inc bp
    jmp .next
.linear:
%endif
    xor bx, bx
.next:
    call source_entry
    jc .done
    mov si, U(src_record)+1
%ifdef CF_COMMAND_OVERLAYS
    test bp, bp
    jz .entry
    push si
    mov di, U(path_buf)
    call match_child
    pop si
    jc .done
.entry:
%endif
    xor dx, dx
    mov dl, [U(src_record)]
    mov cx, [U(src_record)+SRC_LENGTH]
    call ls_child
    inc bx
    jmp .next
.done:
%ifdef CF_COMMAND_OVERLAYS
    pop bp
%endif
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
; Find the first sorted record at or after path + '/'. SI and DX give
; the path and its length, and AX contains the record count.
source_children_start:
    push bp
    push si
    push dx
    mov bp, sp
    xor dx, dx
    mov cx, ax
.search:
    cmp dx, cx
    jae .found
    mov bx, dx
    add bx, cx
    shr bx, 1
    push dx
    push cx
    call source_entry
    jc .error
    mov si, U(src_record)+1
    mov di, [bp+2]
    mov cx, [bp]
    repe cmpsb
    jne .compared
    cmp word [bp], 1
    je .compared
    cmp byte [si], '/'
.compared:
    pop cx
    pop dx
    jae .lower
    lea dx, [bx+1]
    jmp .search
.lower:
    mov cx, bx
    jmp .search
.found:
    mov bx, cx
    clc
.done:
    mov sp, bp
    pop dx
    pop si
    pop bp
    ret
.error:
    stc
    jmp .done
%endif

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
    cmp si, U(descriptor_input_name)
    je .descriptor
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
    call system_file_key
    xor dx, dx
    sys SYS_ROOT_READ
    or bh, SRC_ROOT_HANDLE >> 8
    mov cx, ax
    jmp .prepare
.source:
%endif
    call source_find
    jc .missing
    cmp byte [U(src_record)], FS_SOURCE
%ifdef CF_COMMAND_OVERLAYS
    je .source_file
    cmp byte [U(src_record)], FS_EXECUTABLE
%endif
    jne .missing
%ifdef CF_COMMAND_OVERLAYS
.source_file:
%endif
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
.descriptor:
    mov bx, [U(input_redirect_path)]
    mov [U(src_handle)], bx
    mov dx, U(root_buffer_a)
    sys SYS_FSTAT
    test ax, ax
    js .missing
    mov al, [U(root_buffer_a)+1]
    and al, ST_TYPE_MASK >> 8
    cmp al, ST_TYPE_FILE >> 8
    jne .missing
    xor ax, ax
    mov [U(descriptor_stream_base)], ax
    mov [U(descriptor_stream_base)+2], ax
    mov dx, U(descriptor_stream_base)
    mov cx, SEEK_CUR
    sys SYS_LSEEK32
    test ax, ax
    js .missing
    mov cx, [U(root_buffer_a)+2]
    mov dx, [U(root_buffer_a)+4]
    mov word [U(stream_read)], U(descriptor_chunk)
    sub cx, [U(descriptor_stream_base)]
    sbb dx, [U(descriptor_stream_base)+2]
    jnc .descriptor_ready
    xor cx, cx
    xor dx, dx
.descriptor_ready:
    ret

; Reposition the open description DX:CX bytes from its original offset.
descriptor_seek_relative:
    add cx, [U(descriptor_stream_base)]
    adc dx, [U(descriptor_stream_base)+2]
    xor ax, ax
    jmp descriptor_seek
; Return read-ahead bytes to the inherited input descriptor.
descriptor_unread:
    neg cx
    sbb dx, dx
    mov ax, SEEK_CUR
descriptor_seek:
    mov [U(root_buffer_a)], cx
    mov [U(root_buffer_a)+2], dx
    mov bx, [U(src_handle)]
    mov dx, U(root_buffer_a)
    mov cx, ax
    sys SYS_LSEEK32
    cmp ax, 1
    cmc
    ret

descriptor_stream_base dd 0

descriptor_chunk:
    mov bx, [U(src_handle)]
    mov dx, U(root_buffer_a)
    mov cx, KERNEL_COPY_LIMIT
    sys SYS_FD_READ
    jmp source_chunk.result
%endif

source_chunk:
    mov bx, [U(src_handle)]
    mov si, [U(src_offset)]
    mov cx, KERNEL_COPY_LIMIT
    mov dx, U(root_buffer_a)
    sys SYS_SRC_READ
.result:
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
    jc .read_error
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
.read_error:
    jmp file_error
.last:
    push cx
    push si
    mov cx, si
    sub cx, dx
    call write_span
    pop si
    pop cx
    cmp byte [U(src_paged)], 0
%ifdef CF_COMMAND_OVERLAYS
    je .finished_head
%else
    je .done
%endif
    jcxz .preload
.pause:
    call more_pause
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(page_back)], 0
    jne more_interactive.reload
%endif
    mov ax, [U(page_left)]
    mov [U(src_lines)], ax
    jmp .chunk
%ifdef CF_COMMAND_OVERLAYS
.finished_head:
    cmp word [U(stream_read)], U(descriptor_chunk)
    jne .done
    call descriptor_unread
    jc .read_error
.done:
    jmp ok
%endif
.preload:
    call [U(stream_read)]
    jc .read_error
    jcxz .eof
    jmp .pause
.eof:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(src_paged)], 0
    je .done
    mov ax, [U(src_lines)]
    jmp more_finish
%else
.done:
    jmp ok
%endif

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
%define STREAM_READER_OFFSET (stream_read-stream_state)
%endif
src_lines dw 0
src_paged db 0
