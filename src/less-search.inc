%define LESS_PATTERN_MAX 40

less_read_pattern:
    say more_erase
    mov al, '/'
    call print_char
    mov di, U(less_draft)
.key:
    call readkey
    cmp al, 13
    je .cr
    cmp al, 10
    je .done
    cmp al, 27
    je .cancel
    cmp al, 3
    je .cancel
    cmp al, 8
    je .erase
    cmp al, 127
    je .erase
    cmp al, ' '
    jb .yield
    cmp al, '~'
    ja .yield
    cmp di, U(less_draft)+LESS_PATTERN_MAX
    jae .yield
    stosb
    call print_char
    jmp .key
.erase:
    cmp di, U(less_draft)
    je .yield
    dec di
    say erased
.yield:
    sys SYS_YIELD
    jmp .key
.cr:
    mov byte [U(after_cr)], 1
.done:
    mov byte [di], 0
    cmp di, U(less_draft)
    je .previous
    mov si, U(less_draft)
    mov di, U(less_pattern)
    call copy_string
    jmp less_prefixes
.previous:
    cmp byte [U(less_pattern)], 0
    je .cancel
    clc
    ret
.cancel:
    say more_erase
    stc
    ret

; The prefix table preserves partial matches at both repeated characters
; and sector boundaries. BX is the length of the currently matched prefix.
less_prefixes:
    xor bx, bx
    mov si, 1
.next:
    mov al, [U(less_pattern)+si]
    test al, al
    jz .done
    call less_match_byte
    mov [U(less_prefix)+si], bl
    inc si
    jmp .next
.done:
    clc
    ret

less_match_byte:
    cmp al, [U(less_pattern)+bx]
    je .matched
    test bx, bx
    jz .done
    mov bl, [U(less_prefix)+bx-1]
    jmp less_match_byte
.matched:
    inc bx
.done:
    ret

less_scan:
    mov ax, [U(page_index)]
    mov [U(less_line)], ax
    mov ax, [U(page_index)+2]
    mov [U(less_line)+2], ax
.begin:
    xor bx, bx
    jcxz .chunk
.byte:
    lodsb
    cmp al, 10
    je .newline
    call less_match_byte
    cmp byte [U(less_pattern)+bx], 0
    je .found
.advance:
    loop .byte
.chunk:
    cmp byte [U(page_stream)], 0
    je .missing
    push bx
    call [U(stream_read)]
    pop bx
    jc .error
    jcxz .missing
    jmp .byte
.newline:
    xor bx, bx
    inc word [U(less_line)]
    jnz .advance
    inc word [U(less_line)+2]
    jmp .advance
.found:
    mov ax, [U(less_line)]
    mov bx, [U(less_line)+2]
    clc
    ret
.missing:
    mov al, 1
    stc
    ret
.error:
    mov al, 2
    stc
    ret

; Repeat from the line immediately below the top of the current page.
less_repeat:
    mov ax, [U(page_index)]
    mov bx, [U(page_index)+2]
    sub ax, [U(page_amount)]
    sbb bx, 0
    add ax, 1
    adc bx, 0
    mov [U(less_line)], ax
    mov [U(less_line)+2], bx
    mov [U(page_skip)], ax
    mov [U(page_skip)+2], bx
    call less_reopen
    jc less_scan.error
.skip:
    call more_skip_lines
    mov ax, [U(page_skip)]
    or ax, [U(page_skip)+2]
    jz less_scan.begin
    cmp byte [U(page_stream)], 0
    je less_scan.missing
    call [U(stream_read)]
    jc less_scan.error
    jcxz less_scan.missing
    jmp .skip

less_reopen:
    mov si, [U(page_file)]
    cmp byte [U(page_stream)], 0
    je .memory
    call stream_open
    jc .done
    xor cx, cx
.done:
    ret
.memory:
    jmp open_resolved

; Reopen the file and count lines in BX:AX, including a final partial line.
less_count_lines:
    call less_reopen
    jc .error
.ready:
    xor dx, dx
    mov [U(less_line)], dx
    mov [U(less_line)+2], dx
    xor bx, bx
    jcxz .read
.byte:
    lodsb
    mov bl, 1
    cmp al, 10
    jne .advance
    xor bl, bl
    add word [U(less_line)], 1
    adc word [U(less_line)+2], 0
.advance:
    loop .byte
.read:
    cmp byte [U(page_stream)], 0
    je .done
    push bx
    call [U(stream_read)]
    pop bx
    jc .error
    jcxz .done
    jmp .byte
.done:
    mov ax, [U(less_line)]
    add ax, bx
    mov bx, [U(less_line)+2]
    adc bx, 0
    clc
    ret
.error:
    mov al, 2
    stc
    ret

less_pattern times LESS_PATTERN_MAX+1 db 0
less_draft times LESS_PATTERN_MAX+1 db 0
less_prefix times LESS_PATTERN_MAX db 0
less_line dd 0
