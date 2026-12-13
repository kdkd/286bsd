%define FMT_ARGUMENTS 2
%define FMT_DESTINATION 4
%define FMT_ROOM 6
%define FMT_TOTAL 8
%define FMT_STREAM 10
%define FMT_FLAGS 12
%define FMT_WIDTH 14
%define FMT_PRECISION 16
%define FMT_PREFIX 18
%define FMT_ZEROES 20
%define FMT_PADDING 22
%define FMT_UPPER 26
%define FMT_WIDE 28
%define FMT_DIGITS 50
%define frame_bytes FMT_DIGITS

; Arguments are pushed in source order. BX holds the variable argument
; byte count. The format follows them and the far return address.
formatter:
; A plain decimal call passes the number in AX.
; Convert backwards into the stack buffer, then write the sign and digits.
.decimal:
    enter 8, 0
    mov di, bp
    mov si, ax
    test ax, ax
    jns .decimal_digits
    neg ax
.decimal_digits:
    xor cx, cx
    mov bx, 10
.decimal_digit:
    xor dx, dx
    div bx
    add dl, '0'
    dec di
    mov [di], dl
    inc cx
    test ax, ax
    jnz .decimal_digit
    test si, si
    jns .decimal_write
    dec di
    mov byte [di], '-'
    inc cx
.decimal_write:
    push cx
    mov dx, di
    mov bx, 1
.decimal_retry:
    sys SYS_FD_WRITE
    test ax, ax
    js .decimal_return
    jnz .decimal_progress
    sys SYS_YIELD
    jmp .decimal_retry
.decimal_progress:
    add dx, ax
    sub cx, ax
    jnz .decimal_retry
    pop ax
.decimal_return:
    leave
    retf

.printf:
    mov ax, 2
    jmp short .stream
.fprintf:
    mov si, sp
    mov ax, [bx+si+6]
    dec ax
    cmp ax, VFS_STORAGE_FDS
    jae .stream_error
    inc ax
.stream:
    enter frame_bytes, 0
    mov si, bx
    mov [bp-FMT_STREAM], ax
    jmp short .begin
.stream_error:
    mov ax, -1
    retf
.snprintf:
    enter frame_bytes, 0
    mov si, bx
    mov word [bp-FMT_STREAM], 0
    mov ax, [bp+si+8]
    mov [bp-FMT_ROOM], ax
    mov ax, [bp+si+10]
    mov [bp-FMT_DESTINATION], ax
.begin:
    lea si, [bp+si+6]
    mov [bp-FMT_ARGUMENTS], si
    mov si, [si]
    mov word [bp-FMT_TOTAL], 0
.next:
    lodsb
    test al, al
    jz .finish
    cmp al, '%'
    jne .literal
    cmp byte [si], '%'
    jne .field
    inc si
.literal:
    call .put
    jmp .next
.field:
    call format_spec
    jc .bad_format
    mov dl, al
    and dl, 0x80
    mov [bp-FMT_WIDE], dl
    and al, 0x7f
    mov [bp-FMT_FLAGS], ax
    test ah, FMT_WIDTH_ARG
    jz .width
    call .arg
    mov bx, dx
    test bx, bx
    jns .width
    neg bx
    jo .bad_format
    or byte [bp-FMT_FLAGS+1], FMT_LEFT
.width:
    mov [bp-FMT_WIDTH], bx
    test ah, FMT_PREC_ARG
    jz .precision
    call .arg
    mov cx, dx
.precision:
    mov [bp-FMT_PRECISION], cx
    xor di, di
    call .arg
    test ah, FMT_LONG
    jz .value
    mov di, dx
    call .arg
    xchg dx, di
    cmp byte [bp-FMT_WIDE], 0
    je .value
    push dx
    call .arg
    mov [bp-FMT_UPPER], dx
    call .arg
    mov [bp-FMT_UPPER+2], dx
    pop dx
.value:
    push si
    call .render
    pop si
    jmp .next
.bad_format:
    mov word [bp-FMT_TOTAL], -1
