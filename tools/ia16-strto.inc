; The near cdecl ABI returns a long in DX:AX.
%define STRTO_FLAGS -8
%define STRTO_FIRST -10
%define STRTO_LOW -12
%define STRTO_HIGH -14
%define STRTO_UNSIGNED 1
%define STRTO_NEGATIVE 2
%define STRTO_OVERFLOW 4

section .text.abs progbits alloc exec nowrite align=1
global $abs
$abs:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    test ax, ax
    jns .done
    neg ax
.done:
    pop bp
    ret

section .text.labs progbits alloc exec nowrite align=1
global labs
labs:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    mov dx, [bp+6]
    test dx, dx
    jns .done
    neg dx
    neg ax
    sbb dx, 0
.done:
    pop bp
    ret

section .text.atol progbits alloc exec nowrite align=1
global atol
atol:
    push bp
    mov bp, sp
    push byte 10
    push byte 0
    push word [bp+4]
    call strtol
    leave
    ret

section .text.strto progbits alloc exec nowrite align=1
global strtol, strtoul
strtol:
    xor ax, ax
    jmp short ia16_strto
strtoul:
    mov ax, STRTO_UNSIGNED
ia16_strto:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    sub sp, 8
    mov [bp+STRTO_FLAGS], ax
    xor ax, ax
    mov [bp+STRTO_LOW], ax
    mov [bp+STRTO_HIGH], ax
    mov si, [bp+4]
    mov bx, [bp+8]
    test bx, bx
    jz .space
    cmp bx, 2
    jb .bad_base
    cmp bx, 36
    ja .bad_base
.space:
    mov al, [si]
    cmp al, ' '
    je .advance
    cmp al, 9
    jb .sign
    cmp al, 13
    ja .sign
.advance:
    inc si
    jmp .space
.sign:
    cmp al, '-'
    jne .plus
    or word [bp+STRTO_FLAGS], STRTO_NEGATIVE
    inc si
    jmp .base
.plus:
    cmp al, '+'
    jne .base
    inc si
.base:
    cmp bx, 16
    je .hex_prefix
    test bx, bx
    jnz .start
    mov bx, 10
    cmp byte [si], '0'
    jne .start
    mov bx, 8
.hex_prefix:
    cmp byte [si], '0'
    jne .start
    mov al, [si+1]
    or al, 0x20
    cmp al, 'x'
    jne .start
    mov al, [si+2]
    call .digit_value
    cmp al, 16
    jae .start
    mov bx, 16
    add si, 2
.start:
    mov [bp+STRTO_FIRST], si
.digit:
    mov al, [si]
    call .digit_value
    cmp ax, bx
    jae .end_digits
    inc si
    test word [bp+STRTO_FLAGS], STRTO_OVERFLOW
    jnz .digit
    push ax
    mov ax, [bp+STRTO_HIGH]
    mul bx
    test dx, dx
    jnz .drop_digit
    mov di, ax
    mov ax, [bp+STRTO_LOW]
    mul bx
    add dx, di
    jc .drop_digit
    pop di
    add ax, di
    adc dx, 0
    jc .overflow
    mov [bp+STRTO_LOW], ax
    mov [bp+STRTO_HIGH], dx
    jmp .digit
.drop_digit:
    pop ax
.overflow:
    or word [bp+STRTO_FLAGS], STRTO_OVERFLOW
    jmp .digit
.end_digits:
    cmp si, [bp+STRTO_FIRST]
    je .no_digits
    test word [bp+STRTO_FLAGS], STRTO_OVERFLOW
    jnz .range
    mov ax, [bp+STRTO_LOW]
    mov dx, [bp+STRTO_HIGH]
    test word [bp+STRTO_FLAGS], STRTO_UNSIGNED
    jnz .sign_result
    cmp dx, 0x8000
    jb .sign_result
    ja .range
    test ax, ax
    jnz .range
    test word [bp+STRTO_FLAGS], STRTO_NEGATIVE
    jz .range
.sign_result:
    test word [bp+STRTO_FLAGS], STRTO_NEGATIVE
    jz .end_pointer
    neg ax
    adc dx, 0
    neg dx
    jmp short .end_pointer
.range:
    mov word [errno], 34       ; ERANGE
    mov ax, -1
    mov dx, ax
    test word [bp+STRTO_FLAGS], STRTO_UNSIGNED
    jnz .end_pointer
    mov dx, 0x7fff
    test word [bp+STRTO_FLAGS], STRTO_NEGATIVE
    jz .end_pointer
    xor ax, ax
    inc dx
    jmp short .end_pointer
.bad_base:
    mov word [errno], 22       ; EINVAL
.no_digits:
    mov si, [bp+4]
    xor ax, ax
    xor dx, dx
.end_pointer:
    mov di, [bp+6]
    test di, di
    jz .return
    mov [di], si
.return:
    add sp, 8
    pop di
    pop si
    pop bx
    pop bp
    ret

.digit_value:
    xor ah, ah
    sub al, '0'
    cmp al, 9
    jbe .value
    add al, '0'
    and al, 0xdf
    sub al, 'A'
    cmp al, 'Z'-'A'
    ja .invalid
    add al, 10
.value:
    ret
.invalid:
    mov al, 255
    ret

section .bss.errno nobits alloc noexec write align=2
global errno
errno resw 1
