%define UU_BUFFER 0
%define UU_KERNEL 1
%define UU_BOOT 2
%define UU_STREAM 3
cmd_uuencode:
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc .usage
    push dx
    call shell_path_operand
    mov bx, si
    pop si
    jc .usage
    mov di, bx
    cmp byte [di], 0
    je .usage
.name_byte:
    mov al, [di]
    inc di
    cmp al, 10
    je .usage
    cmp al, 13
    je .usage
    test al, al
    jnz .name_byte
%else
    call split_argument
    jc .usage
%endif
    mov [U(uu_name)], bx
    mov di, U(kernel_output)
    call same
    jne .bootstrap
    sys SYS_KERNEL_SIZE
    mov byte [U(uu_source)], UU_KERNEL
    jmp .kernel_size
.bootstrap:
    mov di, U(bootstrap_output)
    call same
    jne .file
    sys SYS_BOOT_SIZE
    mov byte [U(uu_source)], UU_BOOT
.kernel_size:
    cmp ax, -1
    je file_error
    mov [U(uu_remaining)], ax
    mov word [U(uu_offset)], 0
    jmp .header
.file:
    push si
    cmp byte [si], 0
    je .buffered
    cmp word [si], '-'
    je .buffered
    call resolve_path
    jc .buffered
    call stream_open
    jc .buffered
    pop si
    mov byte [U(uu_source)], UU_STREAM
    mov word [U(uu_remaining)], 0
    jmp .header
.buffered:
    pop si
    call open_file
    jc file_error
    mov [U(uu_offset)], si
    mov [U(uu_remaining)], cx
    mov byte [U(uu_source)], UU_BUFFER
.header:
    say uu_begin
    mov si, [U(uu_name)]
    call skip_spaces
    call print
    say newline
.line:
    mov cx, [U(uu_remaining)]
    test cx, cx
    jnz .ready
    cmp byte [U(uu_source)], UU_STREAM
    jne .finish
    call [U(stream_read)]
    jc file_error
    test cx, cx
    jz .finish
    mov [U(uu_offset)], si
    mov [U(uu_remaining)], cx
.ready:
    cmp cx, 45
    jbe .read
    mov cx, 45
.read:
    mov si, [U(uu_offset)]
    mov al, [U(uu_source)]
    cmp al, UU_KERNEL
    jb .encode
    cmp al, UU_BOOT
    ja .encode
    mov bx, si
    mov dx, U(uu_chunk)
    je .boot_read
    sys SYS_KERNEL_READ
    jmp .received
.boot_read:
    sys SYS_BOOT_READ
.received:
    cmp ax, cx
    jne file_error
    mov si, U(uu_chunk)
.encode:
    add [U(uu_offset)], cx
    sub [U(uu_remaining)], cx
    mov al, cl
    call uu_char
.group:
    xor bx, bx
    xor dx, dx
    lodsb
    mov bh, al
    dec cx
    jz .characters
    lodsb
    mov bl, al
    dec cx
    jz .characters
    lodsb
    mov dh, al
    dec cx
.characters:
    push cx
    push si
    push bx
    push dx
    mov al, bh
    shr al, 2
    call uu_char
    pop dx
    pop bx
    push dx
    push bx
    mov al, bh
    and al, 3
    shl al, 4
    mov ah, bl
    shr ah, 4
    or al, ah
    call uu_char
    pop bx
    pop dx
    push dx
    mov al, bl
    and al, 15
    shl al, 2
    mov ah, dh
    shr ah, 6
    or al, ah
    call uu_char
    pop dx
    mov al, dh
    and al, 63
    call uu_char
    pop si
    pop cx
    test cx, cx
    jnz .group
    say newline
    jmp .line
.finish:
    say uu_end
    jmp ok
.usage:
    say uu_usage
    mov ax, 1
    ret

uu_char:
    test al, al
    jnz .encode
    mov al, 96
    jmp print_char
.encode:
    add al, 32
    jmp print_char

uu_begin db "begin 644 ",0
uu_end db 96,13,10,"end",13,10,0
uu_usage db "usage: uuencode FILE REMOTE-NAME",13,10,0
uu_name dw 0
uu_remaining dw 0
uu_offset dw 0
uu_source db 0
