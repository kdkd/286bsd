%define MD5_QUIET 1
%define MD5_REVERSE 2
%define MD5_STRING 4
%define MD5_ECHO 8
%define MD5_SEEN_INPUT 16
%define MD5_ACTION 32

overlay_md5:
    mov word [U(md5_flags)], 0
.option:
    cmp word [si], '-q'
    je .quiet
    cmp word [si], '-t'
    je .trial
    cmp word [si], '-x'
    je .selftest
    cmp word [si], '-s'
    je .string
    cmp word [si], '-p'
    je .passthrough
    cmp word [si], '--'
    je .end_options
    cmp word [si], '-r'
    jne .operand
    cmp byte [si+2], ' '
    ja .operand
    or byte [U(md5_flags)], MD5_REVERSE
    jmp .skip
.quiet:
    cmp byte [si+2], ' '
    ja .operand
    or byte [U(md5_flags)], MD5_QUIET
.skip:
    add si, 2
    call skip_spaces
    jmp .option
.end_options:
    cmp byte [si+2], ' '
    ja .operand
    add si, 2
    call skip_spaces
.operand:
    cmp byte [si], 0
    jne .file
    test byte [U(md5_flags)], MD5_ACTION
    jnz .status
    jmp .hash_file
.file:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call .hash_file
    pop si
    cmp ax, 130
    je .return
    or [U(md5_status)], al
    cmp byte [si], 0
    jne .file
.status:
    xor ax, ax
    mov al, [U(md5_status)]
.return:
    ret

.hash_file:
    call md5_reset
    cmp byte [si], 0
    je .stdin
    cmp word [si], '-'
    jne .named
.stdin:
    test byte [U(md5_flags)], MD5_SEEN_INPUT
    jnz .digest
    or byte [U(md5_flags)], MD5_SEEN_INPUT
    call disk_input_operand
    cmp word [si], '-'
    jne .open
    mov si, U(md5_empty)
    jmp .open
.named:
    mov [U(md5_label)], si
.open:
    push si
    call resolve_path
    jc .memory
    call stream_open
    jc .memory
    pop si
.chunk:
    sys SYS_TTY_BREAK
    cmp al, 3
    je .interrupt
    call [U(stream_read)]
    jc file_error
    test cx, cx
    jz .digest
    call md5_hash_bytes
    jmp .chunk
.interrupt:
    mov byte [U(script_stop)], 1
    mov ax, 130
    ret
.memory:
    pop si
    call open_file
    jc file_error
    call md5_hash_bytes
    jmp .digest
.passthrough:
    cmp byte [si+2], ' '
    ja .operand
    add si, 2
    call skip_spaces
    push si
    or byte [U(md5_flags)], MD5_ECHO
    mov si, U(md5_empty)
    call .hash_file
    and byte [U(md5_flags)], ~MD5_ECHO
    jmp short .action
.string:
    cmp byte [si+2], ' '
    ja .operand
    add si, 2
    call skip_spaces
    call shell_string_word
    jc .usage
    push si
    call md5_reset
    or byte [U(md5_flags)], MD5_STRING
    mov si, dx
    call md5_hash_string
    call .digest
    and byte [U(md5_flags)], ~MD5_STRING
.action:
    pop si
    cmp ax, 130
    je .return
    or [U(md5_status)], al
    or byte [U(md5_flags)], MD5_ACTION
    jmp .option
.selftest:
    cmp byte [si+2], ' '
    ja .operand
    add si, 2
    call skip_spaces
    push si
    push bp
    say md5_test_label
    mov bp, U(md5_test_vectors)
    or byte [U(md5_flags)], MD5_STRING
.vector:
    call md5_reset
    mov si, [ds:bp]
    call md5_hash_string
    call md5_finish
    mov si, U(md5_hex)
    mov di, [ds:bp+2]
    call same
    je .verified
    mov byte [U(md5_status)], 1
    mov dx, U(md5_test_failure)
    mov cx, md5_test_failure_end-md5_test_failure
    call write_stderr_span
.verified:
    call .display_digest
    add bp, 4
    cmp word [ds:bp], 0
    jne .vector
    and byte [U(md5_flags)], ~MD5_STRING
    pop bp
    jmp .action
