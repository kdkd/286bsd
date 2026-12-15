%define TEST_WORDS 20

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
    jae test_bad_syntax
    mov [bx], si
    mov di, si
    xor dx, dx
.byte:
    call shell_arg_byte
    jc test_bad_syntax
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
    je .expression
    test bp, bp
    jz test_bad_syntax
    mov si, [bx-2]
    cmp word [si], ']'
    jne test_bad_syntax
    sub bx, 2
.expression:
    mov bp, U(test_arguments)
    cmp bx, bp
    jz test_no
    mov si, [ds:bp]
    cmp bx, U(test_arguments)+2
    je test_nonempty
    mov [U(test_end)], bx
    mov word [U(test_depth)], 0
    call test_or
    cmp ax, 2
    je test_bad_syntax
    cmp bp, [U(test_end)]
    jne test_bad_syntax
    ret

%include "test-expression.inc"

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
    cmp al, 'w'
    je .writable
    cmp al, 'f'
    je .regular
    cmp al, 'c'
    je .character
    cmp al, 'x'
    je .executable
    cmp al, 's'
    je .size
    cmp al, 'L'
    je test_no
    cmp al, 'h'
    je test_no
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
.writable:
    call resolve_path
    jc test_no
    call lookup_ram
    jnc test_yes
    call spool_stat
    jnc test_yes
    mov di, U(tmp_dir)
    call same
    je test_yes
    push si
    call identity
    mov di, [di+2]
    pop si
    call same
    je test_yes
    mov di, U(null_path)
    call same
    je test_yes
    mov di, U(test_tty_path)
    call same
    je test_yes
    jmp test_no
.regular:
    call file_kind
    jc test_no
    cmp dx, FS_DIR
    je test_no
    cmp dx, FS_DEVICE
    je test_no
    jmp test_yes
.executable:
    call spool_query_exec
    cmp ax, SPOOL_EXEC_DENY
    je test_no
    cmp ax, SPOOL_EXEC_ALLOW
    je test_yes
    push si
    call file_kind
    pop si
    jc test_no
    cmp dx, FS_DIR
    je test_yes
    cmp dx, FS_COMMAND
    je test_yes
    cmp dx, FS_EXECUTABLE
    je test_yes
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
test_bad_syntax:
    say test_usage
test_invalid:
    mov ax, 2
    ret

test_binary:
    mov si, [bx+2]
    call test_string_operator
    jnc .numeric
    cmp ax, '!='
    jne .string
    xor byte [U(test_negate)], 1
.string:
    mov si, [bx]
    mov di, [bx+4]
    cmp al, '<'
    je .less
    cmp al, '>'
    jne .equal
    xchg si, di
.less:
    call same
    jb test_yes
    jmp test_no
.equal:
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
    call test_integer
    pop bx
    jc .bad_left
    push dx
    push ax
    mov si, [bx+4]
    call test_integer
    pop bx
    pop cx
    pop di
    jc test_invalid
    cmp cx, dx
    jl .less_number
    jg .greater_number
    cmp bx, ax
    jb .less_number
    ja .greater_number
    mov al, 2
    jmp short .relation
.less_number:
    mov al, 1
    jmp short .relation
.greater_number:
    mov al, 4
.relation:
    mov dx, di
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
    call file_mtime
    pop si
    jc test_no
    push dx
    push ax
    call file_mtime
    pop cx
    pop bx
    jc test_no
    cmp bx, dx
    ja test_yes
    jb test_no
    cmp cx, ax
    ; Keep the branch encoding stable across both assemblers.
    jbe .older
    jmp near test_yes
.older:
    jmp near test_no

; Read one signed decimal operand. The high word determines signed order.
test_integer:
    push bp
    xor bp, bp
    cmp byte [si], '+'
    je .sign
    cmp byte [si], '-'
    jne .digits
    inc bp
.sign:
    inc si
.digits:
    call parse_decimal_count
    jc .bad
    cmp byte [si], 0
    jne .bad
    test bp, bp
    jz .positive
    cmp dx, 0x8000
    ja .bad
    jb .negative
    test ax, ax
    jnz .bad
.negative:
    neg ax
    adc dx, 0
    neg dx
    jmp short .ready
.positive:
    test dx, dx
    js .bad
.ready:
    pop bp
    clc
    ret
.bad:
    pop bp
    stc
    ret

; The shell handles its own standard streams before opening worker fds.
test_terminal_descriptor:
    call shell_terminal_descriptor
    jmp test_result

shell_terminal_descriptor:
    test ax, ax
    jz .input
    cmp ax, 1
    jne .check_stderr
    mov al, [U(stdout_descriptor)]
    test al, al
    je .output
    shr al, REDIRECT_FD_SHIFT
    cmp al, 2
    jne .explicit
    jmp .stderr
.check_stderr:
    cmp ax, 2
    jne .explicit
.stderr:
    cmp byte [U(stderr_to_null)], 0
    jne .no
    mov al, [U(stderr_descriptor)]
    test al, al
    jnz .explicit
    cmp byte [U(group_pipe_redirect)], 0
    jne .no
    test byte [U(group_capture_active)], GROUP_SUBSTITUTION_STDERR
    jnz .no
    mov ax, [U(pipe_index)]
    cmp ax, [U(pipe_count)]
    jb .yes                    ; Only the final redirect can capture stderr.
    test byte [U(redirect_append)], REDIRECT_STDERR
    jz .yes
.output:
    cmp byte [U(group_capture_active)], 0
    jne .no
    cmp word [U(redirect_path)], 0
    jne .no
    cmp byte [U(substitution_active)], 0
    jne .no
    mov ax, [U(pipe_index)]
    cmp ax, [U(pipe_count)]
    jb .no
    jmp .yes
.input:
    call shell_stdin_terminal
    jne .no
    jmp .yes
.explicit:
    mov bx, ax
    sys SYS_ISATTY
    test ax, ax
    jnz .yes
.no:
    mov ax, 1
    ret
.yes:
    xor ax, ax
    ret

test_numbers dw 'eq', 'ne', 'lt', 'le', 'gt', 'ge'
test_relations db 6, 4, 3, 1, 5, 2
test_usage db "test: invalid expression",13,10,0
test_tty_path db "/dev/tty",0
test_bracket db 0
test_negate db 0
test_end dw 0
test_depth db 0
test_groups db 0
test_arguments times TEST_WORDS dw 0