.finish:
    cmp byte [bp-FMT_STREAM], 0
    jne .return
    cmp word [bp-FMT_ROOM], 0
    je .return
    mov bx, [bp-FMT_DESTINATION]
    mov byte [bx], 0
.return:
    mov ax, [bp-FMT_TOTAL]
    leave
    retf

.arg:
    push bx
    sub word [bp-FMT_ARGUMENTS], 2
    mov bx, [bp-FMT_ARGUMENTS]
    mov dx, [bx]
    pop bx
    ret

.render:
    xor cx, cx
    mov [bp-FMT_PREFIX], cx
    mov [bp-FMT_ZEROES], cx
    lea si, [bp-FMT_DIGITS]
    cmp al, 's'
    je .string
    cmp al, 'c'
    jne .integer
    mov [si], dl
    inc cx
    jmp .text
.string:
    mov si, dx
    mov bx, [bp-FMT_PRECISION]
    test bx, bx
    jns .measure
    mov bx, 32767
.measure:
    cmp cx, bx
    jae .text
    cmp byte [si], 0
    je .text
    inc si
    inc cx
    jmp .measure
.text:
    cmp byte [bp-FMT_FLAGS], 's'
    jne .text_flags
    mov si, dx
.text_flags:
    and byte [bp-FMT_FLAGS+1], ~FMT_ZERO & 255
    jmp .padding

.integer:
    mov bx, 10
    cmp al, 'o'
    jne .hex_base
    mov bl, 8
.hex_base:
    or al, 0x20
    cmp al, 'x'
    jne .signed
    mov bl, 16
    test ah, FMT_ALT
    jz .unsigned
    mov cx, dx
    or cx, di
    jnz .hex_prefix
    call .upper_nonzero
    jz .unsigned
.hex_prefix:
    mov ah, [bp-FMT_FLAGS]
    mov al, '0'
    mov [bp-FMT_PREFIX], ax
    jmp .unsigned
.signed:
    cmp al, 'd'
    je .sign
    cmp al, 'i'
    jne .unsigned
.sign:
    cmp byte [bp-FMT_WIDE], 0
    jne .wide_sign
    test ah, FMT_LONG
    jnz .long_sign
    test dx, dx
    jns .positive
    neg dx
    jmp short .negative
.long_sign:
    test di, di
    jns .positive
    neg di
    neg dx
    sbb di, 0
    jmp short .negative
.wide_sign:
    test word [bp-FMT_UPPER+2], 0x8000
    jz .positive
    not word [bp-FMT_UPPER+2]
    not word [bp-FMT_UPPER]
    not di
    not dx
    add dx, 1
    adc di, 0
    adc word [bp-FMT_UPPER], 0
    adc word [bp-FMT_UPPER+2], 0
.negative:
    mov byte [bp-FMT_PREFIX], '-'
    jmp .unsigned
.positive:
    test ah, FMT_PLUS
    jz .space_sign
    mov byte [bp-FMT_PREFIX], '+'
    jmp .unsigned
.space_sign:
    test ah, FMT_SPACE
    jz .unsigned
    mov byte [bp-FMT_PREFIX], ' '
.unsigned:
    xor cx, cx
    add si, 22
    mov ax, dx
    test di, di
    jnz .digit
    test ax, ax
    jnz .digit
    call .upper_nonzero
    jnz .digit
    cmp word [bp-FMT_PRECISION], 0
    je .integer_ready
.digit:
    xor dx, dx
    cmp byte [bp-FMT_WIDE], 0
    je .pair
    push ax
    mov ax, [bp-FMT_UPPER+2]
    div bx
    mov [bp-FMT_UPPER+2], ax
    mov ax, [bp-FMT_UPPER]
    div bx
    mov [bp-FMT_UPPER], ax
    pop ax
    jmp short .high_word
.pair:
    test di, di
    jz .low_word
.high_word:
    ; Divide the high word first to keep the low-word quotient in AX.
    xchg ax, di
    div bx
    xchg ax, di
