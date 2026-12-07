%define TEST_WORDS 6

overlay_bracket:
    mov al, 1
    jmp test_parse
overlay_test:
    xor al, al
test_parse:
    mov [U(test_bracket)], al
    mov byte [U(test_negate)], 0
    xor bp, bp
    mov bx, U(test_arguments)
.word:
    call skip_spaces
    cmp byte [si], 0
    je .evaluate
    cmp bp, TEST_WORDS
    jae test_invalid
    mov [bx], si
    mov di, si
    xor dx, dx
.byte:
    call shell_arg_byte
    jc test_invalid
    jz .end_word
    stosb
    jmp .byte
.end_word:
    call skip_spaces
    mov byte [di], 0
    add bx, 2
    inc bp
    jmp .word
.evaluate:
    cmp byte [U(test_bracket)], 0
    je .unary
    test bp, bp
    jz test_invalid
    mov si, [bx-2]
    cmp word [si], ']'
    jne test_invalid
    dec bp
.unary:
    mov bx, U(test_arguments)
.not:
    test bp, bp
    jz test_no
    mov si, [bx]
    cmp bp, 1
    je test_nonempty
    cmp word [si], '!'
    jne .operands
    xor byte [U(test_negate)], 1
    dec bp
    add bx, 2
    jmp .not
.operands:
    cmp bp, 2
    je test_unary
    cmp bp, 3
    jne test_invalid
    jmp test_binary

test_unary:
    cmp byte [si], '-'
    jne test_invalid
    cmp byte [si+2], 0
    jne test_invalid
    mov al, [si+1]
    mov si, [bx+2]
    cmp al, 'n'
    je test_nonempty
    cmp al, 'z'
    je .empty
    cmp al, 't'
    je .terminal
    cmp byte [si], 0
    je test_no
    cmp al, 'd'
    je .directory
    cmp al, 'e'
    je .exists
    cmp al, 'r'
    je .exists
    cmp al, 'f'
    je .regular
    cmp al, 'c'
    je .character
    cmp al, 'x'
    je .executable
    cmp al, 's'
    je .size
    jmp test_invalid
.empty:
    cmp byte [si], 0
    je test_yes
    jmp test_no
.terminal:
    call shell_signed_integer
    jc test_invalid
    jmp test_terminal_descriptor
.character:
    call file_kind
    jc test_no
    cmp dx, FS_DEVICE
    je test_yes
    jmp test_no
.directory:
    call resolve_path
    jc test_no
    call lookup_directory
    jc test_no
    jmp test_yes
.exists:
    call file_kind
    jc test_no
    jmp test_yes
.regular:
    call file_kind
    jc test_no
    cmp dx, FS_DIR
    je test_no
    cmp dx, FS_DEVICE
    je test_no
    jmp test_yes
.executable:
    push si
    call file_kind
    pop si
    jc test_no
    cmp dx, FS_COMMAND
    je test_yes
    cmp dx, FS_DIR
    je test_no
    call native_open_file
    jc test_no
    call exec_lookup_image
    jc test_no
    jmp test_yes
.size:
    call resolve_path
    jc test_no
    push si
    call stream_open
    pop si
    jnc .length
    call open_resolved
    jc test_no
    xor dx, dx
.length:
    or cx, dx
    jnz test_yes
    jmp test_no

test_binary:
    mov si, [bx+2]
    cmp word [si], '='
    je .equal
    cmp word [si], '!='
    jne .numeric
    cmp byte [si+2], 0
    jne test_invalid
    xor byte [U(test_negate)], 1
.equal:
    mov si, [bx]
    mov di, [bx+4]
    call same
    je test_yes
    jmp test_no
.numeric:
    cmp byte [si], '-'
    jne test_invalid
    cmp byte [si+3], 0
    jne test_invalid
    mov ax, [si+1]
    cmp ax, 'nt'
    je .newer
    cmp ax, 'ot'
    je .older
    mov di, U(test_numbers)
    mov cx, 6
    repne scasw
    jne test_invalid
    mov si, cx
    mov dl, [U(test_relations)+si]
    push dx
    push bx
    mov si, [bx]
    call shell_signed_integer
    pop bx
    jc .bad_left
    push ax
    mov si, [bx+4]
    call shell_signed_integer
    pop bx
    pop dx
    jc test_invalid
    cmp bx, ax
    mov al, 2
    je .relation
    mov al, 1
    jl .relation
    mov al, 4
.relation:
    test al, dl
    jnz test_yes
    jmp test_no
.bad_left:
    pop dx
    jmp test_invalid
.newer:
    mov si, [bx]
    mov bx, [bx+4]
    jmp test_newer
.older:
    mov si, [bx+4]
    mov bx, [bx]
test_newer:
    push bx
    call test_mtime
    pop si
    jc test_no
    push dx
    push ax
    call test_mtime
    pop cx
    pop bx
    jc test_no
    cmp bx, dx
    ja test_yes
    jb test_no
    cmp cx, ax
    ja test_yes
    jmp test_no

; Return the packed modification date in DX and time in AX.
test_mtime:
    cmp byte [si], 0
    je .missing
    call resolve_path
    jc .missing
    mov cx, FAT_MTIME
    call fat_stat_options
    jc .spool
    mov ax, bx
    mov dx, di
    jmp .dated
.spool:
    mov dx, si
    mov cx, SPOOL_MTIME
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    je .missing
.dated:
    test dx, dx
    jz .missing
    clc
    ret
.missing:
    stc
    ret

test_nonempty:
    cmp byte [si], 0
    je test_no
test_yes:
    xor ax, ax
    jmp test_result
test_no:
    mov ax, 1
test_result:
    xor al, [U(test_negate)]
    ret
test_invalid:
    say test_usage
    mov ax, 2
    ret

test_numbers dw 'eq', 'ne', 'lt', 'le', 'gt', 'ge'
test_relations db 6, 4, 3, 1, 5, 2
test_usage db "test: invalid expression",13,10,0
test_bracket db 0
test_negate db 0
test_arguments times TEST_WORDS dw 0
