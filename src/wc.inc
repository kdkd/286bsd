%ifdef CF_COMMAND_OVERLAYS
%define WC_SUM_COUNTS 3
%define WC_COUNTS (WC_SUM_COUNTS+1)

cmd_wc:
    mov byte [U(wc_flags)], 0
    mov byte [U(wc_failed)], 0
    mov byte [U(wc_stdin_seen)], 0
    mov word [U(wc_files)], 0
    mov di, U(wc_totals)
    xor ax, ax
    mov cx, 2*WC_COUNTS
    rep stosw
.option:
    cmp byte [si], '-'
    jne .operands
    cmp byte [si+1], ' '
    jbe .operands
    inc si
    cmp byte [si], '-'
    jne .flag
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    jmp .operands
.flag:
    lodsb
    cmp al, ' '
    jbe .next_option
    cmp al, 'm'
    jne .find_flag
    mov al, 'c'
.find_flag:
    mov bx, U(wc_options)
    mov dl, 1
.match:
    cmp al, [bx]
    je .set
    inc bx
    shl dl, 1
    cmp byte [bx], 0
    jne .match
    jmp .usage
.set:
    or [U(wc_flags)], dl
    jmp .flag
.next_option:
    test al, al
    jnz .space
    dec si
.space:
    call skip_spaces
    jmp .option
.operands:
    cmp byte [U(wc_flags)], 0
    jne .first
    mov byte [U(wc_flags)], 7
.first:
    cmp byte [si], 0
    je .single
    cmp byte [si], '"'
    je .words
    cmp byte [si], 39
    je .words
    ; Keep accepting an existing unquoted filename with spaces.
    push si
    call file_kind
    pop si
    jnc .single
.words:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call wc_operand
    pop si
    cmp byte [si], 0
    jne .words
    cmp word [U(wc_files)], 1
    jbe .status
    mov si, U(wc_total_name)
    mov di, U(wc_totals)
    call wc_print_counts
    jmp .status
.single:
    call wc_operand
.status:
    xor ax, ax
    mov al, [U(wc_failed)]
    ret
.usage:
    say wc_usage
    mov ax, 2
    ret

wc_operand:
    inc word [U(wc_files)]
    push si
    cmp byte [si], 0
    je .stdin
    cmp word [si], '-'
    jne .open
.stdin:
    cmp byte [U(wc_stdin_seen)], 0
    jne .empty
    inc byte [U(wc_stdin_seen)]
.open:
    call disk_input_operand
    call wc_read_file
    jc .error
    jmp .total
.empty:
    call wc_clear_counts
.total:
    mov si, U(wc_lines)
    mov di, U(wc_totals)
    mov cx, WC_SUM_COUNTS
.add:
    lodsw
    add [di], ax
    lodsw
    adc [di+2], ax
    add di, 4
    loop .add
    lodsw
    mov dx, [si]
    call wc_update_max
    pop si
    mov di, U(wc_lines)
    jmp wc_print_counts
.error:
    pop si
    mov byte [U(wc_failed)], 1
    jmp file_error

wc_print_counts:
    push si
    mov bl, [U(wc_flags)]
    xor bh, bh
.field:
    shr bl, 1
    jnc .advance
    push bx
    push di
    test bh, bh
    jz .count
    call print_space
.count:
    call wc_print_count
    pop di
    pop bx
    inc bh
.advance:
    add di, 4
    test bl, bl
    jnz .field
    pop si
    jmp wc_print_filename

wc_options db "lwcL",0
wc_total_name db "total",0
wc_usage db "usage: wc [-Lclmw] [FILE ...]",13,10,0
wc_flags db 0
wc_failed db 0
wc_stdin_seen db 0
wc_files dw 0
wc_totals equ cc_source+FILE_CAPACITY+1
%else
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
    push si
    call wc_read_file
    jc .error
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
    call wc_print_count
    jmp .name
.all:
    call wc_print_count
    call print_space
    mov di, U(wc_words)
    call wc_print_count
    call print_space
    mov di, U(wc_bytes)
    call wc_print_count