.trial:
    cmp byte [si+2], ' '
    ja .operand
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    jne .usage
    call md5_reset
    say md5_trial_label
    mov di, U(md5_block)
    xor ax, ax
    mov cx, 64
.trial_block:
    stosb
    inc ax
    loop .trial_block
    mov cx, 1024
.trial_hash:
    push cx
    sys SYS_TTY_BREAK
    pop cx
    cmp al, 3
    je .interrupt
    call md5_transform
    loop .trial_hash
    mov word [U(md5_count)+2], 1
    call .digest
    jmp .status
.digest:
    call md5_finish
.display_digest:
    test word [U(md5_label)], -1
    jz .plain
    test byte [U(md5_flags)], MD5_QUIET
    jnz .plain
    test byte [U(md5_flags)], MD5_REVERSE
    jnz .reverse
    say md5_open_label
    call .label
    say md5_close_label
.plain:
    say md5_hex
    jmp .end
.reverse:
    say md5_hex
    call print_space
    call .label
.end:
    say newline
    jmp ok
.label:
    test byte [U(md5_flags)], MD5_STRING
    jz .label_name
    mov al, '"'
    call print_char
.label_name:
    mov si, [U(md5_label)]
    call print
    test byte [U(md5_flags)], MD5_STRING
    jz .label_done
    mov al, '"'
    jmp print_char
.label_done:
    ret
.usage:
    say md5_usage
    mov ax, 1
    ret

md5_reset:
    push si
    mov si, U(md5_initial)
    mov di, U(md5_state)
    mov cx, 8
    rep movsw
    xor ax, ax
    mov di, U(md5_count)
    mov cx, (md5_flags-md5_count)/2
    rep stosw
    pop si
    ret

md5_hash_string:
    mov [U(md5_label)], si
    mov di, si
    mov cx, -1
    xor al, al
    repne scasb
    not cx
    dec cx
    jmp md5_update

md5_hash_bytes:
    test byte [U(md5_flags)], MD5_ECHO
    jz md5_update
    push cx
    mov dx, si
    mov bx, cx
    call write_bytes
    pop cx

; Digest DS:SI in 64-byte blocks, retaining the last partial block.
md5_update:
    add [U(md5_count)], cx
    adc word [U(md5_count)+2], 0
    adc word [U(md5_count)+4], 0
    adc word [U(md5_count)+6], 0
    jcxz .done
.block:
    mov bx, [U(md5_used)]
    mov ax, 64
    sub ax, bx
    cmp ax, cx
    jbe .copy
    mov ax, cx
.copy:
    sub cx, ax
    push cx
    mov cx, ax
    lea di, [bx+U(md5_block)]
    rep movsb
    add ax, bx
    cmp ax, 64
    jne .partial
    call md5_transform
    xor ax, ax
.partial:
    mov [U(md5_used)], ax
    pop cx
    test cx, cx
    jnz .block
.done:
    ret

md5_finish:
    mov bx, [U(md5_used)]
    lea di, [bx+U(md5_block)]
    mov al, 0x80
    stosb
    inc bx
    mov cx, 64
    sub cx, bx
    xor ax, ax
    rep stosb
    cmp bx, 56
    jbe .length
    call md5_transform
    mov di, U(md5_block)
    mov cx, 28
    rep stosw
.length:
    mov cx, 3
.bit_count:
    shl word [U(md5_count)], 1
    rcl word [U(md5_count)+2], 1
    rcl word [U(md5_count)+4], 1
    rcl word [U(md5_count)+6], 1
    loop .bit_count
    mov si, U(md5_count)
    mov di, U(md5_block)+56
    mov cx, 4
    rep movsw
    call md5_transform
    mov si, U(md5_state)
    mov di, U(md5_hex)
    mov cx, 16
.byte:
    lodsb
    mov ah, al
    shr al, 4
    call .digit
    mov al, ah
    and al, 15
    call .digit
    loop .byte
    ret
.digit:
    add al, '0'
    cmp al, '9'
    jbe .emit
    add al, 'a'-'9'-1
