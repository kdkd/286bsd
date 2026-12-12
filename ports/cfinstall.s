bits 16
cpu 286
org 511

%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define CF_VT_SWAP 1
%define CF_RAW_SLOT_TOOL 1
%include "abi.inc"

%define SECTOR_SIZE 512
%define COPY_SIZE SECTOR_SIZE

    jmp start
%include "spool-pack.inc"

start:

    cld
    call pack_link_info
    call pack_boot
    call pack_shell
    call pack_runtime

    ; Invalidate the previous candidate before changing any of its data.
    mov di, data_buffer
    xor ax, ax
    mov cx, SECTOR_SIZE/2
    rep stosw
    mov ax, CF_BOOT_LBA
    mov dx, data_buffer
    call raw_write_sector

    ; The root catalog comes from stock. The linked kernel verifies its
    ; digest on boot and uses the same immutable root and source extents.
    mov si, CF_NET_CATALOG_LBA
.catalog:
    mov ax, si
    mov dx, data_buffer
    call pack_read_target
    mov ax, si
    call raw_write_sector
    inc si
    cmp si, CF_NET_RUNTIME_LBA
    jb .catalog

    mov bp, patches+PATCH_BYTES
.patch:
    mov ax, [bp+PATCH_LBA]
    cmp ax, CF_SHELL_LBA
    je .shell_header
    mov [target_sector], ax
    call pack_begin_payload
    xor si, si
.payload:
    push si
    call pack_fill
    pop bx
    call pack_sum_words
    mov si, bx
    mov ax, [target_sector]
    mov dx, data_buffer
    call raw_write_sector
    inc word [target_sector]
    cmp word [sectors_left], 0
    jne .payload
    call raw_artifact_close
    cmp si, [bp+PATCH_SUM]
    jne pack_bad_payload
    jmp .advance
.shell_header:
    mov dx, shell_header
    call raw_write_sector
.advance:
    add bp, PATCH_BYTES
    cmp bp, [patch_end]
    jb .patch

    ; Publish the boot signature only after every other sector is saved.
    mov ax, CF_BOOT_LBA
    mov dx, boot_header
    call raw_write_sector
    mov dx, installed_msg
    call print
    xor ax, ax
    ret

pack_read_target:
    pusha
    mov cx, ax
    call raw_sector
    popa
    ret
raw_write_sector:
    pusha
    mov cx, ax
    or cx, 0x8000
    call raw_sector
    popa
    ret
raw_sector:
    mov ax, SYS_DISKCTL
    mov bx, DISKCTL_BOOT_SLOT
    int 0x80
    test ax, ax
    jne io_error
    ret

; SI is a fixed build file name. Return its exact length and file identity.
pack_artifact:
    push si
    call raw_artifact_open
    mov bx, [image_handle]
    mov dx, stat_buffer
    mov ax, SYS_FSTAT
    int 0x80
    test ax, ax
    jne pack_bad_payload
    mov ax, [stat_buffer]
    and ax, ST_TYPE_MASK
    cmp ax, ST_TYPE_FILE
    jne pack_bad_payload
    cmp word [stat_buffer+4], 0
    jne pack_bad_payload
    mov ax, [stat_buffer+2]
    test ax, ax
    jz pack_bad_payload
    call raw_artifact_close
    pop dx
    ret

raw_artifact_open:
    pusha
    mov bx, si
    mov di, filename
    mov si, directory
    mov cx, directory_end-directory
    rep movsb
    mov si, bx
    ; Copy the caller's fixed basename after the build directory.
.name:
    lodsb
    stosb
    test al, al
    jnz .name
    mov ax, SYS_FD_OPEN
    xor cx, cx
    mov dx, filename
    int 0x80
    test ax, ax
    js io_error
    mov [image_handle], ax
    popa
    ret

raw_artifact_close:
    pusha
    mov ax, SYS_FD_CLOSE
    mov bx, [image_handle]
    int 0x80
    test ax, ax
    jne io_error
    popa
    ret

pack_read_kernel:
    pusha
    mov [seek_offset], ax
    mov si, pack_kernel_name
    call raw_artifact_open
    mov ax, SYS_LSEEK32
    mov bx, [image_handle]
    mov dx, seek_offset
    xor cx, cx
    int 0x80
    test ax, ax
    js io_error
    popa
    call read_exact
    jmp raw_artifact_close

read_exact:
    pusha
    mov bx, [image_handle]
.next:
    mov ax, SYS_FD_READ
    int 0x80
    test ax, ax
    jle io_error
    add dx, ax
    sub cx, ax
    jnz .next
    popa
    ret

io_error:
    mov dx, io_msg
failed:
    call print
    ; Exit directly since a failure can occur under an arbitrary call depth.
    mov bx, 1
    mov ax, SYS_EXIT
    int 0x80

print:
    mov si, dx
    xor cx, cx
.next:
    lodsb
    cmp al, '$'
    je .write
    inc cx
    jmp .next
.write:
    mov bx, 1
    mov ax, SYS_FD_WRITE
    int 0x80
    ret


volume_magic db "286BSD-SWAP-v1",0
volume_magic_end:
directory db "/spool/net-obj/"
directory_end:
installed_msg db "The alternate CF boot slot is ready. Reboot to use it.",13,10,'$'
io_msg db "cfinstall: cannot access the build files or alternate CF slot",13,10,'$'
target_sector dw 0
image_handle dw 0
volume_sectors dw CF_SHELL_BUILD_END
seek_offset dw 0,0
stat_buffer times STAT_BYTES db 0
filename times 32 db 0

; The installer needs neither literals nor redirected worker input.
data_buffer equ WORKER_EXT+512
boot_header equ data_buffer+SECTOR_SIZE
shell_header equ boot_header+SECTOR_SIZE
first_bank equ shell_header
%if shell_header+SECTOR_SIZE > data_buffer+FILE_CAPACITY+1+WORKER_PIPE_BYTES
    %error The installer buffers exceed the private worker area
%endif
kernel_footer times LINK_FOOTER_BYTES db 0
linked_overlays times PACK_LAYOUT_MAX*LINK_OVERLAY_BYTES db 0
patches times PACK_PATCHES*PATCH_BYTES db 0
