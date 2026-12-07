cmd_wc:
    mov byte [U(wc_mode)], 0
    cmp byte [si], '-'
    jne .open
    mov al, [si+1]
    cmp al, 'l'
    je .mode
    cmp al, 'w'
    je .mode
    cmp al, 'c'
    jne .open
.mode:
    cmp byte [si+2], ' '
    ja .open
    mov [U(wc_mode)], al
    add si, 2
    call skip_spaces
.open:
%ifdef CF_COMMAND_OVERLAYS
    call disk_input_operand
%endif
    push si
    mov di, U(wc_lines)
    xor ax, ax
    mov cx, 6
    rep stosw
    cmp byte [si], 0
    je .buffered
    cmp word [si], '-'
    je .buffered
    call resolve_path
    jc .buffered
    call stream_open
    jc .buffered
    xor bx, bx
.stream:
    push bx
    call [U(stream_read)]
    pop bx
    jc .error
    jcxz .done
    call .count
    jmp .stream
.buffered:
    pop si
    push si
    call open_file
    jc .error
    xor bx, bx
    call .count
    jmp .done
.count:
    add [U(wc_bytes)], cx
    adc word [U(wc_bytes)+2], 0
    jcxz .counted
.next:
    lodsb
    cmp al, 10
    jne .space
    add word [U(wc_lines)], 1
    adc word [U(wc_lines)+2], 0
.space:
    cmp al, 32
    ja .letter
    xor bx, bx
    jmp .continue
.letter:
    test bx, bx
    jnz .continue
    add word [U(wc_words)], 1
    adc word [U(wc_words)+2], 0
    inc bx
.continue:
    loop .next
.counted:
    ret
.done:
    mov di, U(wc_lines)
    mov al, [U(wc_mode)]
    test al, al
    jz .all
    cmp al, 'c'
    jne .word_mode
    mov di, U(wc_bytes)
    jmp .single
.word_mode:
    cmp al, 'w'
    jne .single
    mov di, U(wc_words)
.single:
    call .print_count
    jmp .name
.all:
    call .print_count
    call print_space
    mov di, U(wc_words)
    call .print_count
    call print_space
    mov di, U(wc_bytes)
    call .print_count
.name:
    pop si
%ifdef CF_COMMAND_OVERLAYS
    cmp si, [U(input_disk_path)]
    je .newline
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp si, [U(input_disk_path)]
    je .newline
%endif
    cmp byte [si], 0
    je .newline
    call print_space
    call print
.newline:
    say newline
    jmp ok
.error:
    pop si
    jmp file_error
.print_count:
    mov ax, [di]
    mov dx, [di+2]
    jmp print_dword

wc_mode db 0
wc_lines dd 0
wc_words dd 0
wc_bytes dd 0
