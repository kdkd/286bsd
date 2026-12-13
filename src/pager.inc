%ifdef CF_COMMAND_OVERLAYS
%define LESS_CASE_SMART 1
%define LESS_CASE_ALWAYS 2
%endif

more_interactive:
    call more_setup
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(page_numbered)], 0
    mov byte [U(page_quit_short)], 0
    mov byte [U(less_case)], 0
.option:
    cmp byte [U(page_less)], 0
    je .start_line
    mov ax, [si]
    cmp al, '-'
    jne .start_line
    cmp byte [si+2], ' '
    ja .start_line
    cmp ah, 'N'
    je .numbered
    cmp ah, 'F'
    je .quit_short
    cmp ah, 'i'
    je .smart_case
    cmp ah, 'I'
    jne .start_line
    mov byte [U(less_case)], LESS_CASE_ALWAYS
    jmp short .next_option
.smart_case:
    mov byte [U(less_case)], LESS_CASE_SMART
    jmp short .next_option
.numbered:
    mov byte [U(page_numbered)], 1
    jmp short .next_option
.quit_short:
    mov byte [U(page_quit_short)], 1
.next_option:
    add si, 2
    call skip_spaces
    jmp .option
.start_line:
    cmp byte [si], '+'
    jne .file
    mov al, [si+1]
    sub al, '0'
    cmp al, 9
    ja .file
    inc si
    call parse_line_count.number
    jc .usage
    test ax, ax
    jz .usage
    dec ax
    mov [U(page_skip)], ax
    mov [U(page_index)], ax
    call skip_spaces
    jmp .option
.file:
    call disk_input_operand
    cmp byte [U(pipe_input_active)], 0
    jne cmd_cat
    cmp word [U(pipe_stage)], 0
    jne cmd_cat
    cmp word [U(redirect_path)], 0
    jne cmd_cat
    call shell_path_operand
    jc file_error
    cmp byte [si], 0
    je .usage
    call resolve_path
    jc file_error
    mov [U(page_file)], si
    mov byte [U(page_stream)], 0
    cmp si, U(pipe_disk_name)
    je .reload
    cmp si, U(descriptor_input_name)
    je .reload
    mov di, U(ed_path)
    call copy_string
    mov word [U(page_file)], U(ed_path)
.reload:
    mov ax, [U(page_index)]
    mov dx, [U(page_index)+2]
    add ax, 1
    adc dx, 0
    mov [U(page_line)], ax
    mov [U(page_line)+2], dx
    mov si, [U(page_file)]
    cmp si, U(descriptor_input_name)
    jne .try_memory
    cmp byte [U(page_stream)], 0
    je .open_stream
    call pager_reopen_stream
    jmp .opened
.try_memory:
    call open_resolved
    jnc .memory
    mov si, [U(page_file)]
%else
    push si
    call open_file
    jnc .memory
    pop si
    call resolve_path
    jc file_error
%endif
%ifdef CF_COMMAND_OVERLAYS
.open_stream:
%endif
    call stream_open
%ifdef CF_COMMAND_OVERLAYS
.opened:
%endif
    jc file_error
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(page_stream)], 1
    cmp byte [U(page_numbered)], 0
    jne less_numbered_stream
%endif
    jmp stream_more
.memory:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(page_stream)], 0
    call more_skip_lines
%else
    add sp, 2
%endif
.line:
    call next_text_line
%ifdef CF_COMMAND_OVERLAYS
    jc .eof
    cmp byte [U(page_numbered)], 0
    je .emit
    call less_line_prefix
.emit:
    call emit_text_line
    dec word [U(page_left)]
    test cx, cx
    jz .eof
    cmp word [U(page_left)], 0
    jnz .line
%else
    jc ok
    call emit_text_line
    test cx, cx
    jz ok
    dec word [U(page_left)]
    jnz .line
%endif
    call more_pause
    jc ok
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(page_back)], 0
    jne .reload
%endif
    jmp .line
%ifdef CF_COMMAND_OVERLAYS
.eof:
    mov ax, [U(page_left)]
    jmp more_finish
.usage:
    say page_usage
    mov ax, 2
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
less_line_prefix:
    pusha
    mov ax, [U(page_line)]
    mov dx, [U(page_line)+2]
    add word [U(page_line)], 1
    adc word [U(page_line)+2], 0
    mov cx, 7
    call pager_dword_field
    call print_space
    popa
    ret

; The numbered view emits one prefix per logical line, even when a
; line spans several disk reads.
less_numbered_stream:
    mov byte [U(page_line_pending)], 1
.read:
    call [U(stream_read)]
    jc file_error
    jcxz .eof
    call more_skip_lines
    jcxz .read
.chunk:
    cmp byte [U(page_line_pending)], 0
    je .start
    call less_line_prefix
    mov byte [U(page_line_pending)], 0
.start:
    mov dx, si
.byte:
    lodsb
    dec cx
    cmp al, 10
    je .newline
    jcxz .partial
    jmp .byte