.emit:
    stosb
    ret

; RFC 1321 uses addition modulo 2^32 and 32-bit rotates. Work on each
; word as a high and low 16-bit pair so all operations run on the 286.
md5_transform:
    pusha
    mov si, U(md5_state)
    mov di, U(md5_work)
    mov cx, 8
    rep movsw
    mov si, U(md5_round1)
.step:
    cmp si, U(md5_round3)
    jae .last_rounds
    cmp si, U(md5_round2)
    jae .g
    mov ax, [MD5_C]
    mov dx, [MD5_C+2]
    xor ax, [MD5_D]
    xor dx, [MD5_D+2]
    and ax, [MD5_B]
    and dx, [MD5_B+2]
    xor ax, [MD5_D]
    xor dx, [MD5_D+2]
    jmp .sum
.g:
    mov ax, [MD5_B]
    mov dx, [MD5_B+2]
    xor ax, [MD5_C]
    xor dx, [MD5_C+2]
    and ax, [MD5_D]
    and dx, [MD5_D+2]
    xor ax, [MD5_C]
    xor dx, [MD5_C+2]
    jmp .sum
.last_rounds:
    cmp si, U(md5_round4)
    jae .i
    mov ax, [MD5_B]
    mov dx, [MD5_B+2]
    xor ax, [MD5_D]
    xor dx, [MD5_D+2]
    jmp .xor_c
.i:
    mov ax, [MD5_D]
    mov dx, [MD5_D+2]
    not ax
    not dx
    or ax, [MD5_B]
    or dx, [MD5_B+2]
.xor_c:
    xor ax, [MD5_C]
    xor dx, [MD5_C+2]
.sum:
    xor bx, bx
    mov bl, [si]
    add ax, [MD5_A]
    adc dx, [MD5_A+2]
    add ax, [bx+U(md5_block)]
    adc dx, [bx+U(md5_block)+2]
    add ax, [si+2]
    adc dx, [si+4]
    mov cl, [si+1]
    test cl, 16
    jz .rotate
    xchg ax, dx
    sub cl, 16
    jz .advance
.rotate:
    cmp cl, 1
    je .single_bit
    ; Rotate each half, then exchange the low CL bits that wrapped.
    rol ax, cl
    rol dx, cl
    mov bx, ax
    xor bx, dx
    mov di, -1
    shl di, cl
    not di
    and bx, di
    xor ax, bx
    xor dx, bx
    jmp .advance
.single_bit:
    shl ax, 1
    rcl dx, 1
    adc ax, 0
.advance:
    add ax, [MD5_B]
    adc dx, [MD5_B+2]
    xchg ax, [MD5_B]
    xchg dx, [MD5_B+2]
    xchg ax, [MD5_C]
    xchg dx, [MD5_C+2]
    xchg ax, [MD5_D]
    xchg dx, [MD5_D+2]
    mov [MD5_A], ax
    mov [MD5_A+2], dx
    add si, 6
    cmp si, U(md5_rounds_end)
    jb .step
    mov si, U(md5_work)
    mov di, U(md5_state)
    mov cx, 4
.combine:
    lodsw
    add [di], ax
    lodsw
    adc [di+2], ax
    add di, 4
    loop .combine
    popa
    ret

; Message byte offset, rotation count, floor(2^32 * abs(sin(step))).
%macro md5_step 3
    db 4*%1, %2
    dd %3
%endmacro
md5_round1:
    md5_step 0, 7, 0xd76aa478
    md5_step 1, 12, 0xe8c7b756
    md5_step 2, 17, 0x242070db
    md5_step 3, 22, 0xc1bdceee
    md5_step 4, 7, 0xf57c0faf
    md5_step 5, 12, 0x4787c62a
    md5_step 6, 17, 0xa8304613
    md5_step 7, 22, 0xfd469501
    md5_step 8, 7, 0x698098d8
    md5_step 9, 12, 0x8b44f7af
    md5_step 10, 17, 0xffff5bb1
    md5_step 11, 22, 0x895cd7be
    md5_step 12, 7, 0x6b901122
    md5_step 13, 12, 0xfd987193
    md5_step 14, 17, 0xa679438e
    md5_step 15, 22, 0x49b40821