.name:
    pop si
    jmp wc_print_filename
.error:
    pop si
    jmp file_error
wc_mode db 0
%endif

wc_read_file:
    push si
    call wc_clear_counts
    cmp byte [si], 0
    je .buffered
    cmp word [si], '-'
    je .buffered
    call resolve_path
    jc .buffered
    call stream_open
    jc .buffered
    pop si
%ifdef CF_COMMAND_OVERLAYS
    ; Plain named files can use their size. Inherited descriptors must
    ; still be consumed so the next command sees the advanced offset.
    cmp byte [U(wc_flags)], 4
    jne .scan
    cmp si, U(descriptor_input_name)
    je .scan
    mov [U(wc_bytes)], cx
    mov [U(wc_bytes)+2], dx
    clc
    ret
.scan:
%endif
    xor bx, bx
.stream:
    push bx
    call [U(stream_read)]
    pop bx
    jc .done
    jcxz .done
    call wc_count
    jmp .stream
.buffered:
    pop si
    call open_file
    jc .done
    xor bx, bx
    call wc_count
    clc
.done:
    ret

wc_clear_counts:
    mov di, U(wc_lines)
    xor ax, ax
%ifdef CF_COMMAND_OVERLAYS
    mov cx, 2*(WC_COUNTS+1)
%else
    mov cx, 6
%endif
    rep stosw
    ret

wc_count:
    add [U(wc_bytes)], cx
    adc word [U(wc_bytes)+2], 0
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(wc_flags)], 8
    jz .counts
    call wc_count_width
.counts:
    test byte [U(wc_flags)], 2
    jnz .words
    test byte [U(wc_flags)], 1
    jz .counted
    mov di, si
    mov al, 10
.lines:
    jcxz .counted
    repne scasb
    jne .counted
    add word [U(wc_lines)], 1
    adc word [U(wc_lines)+2], 0
    jmp .lines
.words:
%endif
    jcxz .counted
.next:
    lodsb
    cmp al, 10
    jne .space
    add word [U(wc_lines)], 1
    adc word [U(wc_lines)+2], 0
.space:
    cmp al, 32
%ifdef CF_COMMAND_OVERLAYS
    je .separator
    sub al, 9
    cmp al, 4
%endif
    ja .letter
.separator:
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

%ifdef CF_COMMAND_OVERLAYS
; Accumulate partial lines across reads. Only a newline completes a line.
wc_count_width:
    push cx
    mov di, si
    mov al, 10
.next:
    jcxz .done
    mov dx, cx
    repne scasb
    pushf
    jne .fragment
    dec dx
.fragment:
    sub dx, cx
    add [U(wc_current_width)], dx
    adc word [U(wc_current_width)+2], 0
    popf
    jne .done
    push di
    push ax
    mov ax, [U(wc_current_width)]
    mov dx, [U(wc_current_width)+2]
    mov di, U(wc_longest)
    call wc_update_max
    pop ax
    pop di
    mov word [U(wc_current_width)], 0
    mov word [U(wc_current_width)+2], 0
    jmp .next
.done:
    pop cx
    ret

wc_update_max:
    cmp dx, [di+2]
    jb .done
    ja .store
    cmp ax, [di]
    jbe .done
.store:
    mov [di], ax
    mov [di+2], dx
.done:
    ret
%endif

wc_print_filename:
    cmp byte [si], 0
    je .newline
    call print_space
    call print
.newline:
    say newline
    jmp ok

wc_print_count:
    mov ax, [di]
    mov dx, [di+2]
    jmp print_dword

%ifdef CF_COMMAND_OVERLAYS
wc_lines equ wc_totals+WC_COUNTS*4
wc_words equ wc_lines+4
wc_bytes equ wc_words+4
wc_longest equ wc_bytes+4
wc_current_width equ wc_longest+4
%else
wc_lines dd 0
wc_words dd 0
wc_bytes dd 0
%endif