.partial:
    call .write
    jmp .read
.newline:
    call .write
    mov byte [U(page_line_pending)], 1
    dec word [U(page_left)]
    jz .end_page
    jcxz .read
    jmp .chunk
.end_page:
    jcxz .preload
.pause:
    call more_pause
    jc ok
    cmp byte [U(page_back)], 0
    jne more_interactive.reload
    jmp .chunk
.preload:
    call [U(stream_read)]
    jc file_error
    jcxz .eof
    jmp .pause
.eof:
    mov ax, [U(page_left)]
    cmp byte [U(page_line_pending)], 0
    jne more_finish
    dec ax
    jmp more_finish
.write:
    push cx
    push si
    mov cx, si
    sub cx, dx
    call write_span
    pop si
    pop cx
    ret
%endif

more_setup:
    sys SYS_TERMSIZE
    cmp dx, 3
    jae .height
    mov dx, 3
.height:
    sub dx, 2
    mov [U(page_rows)], dx
    mov [U(page_left)], dx
%ifdef CF_COMMAND_OVERLAYS
    mov [U(page_amount)], dx
    mov word [U(page_index)], 0
    mov word [U(page_index)+2], 0
    mov word [U(page_skip)], 0
    mov word [U(page_skip)+2], 0
    mov word [U(page_screen_lines)], 0
    mov byte [U(page_eof)], 0
    mov byte [U(page_missed)], 0
%endif
    ret

more_pause:
    push si
    push cx
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(page_quit_short)], 0
    mov ax, [U(page_amount)]
    add [U(page_index)], ax
    adc word [U(page_index)+2], 0
    mov byte [U(page_back)], 0
    cmp byte [U(page_less)], 0
    je .more
    mov ax, [U(page_screen_lines)]
    add ax, [U(page_amount)]
    cmp ax, [U(page_rows)]
    jbe .screen_ready
    mov ax, [U(page_rows)]
.screen_ready:
    mov [U(page_screen_lines)], ax
.less:
    xor al, al
    xchg al, [U(page_missed)]
    test al, al
    je .less_prompt
    mov si, less_miss_msg
    cmp al, 1
    je .search_status
    mov si, less_read_error
.search_status:
    call print
.less_prompt:
    mov si, less_status
    cmp byte [U(page_eof)], 0
    je .status
    mov si, less_end
.status:
    call print
    jmp .key
.more:
%endif
    say more_status
.key:
    call readkey
    test al, al
    jz .yield
    cmp byte [U(after_cr)], 0
    je .command
    mov byte [U(after_cr)], 0
    cmp al, 10
    je .key
.command:
    cmp al, 'q'
    je .quit
    cmp al, 3
    je .quit
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 'b'
    je .back
    cmp byte [U(page_less)], 0
    je .forward
    cmp al, KEY_UP
    je .up
    cmp al, 'k'
    je .up
    cmp al, 'u'
    je .half_back
    cmp al, 21
    je .half_back
    cmp al, KEY_PAGE_UP
    je .back
    cmp al, 'g'
    je .start
    cmp al, KEY_HOME
    je .start
    cmp al, 'G'
    je .last_page
    cmp al, KEY_END
    je .last_page
    cmp al, '/'
    je .search
    cmp al, '?'
    je .search
    cmp al, 'n'
    je .repeat_search
    cmp al, 'N'
    je .repeat_search
    cmp byte [U(page_eof)], 0
    jne .yield
    cmp al, KEY_DOWN
    je .one
    cmp al, 'j'
    je .one
    cmp al, 'd'
    je .half_forward
    cmp al, 4
    je .half_forward
    cmp al, KEY_PAGE_DOWN
    je .page
    cmp al, 'f'
    je .page
.forward:
%endif
    mov dx, 1
    cmp al, 13
    je .carriage
    cmp al, 10
    je .next
    cmp al, ' '
    je .page
.yield:
%ifdef CF_COMMAND_OVERLAYS
    sys SYS_TTY_PAUSE
%else
    sys SYS_YIELD
%endif
    jmp .key
.carriage:
    mov byte [U(after_cr)], 1
    jmp .next
.page:
    mov dx, [U(page_rows)]
    jmp .next
%ifdef CF_COMMAND_OVERLAYS
.half_forward:
    call less_half_rows
    mov dx, ax
    jmp .next
.one:
    mov dx, 1
%endif
.next:
    mov [U(page_left)], dx
%ifdef CF_COMMAND_OVERLAYS
    mov [U(page_amount)], dx
    cmp byte [U(page_less)], 0
    je .erase
    cmp dx, [U(page_rows)]
    jne .erase
    mov word [U(page_screen_lines)], 0
    say less_clear
    jmp .resume
.erase:
%endif
    say more_erase
.resume:
    pop cx
    pop si
    clc
    ret
.quit:
    say more_erase
    pop cx
    pop si
    stc
    ret
%ifdef CF_COMMAND_OVERLAYS
.back:
    mov cx, [U(page_rows)]
    cmp byte [U(page_less)], 0
    jne .retreat
    shl cx, 1
    jmp .rewind
