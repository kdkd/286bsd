%define CMP_NEXT 0
%define CMP_LEFT 2
%define CMP_BUFFER 4
%define CMP_STATE 6
%define CMP_FAT_LENGTH (CMP_STATE+10)
%define CMP_FAT_BLOCK (CMP_FAT_LENGTH+4)
%define CMP_CONTEXT_BYTES (CMP_STATE+cmp_fields_end-cmp_fields)
%define CMP_WORK_BYTES (2*CMP_CONTEXT_BYTES+root_buffer_bytes+512)
%define CMP_SILENT 1
%define CMP_LIST 2
%define CMP_FOUND 4

cmd_cmp:
    mov byte [U(cmp_flags)], 0
    mov al, CMP_SILENT
    cmp word [si], '-s'
%ifdef CF_COMMAND_OVERLAYS
    je .option
    cmp word [si], '-l'
    jne .paths
    mov al, CMP_LIST
.option:
    cmp byte [si+2], ' '
    ja .paths
%else
    jne .paths
    cmp byte [si+2], ' '
    jne .paths
%endif
    mov [U(cmp_flags)], al
    add si, 2
    call skip_spaces
.paths:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '--'
    jne .first_path
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
.first_path:
    call shell_path_word
    jc .usage
    mov [U(cmp_first_name)], dx
    call shell_path_word
    jc .usage
    mov [U(cmp_second_name)], dx
    call cmp_offset
    jc .usage
    mov [U(cmp_first_skip)], ax
    mov [U(cmp_first_skip)+2], dx
    call cmp_offset
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov [U(cmp_second_skip)], ax
    mov [U(cmp_second_skip)+2], dx
    mov si, [U(cmp_first_name)]
    mov ax, 1
    mov [U(cmp_byte)], ax
    mov [U(cmp_line)], ax
    dec ax
    mov [U(cmp_byte)+2], ax
    mov [U(cmp_line)+2], ax
%else
    call split_argument
    jc .usage
    mov [U(line_target)], bx
%endif
    mov bp, U(cmp_first)
    mov word [bp+CMP_BUFFER], U(cmp_first_buffer)
    call cmp_open
    jc .error
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(cmp_first_skip)]
    mov dx, [U(cmp_first_skip)+2]
    call cmp_discard
    jc .skip_failed
    mov si, [U(cmp_second_name)]
%else
    mov si, [U(line_target)]
    call skip_spaces
%endif
    mov bp, U(cmp_second)
    mov word [bp+CMP_BUFFER], U(cmp_second_buffer)
    call cmp_open
    jc .error
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(cmp_second_skip)]
    mov dx, [U(cmp_second_skip)+2]
    call cmp_discard
    jc .skip_failed
%endif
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
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(cmp_flags)], CMP_SILENT
    jne .fast
    test byte [U(cmp_flags)], CMP_LIST
    jz .common
.byte:
    cmpsb
    je .matched
    or byte [U(cmp_flags)], CMP_FOUND
    call cmp_list_difference
.matched:
    add word [U(cmp_byte)], 1
    adc word [U(cmp_byte)+2], 0
    loop .byte
    jmp .save

; Count newlines only in the matching prefix, including earlier chunks.
.common:
    mov bx, si
    mov bp, cx
    repe cmpsb
    je .record_prefix
    sub bp, cx
    dec bp
    stc
.record_prefix:
    pushf
    add [U(cmp_byte)], bp
    adc word [U(cmp_byte)+2], 0
    push di
    mov di, bx
    mov cx, bp
    mov al, 10
.line:
    jcxz .recorded
    repne scasb
    jne .recorded
    add word [U(cmp_line)], 1
    adc word [U(cmp_line)+2], 0
    jmp .line
.recorded:
    pop di
    popf
    jc .different
    jmp .save
.fast:
%endif
    repe cmpsb
    jne .different
.save:
    mov [U(cmp_first)+CMP_NEXT], si
    mov [U(cmp_second)+CMP_NEXT], di
    jmp .next
.end:
    mov ax, [U(cmp_first)+CMP_LEFT]
    or ax, [U(cmp_second)+CMP_LEFT]
%ifdef CF_COMMAND_OVERLAYS
    jnz .eof
    test byte [U(cmp_flags)], CMP_FOUND
    jnz .different_status
    jmp ok
.eof:
    mov si, [U(cmp_first_name)]
    cmp word [U(cmp_first)+CMP_LEFT], 0
    je .eof_name
    jmp .second_eof
.skip_failed:
    test ax, ax
    jnz .error
    mov si, [U(cmp_first_name)]
    cmp bp, U(cmp_first)
    je .eof_name
.second_eof:
    mov si, [U(cmp_second_name)]
.eof_name:
    test byte [U(cmp_flags)], CMP_SILENT
    jne .different_status
    push si
    say cmp_eof
    pop si
    call print
    say newline
    jmp .different_status
%else
    jz ok
%endif
.different:
    test byte [U(cmp_flags)], CMP_SILENT
    jne .different_status
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(cmp_first_name)]
    call print
    call print_space
    mov si, [U(cmp_second_name)]
    call print
    say cmp_diff_byte
    mov si, U(cmp_byte)
    call cmp_print_position
    say cmp_diff_line
    mov si, U(cmp_line)
    call cmp_print_position
    say newline
%else
    say cmp_diff
%endif
.different_status:
    mov ax, 1
    ret
.usage:
    say cmp_usage
    jmp .bad
