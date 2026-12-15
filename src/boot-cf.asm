; Standalone CF boot sector. The image generator fills the first MBR entry.
cpu 286
bits 16
org 0x7c00
%include "cf-boot-defs.inc"

%macro fail_unless 1
    %1 %%ok
    jmp near failed
%%ok:
%endmacro

    jmp 0:start
start:
    cli
    xor ax, ax
    mov ss, ax
    mov sp, 0x7c00
    mov ds, ax
    cld
    sti
    mov [drive], dl
    mov ah, 8
    push ds
    int 0x13
    pop ds
    fail_unless jnc
    and cx, byte 63
    fail_unless jnz
    mov [sectors], cx
    xor ax, ax
    mov al, dh
    inc ax
    mov [heads], ax

    cmp byte [partition+4], 0xda
    fail_unless je
    cmp word [partition+10], byte 0
    fail_unless je
    mov si, [partition+8]
    test si, si
    fail_unless jnz
    add si, CF_BOOT_LBA
    fail_unless jnc
    mov ax, CF_BOOT_COM_SEGMENT
    mov es, ax
    cmp word [partition+12], CF_SLOT_VOLUME
    jne .stock
    cmp word [partition+14], byte 0
    jne .stock
    mov ah, 2
    push ds
    push es
    int 0x16
    pop es
    pop ds
    test al, 3
    jnz .stock
    add si, CF_SLOT_OFFSET
    jc .fallback
    call load_kernel
    jnc .alternate
.fallback:
    sub si, CF_SLOT_OFFSET
.stock:
    xor bp, bp
    call load_kernel
    fail_unless jnc
    jmp short .start
.alternate:
    mov bp, CF_SLOT_OFFSET
.start:
    ; Supply the available paragraph limit and the chosen block to the COM.
    xor ax, ax
    xor di, di
    mov cx, 128
    rep stosw
    mov word [es:0], CF_BOOT_PSP_MAGIC
    mov [es:4], bp
    push es
    int 0x12
    pop es
    shl ax, 6
    mov [es:2], ax
    cli
    mov ax, CF_BOOT_COM_SEGMENT
    mov ds, ax
    mov ss, ax
    mov sp, 0xfffe
    sti
    jmp CF_BOOT_COM_SEGMENT:0x100

; SI selects a boot header. Return it unchanged if this slot is unreadable.
load_kernel:
    push si
    xor bx, bx
    mov ax, si
    call read_sec
    jc .error
    push si
    mov si, boot_magic
    xor di, di
    mov cx, BOOT_MAGIC_LEN
    repe cmpsb
    pop si
    jne .error
    test byte [es:CF_BOOT_FLAGS], CF_BOOT_DOS_ONLY
    jnz .error
    mov cx, [es:16]
    jcxz .error
    cmp cx, byte CF_BOOT_MAX
    ja .error
    mov ax, si
    add ax, cx
    jc .error
    cmp word [partition+14], byte 0
    jne .load
    sub ax, [partition+8]
    cmp ax, [partition+12]
    jae .error
.load:
    mov bx, 0x100
.next:
    inc si
    mov ax, si
    call read_sec
    jc .error
    add bx, 512
    loop .next
    mov di, 0x100
    mov cx, [es:16]
    shl cx, 8
    xor ax, ax
.checksum:
    rol ax, 1
    add ax, [es:di]
    add di, byte 2
    loop .checksum
    cmp ax, [es:18]
    jne .error
    pop si
    clc
    ret
.error:
    pop si
    stc
    ret

failed:
    mov si, error_message
.print:
    lodsb
    test al, al
    jz .halt
    mov ah, 0x0e
    mov bx, 7
    int 0x10
    jmp short .print
.halt:
    cli
    hlt
    jmp short .halt

; Read a 16-bit LBA using the BIOS geometry and one-sector CHS reads.
; Preserving registers and segment selectors keeps the transfer loop local.
read_sec:
    pusha
    xor dx, dx
    div word [sectors]
    inc dx
    mov cx, dx
    xor dx, dx
    div word [heads]
    cmp ax, 1023
    ja .range
    mov ch, al
    shl ah, 6
    or cl, ah
    mov dh, dl
    mov dl, [drive]
    mov ax, 0x0201
    push ds
    push es
    int 0x13
    pop es
    pop ds
    popa
    ret
.range:
    popa
    stc
    ret

drive: db 0
sectors: dw 0
heads: dw 0
boot_magic: db "286BSD-BOOT-v1",0
BOOT_MAGIC_LEN equ $-boot_magic
error_message: db "286BSD CF boot failed",13,10,0

times 446-($-$$) db 0
partition: times 4*16 db 0
dw 0xaa55