.up:
    mov cx, 1
    jmp .retreat
.half_back:
    call less_half_rows
    mov cx, ax
.retreat:
    call less_page_top
    jmp short .rewind_by
.rewind:
    mov ax, [U(page_index)]
    mov bx, [U(page_index)+2]
.rewind_by:
    sub ax, cx
    sbb bx, 0
    jnc .position
.start:
    xor ax, ax
    xor bx, bx
.position:
    mov [U(page_index)], ax
    mov [U(page_index)+2], bx
    mov [U(page_skip)], ax
    mov [U(page_skip)+2], bx
    mov byte [U(page_back)], 1
    mov byte [U(page_eof)], 0
    jmp .page

.search:
    push ax
    call less_read_pattern
    pop dx
    jc .less
    mov byte [U(less_direction)], 0
    cmp dl, '?'
    je .backward_pattern
    ; Search the unused bytes of this chunk before asking for another.
    mov bx, sp
    mov cx, [ss:bx]
    mov si, [ss:bx+2]
    call less_scan
    jmp .search_result
.backward_pattern:
    mov byte [U(less_direction)], 0x20
    jmp .reverse_search
.repeat_search:
    cmp byte [U(less_pattern)], 0
    je .key
    xor al, [U(less_direction)]
    test al, 0x20
    jz .reverse_search
    call less_repeat
    jmp .search_result
.reverse_search:
    call less_reverse
.search_result:
    jnc .position
.read_failure:
    mov [U(page_missed)], al
    xor cx, cx
    jmp .retreat

.last_page:
    call less_count_lines
    jc .read_failure
    sub ax, [U(page_rows)]
    sbb bx, 0
    jc .start
    jmp .position

; The file can end partway through a screen or exactly on its last row.
more_finish:
    cmp byte [U(page_less)], 0
    je ok
    cmp byte [U(page_quit_short)], 0
    je .end_prompt
    cmp word [U(page_index)], 0
    jne .end_prompt
    cmp word [U(page_index)+2], 0
    je ok
.end_prompt:
    sub [U(page_amount)], ax
    mov byte [U(page_eof)], 1
    call more_pause
    jc ok
    jmp more_interactive.reload

%include "less-search.inc"

less_half_rows:
    mov ax, [U(page_rows)]
    shr ax, 1
    jnz .done
    inc ax
.done:
    ret

; FAT chains are read forward. Count once, then skip to the last N lines.
tail_fat:
    cmp word [U(line_limit)], 0
    je ok
    mov [U(page_file)], si
    mov byte [U(page_stream)], 1
    xor cx, cx
    call less_count_lines.ready
    jc file_error
    sub ax, [U(line_limit)]
    sbb bx, 0
    jnc .position
    xor ax, ax
    xor bx, bx
.position:
    mov [U(page_skip)], ax
    mov [U(page_skip)+2], bx
    mov si, [U(page_file)]
    call pager_reopen_stream
    jc file_error
.read:
    call [U(stream_read)]
    jc file_error
    test cx, cx
    jz ok
    call more_skip_lines
    jcxz .read
    mov dx, si
    call write_span
    jmp stream_cat

pager_reopen_stream:
    cmp si, U(descriptor_input_name)
    jne .open
    xor cx, cx
    xor dx, dx
    call descriptor_seek_relative
    jc .done
.open:
    jmp stream_open
.done:
    ret

; Reopening preserves the bounded streaming buffer, including for FAT.
more_skip_lines:
    mov ax, [U(page_skip)]
    or ax, [U(page_skip)+2]
    jz .done
    jcxz .done
.byte:
    lodsb
    cmp al, 10
    jne .next
    sub word [U(page_skip)], 1
    sbb word [U(page_skip)+2], 0
    mov ax, [U(page_skip)]
    or ax, [U(page_skip)+2]
    jnz .next
    dec cx
    ret
.next:
    loop .byte
.done:
    ret
%endif

%macro pager_data 0
%ifdef CF_COMMAND_OVERLAYS
more_status db 27,"[7m--More-- (space, Enter, b, q)",27,"[0m",0
less_status db ":",0
less_end db 27,"[7m(END)",27,"[0m",0
less_clear db 27,"[H",27,"[J",0
less_miss_msg db "Pattern not found",13,10,0
less_read_error db "less: read error",13,10,0
page_usage db "usage: more [+LINE] FILE or less [-F] [-N] [-i | -I] [+LINE] FILE",13,10,0
page_file dw 0
page_line dd 0
page_index dd 0
page_skip dd 0
page_amount dw 0
page_screen_lines dw 0
page_back db 0
page_eof db 0
page_stream db 0
page_missed db 0
page_numbered db 0
page_quit_short db 0
page_line_pending db 0
%else
more_status db 27,"[7m--More-- (space, Enter, q)",27,"[0m",0
%endif
more_erase db 13,27,"[K",0
page_rows dw 0
page_left dw 0
%endmacro