.error:
    test byte [U(cmp_flags)], CMP_SILENT
    jne .bad
    say no_file
.bad:
    mov ax, 2
    ret

; Disk streams share the ordinary reader variables. Save each input's
; cursor separately. RAM files keep their existing contiguous spans.
cmp_open:
%ifdef CF_COMMAND_OVERLAYS
    call disk_input_operand
%endif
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
    mov di, U(cmp_first_buffer)
    cmp bp, U(cmp_first)
    je .copy_held
    add di, 512
.copy_held:
    push di
    rep movsb
    pop si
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
    dw U(spool_cookie), U(fat_cluster)
    ; The next two doublewords match CMP_FAT_LENGTH and CMP_FAT_BLOCK.
    dw U(fat_length), U(fat_length)+2
    dw U(fat_block_index), U(fat_block_index)+2
%endif
cmp_fields_end:
%ifdef CF_COMMAND_OVERLAYS
; Parse one optional offset and leave SI at the next operand.
cmp_offset:
    xor ax, ax
    cwd
    cmp byte [si], 0
    je .zero
    call shell_string_word
    jc .zero
    push si
    mov si, dx
    call .number
    jc .restore
    cmp byte [si], 0
    je .restore
    stc
.restore:
    pop si
.zero:
    ret
.number:
    cmp byte [si], '0'
    jne line_byte_count
    mov bh, 3
    mov cl, [si+1]
    or cl, 0x20
    cmp cl, 'x'
    jne .based
    add si, 2
    mov bh, 4
.based:
    push bp
    mov bp, si
    xor ax, ax
    cwd
.digit:
    mov bl, [si]
    test bl, bl
    jz .end
    sub bl, '0'
    cmp bl, 9
    jbe .radix
    mov bl, [si]
    or bl, 0x20
    sub bl, 'a'
    cmp bl, 5
    ja .invalid
    add bl, 10
.radix:
    cmp bh, 4
    je .shift
    cmp bl, 8
    jae .invalid
.shift:
    mov cl, bh
    xor ch, ch
.bit:
    shl ax, 1
    rcl dx, 1
    jc .invalid
    loop .bit
    or al, bl
    inc si
    jmp .digit
.end:
    cmp si, bp
    je .invalid
    pop bp
    clc
    ret
.invalid:
    pop bp
    stc
    ret

; Advance one input by DX:AX bytes. Carry marks EOF (AX=0) or a read error.
cmp_discard:
    mov bx, dx
    ; The FAT reader can start at the sector containing the requested byte.
    cmp word [bp+CMP_STATE], U(fat_chunk)
    jne .check
    cmp dx, [bp+CMP_FAT_LENGTH+2]
    ja .eof
    jb .fat_position
    cmp ax, [bp+CMP_FAT_LENGTH]
    ja .eof
.fat_position:
    push ax
    and ax, 0xfe00
    sub [bp+CMP_FAT_LENGTH], ax
    sbb [bp+CMP_FAT_LENGTH+2], dx
    mov cx, dx
    shl cx, 7
    shr ax, 9
    or ax, cx
    shr dx, 9
    mov [bp+CMP_FAT_BLOCK], ax
    mov [bp+CMP_FAT_BLOCK+2], dx
    pop ax
    and ax, 511
    xor bx, bx
.check:
    test ax, ax
    jnz .chunk
    test bx, bx
    jz .ready
.chunk:
    push bx
    push ax
    call cmp_fill
    pop ax
    pop bx
    jc .error
    mov cx, [bp+CMP_LEFT]
    jcxz .eof
    test bx, bx
    jnz .take
    cmp cx, ax
    jbe .take
    mov cx, ax
.take:
    add [bp+CMP_NEXT], cx
    sub [bp+CMP_LEFT], cx
    sub ax, cx
    sbb bx, 0
    jmp .check
.ready:
    clc
    ret
.eof:
    xor ax, ax
    stc
    ret
.error:
    mov ax, -1
    ret

cmp_print_position:
    mov ax, [si]
    mov dx, [si+2]
    jmp print_dword

cmp_list_difference:
    pusha
    mov al, [si-1]
    mov ah, [di-1]
    push ax
    mov si, U(cmp_byte)
    call cmp_print_position
    call print_space
    pop ax
    push ax
    call cmp_print_octal
    call print_space
    pop ax
    mov al, ah
    call cmp_print_octal
    say newline
    popa
    ret

cmp_print_octal:
    mov cx, 6
.digit:
    push ax
    shr al, cl
    and al, 7
    add al, '0'
    call print_char
    pop ax
    sub cl, 3
    jnc .digit
    ret

cmp_diff_byte db " differ: byte ",0
cmp_diff_line db ", line ",0
cmp_usage db "usage: cmp [-l | -s] FILE1 FILE2 [SKIP1 [SKIP2]]",13,10,0
cmp_eof db "cmp: EOF on ",0
cmp_first_name dw 0
cmp_second_name dw 0
cmp_first_skip dd 0
cmp_second_skip dd 0
cmp_byte dd 0
cmp_line dd 0
%endif
cmp_flags db 0
cmp_first equ cc_source
cmp_second equ cmp_first+CMP_CONTEXT_BYTES
cmp_first_buffer equ cmp_second+CMP_CONTEXT_BYTES
; A held asset replaces its own input buffer. Only the other input can
; still be streaming.
cmp_second_buffer equ cmp_first_buffer+root_buffer_bytes
