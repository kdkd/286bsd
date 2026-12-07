%define CMP_NEXT 0
%define CMP_LEFT 2
%define CMP_BUFFER 4
%define CMP_STATE 6
%define CMP_CONTEXT_BYTES (CMP_STATE+cmp_fields_end-cmp_fields)
%define CMP_HELD_OFFSET (2*CMP_CONTEXT_BYTES+1024)

cmd_cmp:
    mov byte [U(cmp_quiet)], 0
    cmp word [si], '-s'
    jne .paths
    cmp byte [si+2], ' '
    jne .paths
    inc byte [U(cmp_quiet)]
    add si, 2
    call skip_spaces
.paths:
    call split_argument
    jc .usage
    mov [U(line_target)], bx
    mov bp, U(cmp_first)
    mov word [bp+CMP_BUFFER], U(cmp_first_buffer)
    call cmp_open
    jc .error
    mov si, [U(line_target)]
    call skip_spaces
    mov bp, U(cmp_second)
    mov word [bp+CMP_BUFFER], U(cmp_second_buffer)
    call cmp_open
    jc .error
.next:
    mov bp, U(cmp_first)
    call cmp_fill
    jc .error
    mov bp, U(cmp_second)
    call cmp_fill
    jc .error
    mov cx, [U(cmp_first)+CMP_LEFT]
    cmp cx, [U(cmp_second)+CMP_LEFT]
    jbe .count
    mov cx, [U(cmp_second)+CMP_LEFT]
.count:
    jcxz .end
    sub [U(cmp_first)+CMP_LEFT], cx
    sub [U(cmp_second)+CMP_LEFT], cx
    mov si, [U(cmp_first)+CMP_NEXT]
    mov di, [U(cmp_second)+CMP_NEXT]
    repe cmpsb
    jne .different
    mov [U(cmp_first)+CMP_NEXT], si
    mov [U(cmp_second)+CMP_NEXT], di
    jmp .next
.end:
    mov ax, [U(cmp_first)+CMP_LEFT]
    or ax, [U(cmp_second)+CMP_LEFT]
    jz ok
.different:
    cmp byte [U(cmp_quiet)], 0
    jne .different_status
    say cmp_diff
.different_status:
    mov ax, 1
    ret
.usage:
    say cmp_usage
    jmp .bad
.error:
    cmp byte [U(cmp_quiet)], 0
    jne .bad
    say no_file
.bad:
    mov ax, 2
    ret

; Disk streams share the ordinary reader variables. Save each input's
; cursor separately. RAM files keep their existing contiguous spans.
cmp_open:
    push si
    cmp word [si], '-'
    je .memory
    call resolve_path
    jc .memory
    call stream_open
    jc .memory
    pop si
    mov word [bp+CMP_LEFT], 0
    call cmp_save
    clc
    ret
.memory:
    pop si
    call open_file
    jc .done
    mov word [bp+CMP_STATE], 0
    mov [bp+CMP_LEFT], cx
    cmp si, U(root_buffer_a)
    jne .pointer
    cmp bp, U(cmp_second)
    jne .hold
    cmp word [U(cmp_first)+CMP_STATE], 0
    je .pointer
.hold:
    mov di, U(cmp_held)
    rep movsb
    mov si, U(cmp_held)
.pointer:
    mov [bp+CMP_NEXT], si
    clc
.done:
    ret

cmp_fill:
    cmp word [bp+CMP_LEFT], 0
    jne .ready
    cmp word [bp+CMP_STATE], 0
    je .ready
    lea si, [bp+CMP_STATE]
    mov di, U(cmp_fields)
    mov cx, (cmp_fields_end-cmp_fields)/2
.load:
    lodsw
    mov bx, [di]
    mov [bx], ax
    add di, 2
    loop .load
    call [U(stream_read)]
    jc .done
    mov [bp+CMP_LEFT], cx
    push si
    push cx
    call cmp_save
    pop cx
    pop si
    mov di, [bp+CMP_BUFFER]
    mov [bp+CMP_NEXT], di
    rep movsb
.ready:
    clc
.done:
    ret

cmp_save:
    lea di, [bp+CMP_STATE]
    mov si, U(cmp_fields)
    mov cx, (cmp_fields_end-cmp_fields)/2
.word:
    lodsw
    mov bx, ax
    mov ax, [bx]
    stosw
    loop .word
    ret

cmp_fields dw U(stream_read), U(src_handle), U(src_offset)
%ifdef CF_ROOT
    dw U(spool_cookie), U(fat_cluster), U(fat_length), U(fat_length)+2
    dw U(fat_block_index), U(fat_block_index)+2
%endif
cmp_fields_end:
cmp_quiet db 0
cmp_first equ cc_source
cmp_second equ cmp_first+CMP_CONTEXT_BYTES
cmp_first_buffer equ cmp_second+CMP_CONTEXT_BYTES
cmp_second_buffer equ cmp_first_buffer+512
cmp_held equ cc_source+CMP_HELD_OFFSET