.low_word:
    div bx
    add dl, '0'
    cmp dl, '9'
    jbe .store_digit
    add dl, 'a'-'9'-1
    cmp byte [bp-FMT_FLAGS], 'X'
    jne .store_digit
    and dl, ~0x20 & 255
.store_digit:
    dec si
    mov [si], dl
    inc cx
    test di, di
    jnz .digit
    test ax, ax
    jnz .digit
    call .upper_nonzero
    jnz .digit
.integer_ready:
    mov ax, [bp-FMT_PRECISION]
    test ax, ax
    js .octal
    and byte [bp-FMT_FLAGS+1], ~FMT_ZERO & 255
    sub ax, cx
    jle .octal
    mov [bp-FMT_ZEROES], ax
.octal:
    cmp bl, 8
    jne .padding
    test byte [bp-FMT_FLAGS+1], FMT_ALT
    jz .padding
    cmp word [bp-FMT_ZEROES], 0
    jne .padding
    jcxz .octal_prefix
    cmp byte [si], '0'
    je .padding
.octal_prefix:
    mov byte [bp-FMT_PREFIX], '0'
.padding:
    mov bx, [bp-FMT_WIDTH]
    sub bx, cx
    sub bx, [bp-FMT_ZEROES]
    jle .pad_min
    cmp byte [bp-FMT_PREFIX], 0
    je .pad_min
    dec bx
    cmp byte [bp-FMT_PREFIX+1], 0
    je .pad_min
    dec bx
.pad_min:
    test bx, bx
    jns .pad_ready
    xor bx, bx
.pad_ready:
    mov [bp-FMT_PADDING], bx
    test byte [bp-FMT_FLAGS+1], FMT_LEFT
    jnz .emit_prefix
    test byte [bp-FMT_FLAGS+1], FMT_ZERO
    jz .right
    add [bp-FMT_ZEROES], bx
    jmp .emit_prefix
.right:
    call .spaces
.emit_prefix:
    mov ax, [bp-FMT_PREFIX]
    test al, al
    jz .emit_zeroes
    call .put
    mov al, ah
    test al, al
    jz .emit_zeroes
    call .put
.emit_zeroes:
    mov bx, [bp-FMT_ZEROES]
    mov al, '0'
    call .repeat
    jcxz .left
.bytes:
    lodsb
    call .put
    loop .bytes
.left:
    test byte [bp-FMT_FLAGS+1], FMT_LEFT
    jz .field_done
    mov bx, [bp-FMT_PADDING]
.spaces:
    mov al, ' '
.repeat:
    test bx, bx
    jz .field_done
    call .put
    dec bx
    jmp .repeat
.field_done:
    ret

.upper_nonzero:
    cmp byte [bp-FMT_WIDE], 0
    je .upper_done
    push ax
    mov ax, [bp-FMT_UPPER]
    or ax, [bp-FMT_UPPER+2]
    pop ax
.upper_done:
    ret

; Preserve all registers used by the field emitter. Count logical bytes
; even when a bounded destination has filled.
.put:
    cmp word [bp-FMT_TOTAL], 0
    js .put_done
    inc word [bp-FMT_TOTAL]
    js .put_error
    cmp byte [bp-FMT_STREAM], 0
    jne .write
    cmp word [bp-FMT_ROOM], 1
    jbe .put_done
    dec word [bp-FMT_ROOM]
    push bx
    mov bx, [bp-FMT_DESTINATION]
    mov [bx], al
    inc word [bp-FMT_DESTINATION]
    pop bx
.put_done:
    ret
.write:
    pusha
    mov bx, [bp-FMT_STREAM]
    dec bx
    mov cx, 1
    push ax
    mov dx, sp
.retry:
    sys SYS_FD_WRITE
    test ax, ax
    js .write_error
    jnz .progress
    sys SYS_YIELD
    jmp .retry
.progress:
    add dx, ax
    sub cx, ax
    jnz .retry
    pop ax
    popa
    ret
.write_error:
    or byte [bx+WORKER_STDIO_FLAGS], STDIO_ERROR
    pop ax
    popa
.put_error:
    mov word [bp-FMT_TOTAL], -1
    ret

%include "format-spec.inc"
