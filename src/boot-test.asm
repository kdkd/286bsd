; Floppy loader. Construct the few DOS PSP fields the COM needs.
cpu 286
bits 16
org 0x7c00

%define COM_SEGMENT 0x1000
%ifdef FLOPPY_STORE
    %include "floppy-defs.inc"
%endif
%ifdef FLOPPY_SOURCE
    %include "abi.inc"
%endif
%ifdef FLOPPY_1200
    %define FLOPPY_TRACK_SECTORS 15
    %define FLOPPY_SECTORS 2400
%else
    %define FLOPPY_TRACK_SECTORS 18
    %define FLOPPY_SECTORS 2880
%endif

    jmp 0:start
start:
    cli
    xor ax, ax
    mov ss, ax
    mov sp, 0x7c00
    mov ds, ax
    sti
    mov [drive], dl
    mov ax, COM_SEGMENT
    mov es, ax
    mov bx, 0x100
    mov si, 1                  ; zero-based LBA after the boot sector
.read:
    mov ax, si
    xor dx, dx
    mov cx, FLOPPY_TRACK_SECTORS
    div cx
    mov cx, dx
    inc cl
    mov dh, al
    and dh, 1
    shr ax, 1
    mov ch, al
    mov dl, [drive]
    mov ax, 0x0201
    push bx
    push si
    int 0x13
    pop si
    pop bx
    jc .failed
    add bx, 512
    inc si
%ifdef FLOPPY_END
    ; A guest build emits just the boot sector. FLOPPY_END is the first
    ; sector beyond the padded COM payload, which begins at LBA 1.
    %if FLOPPY_END < 2 || FLOPPY_END > 128
        %error FLOPPY_END must be between 2 and 128
    %endif
    %if FLOPPY_END < 128
        cmp si, byte FLOPPY_END
    %else
        cmp si, strict word FLOPPY_END
    %endif
%else
    cmp si, 1+(payload_end-payload+511)/512
%endif
    jb .read

    cli
%ifdef FLOPPY_STORE
    cmp byte [drive], 0
    jne .failed
%endif
    mov ax, COM_SEGMENT
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xfffe
%ifdef FLOPPY_STORE
    mov word [0], FD_BOOT_MAGIC
%endif
    mov word [2], 0x9f00
    sti
    jmp COM_SEGMENT:0x100
.failed:
    mov ax, 0x0e45
    int 0x10
    cli
    hlt
.hang:
    jmp short .hang

drive: db 0
times 510-($-$$) db 0
dw 0xaa55
%ifndef FLOPPY_END
payload:
%ifndef COM_PAYLOAD
    %define COM_PAYLOAD "build/286BSD.COM"
%endif
incbin COM_PAYLOAD
payload_end:
%ifdef FLOPPY_STORE
    %if payload_end-payload > (FD_BOOT_SECTORS-1)*512
        %error Floppy kernel overlaps the snapshot volume
    %endif
times FD_BOOT_SECTORS*512-($-$$) db 0
db FD_VOLUME_MAGIC,0
%endif
%ifdef FLOPPY_SOURCE
times (FD_BOOT_SECTORS+SRCFS_LBA)*512-($-$$) db 0
incbin FLOPPY_SOURCE
%endif
times FLOPPY_SECTORS*512-($-$$) db 0
%endif
