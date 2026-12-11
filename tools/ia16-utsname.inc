; The period BSD ABI uses five 32-byte fields in struct utsname.
%define UTS_FIELD_BYTES 32
%if UTS_FIELD_BYTES != HOSTNAME_BYTES
    %error Hostname and uname field widths differ
%endif

section .text.gethostname progbits alloc exec nowrite align=1
global gethostname
gethostname:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    sub sp, HOSTNAME_BYTES
    mov di, [bp+4]
    test di, di
    jz .bad_address
    mov dx, sp
    xor bx, bx
    sys SYS_HOSTNAME
    test ax, ax
    js .bad_address
    mov si, sp
    cmp byte [si], 0
    jne .copy
    mov si, ia16_default_hostname
.copy:
    mov cx, [bp+6]
    jcxz .short
    cld
.byte:
    lodsb
    mov [di], al
    inc di
    test al, al
    loopne .byte
    jnz .short
    xor ax, ax
    jmp .return
.short:
    mov ax, 12                   ; ENOMEM
    jmp .error
.bad_address:
    mov ax, 14                   ; EFAULT
.error:
    mov [errno], ax
    mov ax, -1
.return:
    add sp, HOSTNAME_BYTES
    pop di
    pop si
    pop bx
    pop bp
    ret

section .text.uname progbits alloc exec nowrite align=1
global uname
uname:
    push bp
    mov bp, sp
    push si
    push di
    mov di, [bp+4]
    test di, di
    jz .bad_address
    lea ax, [di+UTS_FIELD_BYTES]
    push byte UTS_FIELD_BYTES
    push ax
    call gethostname
    add sp, 4
    test ax, ax
    js .return
    mov dx, di
    mov si, ia16_uname_fields
.field:
    lodsb
    cmp al, 0xff
    je .done
    xor ah, ah
    mov di, dx
    add di, ax
.byte:
    lodsb
    mov [di], al
    inc di
    test al, al
    jnz .byte
    jmp .field
.bad_address:
    mov word [errno], 14          ; EFAULT
    mov ax, -1
    jmp .return
.done:
    xor ax, ax
.return:
    pop di
    pop si
    pop bp
    ret

section .rodata.hostname progbits alloc noexec nowrite align=1
ia16_default_hostname db BSD_DEFAULT_HOSTNAME,0

section .rodata.utsname progbits alloc noexec nowrite align=1
ia16_uname_fields:
    db 0, BSD_SYSNAME,0
    db 2*UTS_FIELD_BYTES, BSD_RELEASE,0
    db 3*UTS_FIELD_BYTES, BSD_SYSNAME," ",BSD_RELEASE,BSD_VERSION_SUFFIX,0
    db 4*UTS_FIELD_BYTES, BSD_MACHINE,0
    db 0xff