md5_round2:
    md5_step 1, 5, 0xf61e2562
    md5_step 6, 9, 0xc040b340
    md5_step 11, 14, 0x265e5a51
    md5_step 0, 20, 0xe9b6c7aa
    md5_step 5, 5, 0xd62f105d
    md5_step 10, 9, 0x02441453
    md5_step 15, 14, 0xd8a1e681
    md5_step 4, 20, 0xe7d3fbc8
    md5_step 9, 5, 0x21e1cde6
    md5_step 14, 9, 0xc33707d6
    md5_step 3, 14, 0xf4d50d87
    md5_step 8, 20, 0x455a14ed
    md5_step 13, 5, 0xa9e3e905
    md5_step 2, 9, 0xfcefa3f8
    md5_step 7, 14, 0x676f02d9
    md5_step 12, 20, 0x8d2a4c8a
md5_round3:
    md5_step 5, 4, 0xfffa3942
    md5_step 8, 11, 0x8771f681
    md5_step 11, 16, 0x6d9d6122
    md5_step 14, 23, 0xfde5380c
    md5_step 1, 4, 0xa4beea44
    md5_step 4, 11, 0x4bdecfa9
    md5_step 7, 16, 0xf6bb4b60
    md5_step 10, 23, 0xbebfbc70
    md5_step 13, 4, 0x289b7ec6
    md5_step 0, 11, 0xeaa127fa
    md5_step 3, 16, 0xd4ef3085
    md5_step 6, 23, 0x04881d05
    md5_step 9, 4, 0xd9d4d039
    md5_step 12, 11, 0xe6db99e5
    md5_step 15, 16, 0x1fa27cf8
    md5_step 2, 23, 0xc4ac5665
md5_round4:
    md5_step 0, 6, 0xf4292244
    md5_step 7, 10, 0x432aff97
    md5_step 14, 15, 0xab9423a7
    md5_step 5, 21, 0xfc93a039
    md5_step 12, 6, 0x655b59c3
    md5_step 3, 10, 0x8f0ccc92
    md5_step 10, 15, 0xffeff47d
    md5_step 1, 21, 0x85845dd1
    md5_step 8, 6, 0x6fa87e4f
    md5_step 15, 10, 0xfe2ce6e0
    md5_step 6, 15, 0xa3014314
    md5_step 13, 21, 0x4e0811a1
    md5_step 4, 6, 0xf7537e82
    md5_step 11, 10, 0xbd3af235
    md5_step 2, 15, 0x2ad7d2bb
    md5_step 9, 21, 0xeb86d391
md5_rounds_end:
%unmacro md5_step 3

md5_initial dd 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476
md5_state times 4 dd 0
md5_work:
MD5_A dd 0
MD5_B dd 0
MD5_C dd 0
MD5_D dd 0
md5_count times 4 dw 0
md5_used dw 0
md5_label dw 0
md5_flags db 0
md5_status db 0
md5_block times 64 db 0
md5_hex times 32 db 0
md5_empty db 0
md5_usage db "usage: md5 [-p] [-q] [-r] [-x] [-s STRING] [FILE ...] or md5 -t",13,10,0
md5_open_label db "MD5 (",0
md5_close_label db ") = ",0
md5_trial_label db "MD5 time trial: 64 KiB",13,10,0
md5_test_label db "MD5 test suite",13,10,0
md5_test_failure db "md5: test vector mismatch",13,10
md5_test_failure_end:
md5_test_vectors:
    dw U(md5_empty), U(md5_expect_empty)
    dw U(md5_test_abc), U(md5_expect_abc)
    dw U(md5_test_long), U(md5_expect_long), 0
md5_test_abc db "abc",0
md5_test_long:
    db "1234567890123456789012345678901234567890"
    db "1234567890123456789012345678901234567890",0
md5_expect_empty db "d41d8cd98f00b204e9800998ecf8427e",0
md5_expect_abc db "900150983cd24fb0d6963f7d28e17f72",0
md5_expect_long db "57edf4a22be3c955ac49da2e2107b67a",0
