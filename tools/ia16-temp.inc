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

section .text.tmpfile progbits alloc exec nowrite align=1
global tmpfile
tmpfile:
    push bp
    mov bp, sp
    push bx
    push si
    sub sp, IA16_TEMP_PATH_MAX+6 ; Path and a struct stat.
    mov si, sp
    push word .variable
    call getenv
    pop dx
    mov bx, ax
    test bx, bx
    jz .disk_default
    cmp byte [bx], 0
    jne .copy
.default:
    mov bx, .directory
    jmp .copy
.disk_default:
    lea ax, [si+IA16_TEMP_PATH_MAX]
    push ax
    push word .disk_directory
    call stat
    add sp, 4
    test ax, ax
    jnz .default
    mov ax, [si+IA16_TEMP_PATH_MAX]
    and ax, IA16_TEMP_TYPE_MASK
    cmp ax, IA16_TEMP_TYPE_DIR
    jne .default
    mov bx, .disk_directory
.copy:
    push byte IA16_TEMP_PATH_MAX
    push bx
    push si
    call strlcpy
    add sp, 6
    cmp ax, IA16_TEMP_PATH_MAX
    jae .too_long
    mov bx, si
    add bx, ax
    cmp byte [bx-1], '/'
    mov bx, .template
    jne .append
    inc bx
.append:
    push byte IA16_TEMP_PATH_MAX
    push bx
    push si
    call strlcat
    add sp, 6
    cmp ax, IA16_TEMP_PATH_MAX
    jae .too_long
    push si
    call mkstemp
    pop dx
    test ax, ax
    js .failed
    mov bx, ax
    push si
    call unlink
    pop dx
    test ax, ax
    jnz .unlink_failed
    mov byte [bx+IA16_STREAM_FLAGS], 0
    lea ax, [bx+1]              ; A FILE pointer encodes the descriptor plus one.
    jmp .return
.unlink_failed:
    push bx
    call close
    pop dx
    mov word [errno], 5          ; EIO
    jmp .failed
.too_long:
    mov word [errno], 63         ; ENAMETOOLONG
.failed:
    xor ax, ax
.return:
    add sp, IA16_TEMP_PATH_MAX+6
    pop si
    pop bx
    pop bp
    ret

section .rodata.tmpfile progbits alloc noexec nowrite align=1
.variable db "TMPDIR",0
.directory db "/tmp",0
.disk_directory db "/usr/tmp",0
.template db "/.tmp.XXXXXX",0
