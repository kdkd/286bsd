section .text.mkstemp progbits alloc exec nowrite align=1
global mkstemp, mkstemps, mkdtemp
mkstemp:
    xor al, al
    jmp temp_create
mkstemps:
    mov al, 1
    jmp temp_create
mkdtemp:
    mov al, 2
temp_create:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    sub sp, 12                 ; Seed, retry count, struct stat, and mode.
    mov [bp-18], al
    mov si, [bp+4]
    test si, si
    jz .invalid
    push si
    call strlen
    pop dx
    cmp byte [bp-18], 1
    jne .suffix_ready
    mov cx, [bp+6]
    test cx, cx
    js .invalid
    sub ax, cx
    jc .invalid
.suffix_ready:
    cmp ax, 6
    jb .invalid
    lea di, [si-6]
    add di, ax
    cmp word [di], 'XX'
    jne .invalid
    cmp word [di+2], 'XX'
    jne .invalid
    cmp word [di+4], 'XX'
    jne .invalid

    call getpid
    mov bx, ax
    mov ax, IA16_TEMP_MONOTONIC
    int IA16_TEMP_SYSCALL
    xor ax, bx
    xor ax, cx
    xor ax, dx
    mov [bp-8], ax
    mov word [bp-10], 64
.attempt:
    mov bx, ia16_temp_alphabet
    mov si, di
    mov dx, [bp-8]
    mov cx, 6
.digit:
    imul dx, dx, 25173
    add dx, 13849
    mov ax, dx
    shr ax, 11
    xlatb
    mov [si], al
    inc si
    loop .digit
    mov [bp-8], dx

    cmp byte [bp-18], 2
    je .make_directory
    push word 0o600
    push word IA16_TEMP_OPEN
    push word [bp+4]
    call open
    add sp, 6
    test ax, ax
    jns .done
    jmp .collision
.make_directory:
    push word 0o700
    push word [bp+4]
    call mkdir
    add sp, 4
    test ax, ax
    jnz .collision
    mov ax, [bp+4]
    jmp .done

.collision:
    ; Creation can also fail for a missing parent or a full volume.
    lea ax, [bp-16]
    push ax
    push word [bp+4]
    call stat
    add sp, 4
    test ax, ax
    js .io_error
    dec word [bp-10]
    jnz .attempt
    mov ax, 17                  ; EEXIST
    jmp .restore_template
.io_error:
    mov ax, 5                   ; EIO
.restore_template:
    mov word [di], 'XX'
    mov word [di+2], 'XX'
    mov word [di+4], 'XX'
    jmp .error
.invalid:
    mov ax, 22                  ; EINVAL
.error:
    mov [errno], ax
    mov ax, -1
    cmp byte [bp-18], 2
    jne .done
    xor ax, ax
.done:
    add sp, 12
    pop di
    pop si
    pop bx
    pop bp
    ret

section .rodata.ia16_temp_alphabet progbits alloc noexec nowrite align=1
ia16_temp_alphabet db "0123456789abcdefghijklmnopqrstuv"
