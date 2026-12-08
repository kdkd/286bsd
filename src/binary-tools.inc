%ifdef CF_COMMAND_OVERLAYS
%include "strings.inc"
%else
cmd_strings:
    call open_file
    jc file_error
    xor di, di
    jcxz .end
.next:
    lodsb
    cmp al, 32
    jb .delimiter
    cmp al, 126
    ja .delimiter
    test di, di
    jnz .extend
    mov bp, si
    dec bp
.extend:
    inc di
    jmp .continue
.delimiter:
    call .emit
.continue:
    loop .next
    call .emit
.end:
    jmp ok
.emit:
    cmp di, 4
    jb .reset
    push si
    push cx
    mov cx, di
    mov dx, bp
    call write_span
    say newline
    pop cx
    pop si
.reset:
    xor di, di
    ret
%endif

cmd_size:
    call select_binary
    jc file_error
    say size_labels
    mov ax, [U(binary_text)]
    call print_number
    call print_space
    mov ax, [U(binary_data)]
    call print_number
    say size_tail
    mov si, [U(binary_path)]
    call print
    say newline
    jmp ok

cmd_nm:
    call select_binary
    jc file_error
    mov ax, [U(binary_entry)]
    call print_hex_word
    say nm_main
    mov ax, W(lib_puts)
    call print_hex_word
    say nm_puts
    mov ax, W(lib_putchar)
    call print_hex_word
    say nm_putchar
    mov ax, W(lib_strlen)
    call print_hex_word
    say nm_strlen
    mov ax, W(lib_atoi)
    call print_hex_word
    say nm_atoi
    mov ax, W(lib_getchar)
    call print_hex_word
    say nm_getchar
    jmp ok
print_hex_word:
    push ax
    mov cx, 4
.digit:
    pop ax
    rol ax, 4
    push ax
    and al, 15
    call print_hex
    loop .digit
    pop ax
    ret

%include "objdump.inc"

select_binary:
    cmp byte [si], 0
    jne .named
    mov si, U(binary_name)
.named:
    mov [U(binary_path)], si
    call native_open_file
    jc .error
    cmp si, U(executable)
    jne .saved
    mov ax, [U(executable_length)]
    mov dx, [U(literal_used)]
    jmp .ready
.saved:
    cmp cx, EXEC_HEADER
    jb .error
    cmp word [si], EXEC_MAGIC
    jne .error
    call native_abi_match
    jne .error
    mov ax, [si+2]
    mov dx, [si+4]
    mov bx, ax
    add bx, dx
    jc .error
    add bx, EXEC_HEADER
    jc .error
    cmp bx, cx
    jne .error
    add si, EXEC_HEADER
.ready:
    test ax, ax
    jz .error
    mov [U(binary_text)], ax
    mov [U(binary_data)], dx
    mov bx, W(worker_text)
    cmp byte [si], 0xe9
    jne .entry
    cmp ax, 3
    jbe .error
    mov dx, [si+1]
    add dx, 3
    cmp dx, ax
    jae .error
    add bx, dx
.entry:
    mov [U(binary_entry)], bx
    clc
    ret
.error:
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
cmd_ar:
    cmp byte [si], 't'
    jne .usage
    cmp byte [si+1], ' '
    jne .usage
    inc si
    call skip_spaces
    call open_file
    jc file_error
    cmp cx, 68
    jb .usage
    mov di, U(ar_magic)
    push si
    push cx
    mov cx, 8
    repe cmpsb
    pop cx
    pop si
    jne .usage
    add si, 8
    sub cx, 8
.member:
    cmp cx, 60
    jb .end
    mov di, si
    mov bx, 16
.name:
    mov al, [di]
    cmp al, ' '
    je .name_done
    cmp al, '/'
    je .name_done
    call print_char
    inc di
    mov bx, di
    sub bx, si
    cmp bx, 16
    jb .name
.name_done:
    push si
    say newline
    pop si
    mov di, si
    add di, 48
    xor dx, dx
    mov bp, 10
.length:
    mov al, [di]
    cmp al, ' '
    je .advance
    sub al, '0'
    cmp al, 9
    ja .usage
    imul dx, dx, 10
    xor ah, ah
    add dx, ax
    cmp dx, 32700
    ja .usage
    inc di
    dec bp
    jnz .length
.advance:
    inc dx
    and dx, ~1
    add dx, 60
    sub cx, dx
    jc .usage
    add si, dx
    jmp .member
.end:
    jcxz .ok
.usage:
    say ar_usage
    mov ax, 1
    ret
.ok:
    jmp ok
%endif

%macro binary_tool_data 0
size_labels db "text data bss file",13,10,0
size_tail db " 0  ",0
binary_text dw 0
binary_data dw 0
binary_path dw 0
binary_entry dw 0
nm_main db " T main",13,10,0
nm_puts db " T puts",13,10,0
nm_putchar db " T putchar",13,10,0
nm_strlen db " T strlen",13,10,0
nm_atoi db " T atoi",13,10,0
nm_getchar db " T getchar",13,10,0
%ifndef CF_COMMAND_OVERLAYS
ar_usage db "usage: ar t ARCHIVE",13,10,0
ar_magic db "!<arch>",10
%endif
%endmacro
