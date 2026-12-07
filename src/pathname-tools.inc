; Lexical pathname rules from FreeBSD 2.2.8 basename and dirname.
cmd_basename:
    call split_argument
    jnc .suffix
    mov bx, U(empty_string)
.suffix:
    push si
    mov si, bx
    call skip_spaces
    mov [U(bsd_suffix)], si
    pop si
    call bsd_trim_slashes
    jc .special
    mov di, bx
    call bsd_last_slash
    mov si, di
    mov bx, si
    mov di, [U(bsd_suffix)]
    cmp byte [di], 0
    je .print
    xor cx, cx
.suffix_length:
    cmp byte [di], 0
    je .position
    inc di
    inc cx
    jmp .suffix_length
.position:
    mov di, si
.string_end:
    cmp byte [di], 0
    je .compare
    inc di
    jmp .string_end
.compare:
    sub di, cx
    jc .print
    cmp di, bx
    jbe .print
    push di
    mov si, [U(bsd_suffix)]
    call same
    pop di
    jne .print
    mov byte [di], 0
.print:
    mov si, bx
    call print
    say newline
    jmp ok
.special:
    cmp byte [si], 0
    je .newline
    mov al, '/'
    call print_char
.newline:
    say newline
    jmp ok

cmd_dirname:
    call bsd_trim_slashes
    jc .special
    mov di, bx
    call bsd_last_slash
    cmp di, si
    je .dot
.trim:
    dec di
    cmp di, si
    jbe .root
    cmp byte [di], '/'
    je .trim
    mov byte [di+1], 0
    call print
    say newline
    jmp ok
.special:
    cmp byte [si], 0
    je .dot
.root:
    mov al, '/'
    jmp .emit
.dot:
    mov al, '.'
.emit:
    call print_char
    say newline
    jmp ok

; Return the trimmed end in BX. Empty strings and all-slash paths carry.
bsd_trim_slashes:
    mov bx, si
    xor dx, dx
.scan:
    mov al, [bx]
    test al, al
    jz .finish
    inc bx
    cmp al, '/'
    je .scan
    mov dx, bx
    jmp .scan
.finish:
    test dx, dx
    jz .empty
    mov bx, dx
    mov byte [bx], 0
    clc
    ret
.empty:
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
pathname_last_slash
%endif

bsd_suffix dw 0
