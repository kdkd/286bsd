; Lexical pathname rules from FreeBSD 2.2.8 basename and dirname.
cmd_basename:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(bsd_suffix)], U(empty_string)
    mov byte [U(bsd_multiple)], 0
.options:
    cmp byte [si], '-'
    jne .operands
    cmp byte [si+1], ' '
    jbe .operands
    cmp word [si], '--'
    je .end_options
    inc si
.flag:
    lodsb
    cmp al, 'a'
    je .all
    cmp al, 's'
    jne .usage
    call skip_spaces
    call shell_string_word
    jc .usage
    mov [U(bsd_suffix)], dx
    mov byte [U(bsd_multiple)], 1
    jmp .options
.all:
    mov byte [U(bsd_multiple)], 1
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .options
.end_options:
    call bsd_path_options
    jc .usage
.operands:
    cmp byte [si], 0
    je .usage
    call shell_string_word
    jc .usage
    cmp byte [U(bsd_multiple)], 0
    jne .multiple
    cmp byte [si], 0
    je .basename_path
    push dx
    call shell_string_word
    mov bx, dx
    pop dx
    jc .usage
    jne .usage
    mov [U(bsd_suffix)], bx
    jmp .basename_path
.multiple:
    push si
    call .basename_path
    pop si
    cmp byte [si], 0
    je ok
    call shell_string_word
    jc .usage
    jmp .multiple
.basename_path:
    mov si, dx
%else
    call split_argument
    jnc .suffix
    mov bx, U(empty_string)
.suffix:
    push si
    mov si, bx
    call skip_spaces
    mov [U(bsd_suffix)], si
    pop si
%endif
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
%ifdef CF_COMMAND_OVERLAYS
.usage:
    say bsd_basename_usage
    mov ax, 1
    ret
%endif

cmd_dirname:
%ifdef CF_COMMAND_OVERLAYS
    call bsd_path_options
    jc .usage
    cmp byte [si], 0
    je .usage
.next:
    call shell_string_word
    jc .usage
    push si
    mov si, dx
    call .dirname_path
    pop si
    cmp byte [si], 0
    jne .next
    jmp ok
.dirname_path:
%endif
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
%ifdef CF_COMMAND_OVERLAYS
.usage:
    say bsd_dirname_usage
    mov ax, 1
    ret

bsd_path_options:
    cmp byte [si], '-'
    jne .done
    cmp byte [si+1], ' '
    jbe .done
    cmp word [si], '--'
    jne .invalid
    cmp byte [si+2], ' '
    ja .invalid
    add si, 2
    call skip_spaces
.done:
    clc
    ret
.invalid:
    stc
    ret

bsd_basename_usage db "usage: basename PATH [SUFFIX]",13,10
                   db "       basename [-a] [-s SUFFIX] PATH ...",13,10,0
bsd_dirname_usage db "usage: dirname PATH ...",13,10,0
bsd_multiple db 0
%endif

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
