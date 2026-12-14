bits 16
cpu 286
org 0x100

%define CF_ROOT 1
%define CF_VT_SWAP 1
%include "abi.inc"

%define SECTOR_SIZE 512
%define COPY_SIZE 8192
%define GENERATION 16
%define BANK_CHECKSUM 18
%define MOVE_CHECKSUM 16
%define PATH_LIMIT 56

start:
    push cs
    pop ds
    push cs
    pop es
    cld
    cmp sp, buffer_end+128
    jb no_memory
    mov si, 0x81
    xor bx, bx
    mov bl, [0x80]
    cmp bx, 126
    ja usage
    mov byte [si+bx], 0
    call argument
    cmp byte [bx], '/'
    jne .extract
    cmp byte [bx+2], 0
    jne .extract
    mov al, [bx+1]
    or al, 0x20
    cmp al, 'p'
    je pack_image
    cmp al, 'n'
    je pack_net_image
    cmp al, 'i'
    je pack_install_image
    cmp al, 'u'
    je update_image
    cmp al, 'r'
    je refresh_image
    cmp al, 'c'
    je check_image
.extract:
    mov [image_name], dx
    call argument
    mov [path_next], dx
    call argument
    mov [output_name], dx
    call skip_spaces
    cmp byte [si], 0
    jne usage
    call check_path
    call open_image

.component:
    call next_component
    call find_entry
    cmp word [path_next], 0
    je .file
    test byte [found_type], SPOOL_DIR
    jz missing_entry
    mov al, [found_slot]
    mov [parent_slot], al
    mov ax, [found_id]
    mov [parent_id], ax
    jmp .component
.file:
    test byte [found_type], SPOOL_DIR
    jnz missing_entry
    mov ax, [found_lba]
    call seek_sector
    call export_file
    mov dx, exported_msg
    mov ah, 9
    int 0x21
    mov ax, 0x4c00
    int 0x21

check_image:
    call argument
    mov [image_name], dx
    call skip_spaces
    cmp byte [si], 0
    jne usage
    call open_image
    call check_boot
    call check_catalog
    mov dx, checked_msg
    mov ah, 9
    int 0x21
    mov ax, 0x4c00
    int 0x21

check_boot:
    mov ax, CF_BOOT_LBA
    mov dx, boot_header
    call read_sector
    mov si, pack_boot_magic
    mov di, boot_header
    mov cx, pack_boot_magic_end-pack_boot_magic
    repe cmpsb
    jne boot_header_error
    mov ax, [boot_header+16]
    dec ax
    cmp ax, CF_BOOT_MAX-1
    ja boot_header_error
    inc ax
    mov [sectors_left], ax
    xor bx, bx
.chunk:
    push bx
    call pack_next_chunk
    mov dx, data_buffer
    call read_exact
    pop bx
    call pack_sum_words
    cmp word [sectors_left], 0
    jne .chunk
    cmp bx, [boot_header+18]
    jne boot_checksum_error
    ret

; Save the active banks consecutively so a slot number indexes its record.
check_catalog:
    mov word [group_lba], CF_SPOOL_LBA
    mov di, data_buffer
.group:
    push di
    call active_spool_bank
    pop di
    test bx, bx
    jz invalid_image
    mov si, bx
    mov cx, SECTOR_SIZE/2
    rep movsw
    add word [group_lba], SPOOL_GROUP_SECTORS
    mov ax, [group_lba]
    cmp ax, [past_groups]
    jae .records
    cmp byte [spool_format], '0'+SPOOL_FORMAT_WIDE
    je .group
    cmp ax, CF_SPOOL_LBA+SPOOL_GROUPS*SPOOL_GROUP_SECTORS
    jb .group
.records:
    mov [catalog_end], di
    mov bx, data_buffer+SPOOL_RECORD
.record:
    lea ax, [bx-data_buffer]
    test ax, SECTOR_SIZE-1
    jz .next
    cmp byte [bx], 0
    je .next
    cmp byte [spool_format], '0'+SPOOL_FORMAT_FLAT
    je .names
    call check_parents
.names:
    call check_siblings
.next:
    add bx, SPOOL_RECORD
    cmp bx, [catalog_end]
    jb .record
    ret

; Every parent must exist with the recorded ID and lead back to the root.
check_parents:
    mov si, bx
    mov cx, SPOOL_WIDE_GROUPS*SPOOL_GROUP_FILES
.parent:
    xor ax, ax
    mov al, [si+SPOOL_PARENT_SLOT]
    and al, SPOOL_SLOT_MASK
    jz .root
    test al, SPOOL_GROUP_FILES
    jz invalid_parent
    shl ax, 6
    add ax, data_buffer
    cmp ax, [catalog_end]
    jae invalid_parent
    mov di, ax
    cmp byte [di], 0
    je invalid_parent
    test byte [di+SPOOL_PARENT_SLOT], SPOOL_DIR
    jz invalid_parent
    mov ax, [si+SPOOL_PARENT_ID]
    cmp ax, [di+SPOOL_ID]
    jne invalid_parent
    mov si, di
    loop .parent
    jmp invalid_parent
.root:
    cmp word [si+SPOOL_PARENT_ID], 0
    jne invalid_parent
    ret

; A name may appear only once in each directory.
check_siblings:
    mov dx, data_buffer+SPOOL_RECORD
.sibling:
    cmp dx, bx
    je .done
    mov di, dx
    lea ax, [di-data_buffer]
    test ax, SECTOR_SIZE-1
    jz .next
    cmp byte [di], 0
    je .next
    cmp byte [spool_format], '0'+SPOOL_FORMAT_FLAT
    je .name
    mov al, [bx+SPOOL_PARENT_SLOT]
    xor al, [di+SPOOL_PARENT_SLOT]
    test al, SPOOL_SLOT_MASK
    jnz .next
    mov ax, [bx+SPOOL_PARENT_ID]
    cmp ax, [di+SPOOL_PARENT_ID]
    jne .next
.name:
    mov si, bx
.byte:
    lodsb
    scasb
    jne .next
    test al, al
    jnz .byte
    jmp ambiguous_entry
.next:
    add dx, SPOOL_RECORD
    jmp .sibling
.done:
    ret

; Read one nonempty argument from the PSP and terminate it in place.
argument:
    call skip_spaces
    mov dx, si
    cmp byte [si], '"'
    je .quoted
.word:
    lodsb
    test al, al
    jz .end_of_tail
    cmp al, ' '
    ja .word
    jmp .terminate
.quoted:
    inc si
    mov dx, si
.quoted_byte:
    lodsb
    test al, al
    jz usage
    cmp al, '"'
    jne .quoted_byte
    cmp byte [si], ' '
    ja usage
.terminate:
    mov byte [si-1], 0
    jmp .nonempty
.end_of_tail:
    dec si
.nonempty:
    mov bx, dx
    cmp byte [bx], 0
    je usage
    ret

skip_spaces:
    mov al, [si]
    test al, al
    jz .done
    cmp al, ' '
    ja .done
    inc si
    jmp skip_spaces
.done:
    ret

check_path:
    mov si, [path_next]
    mov cx, PATH_LIMIT+1
.byte:
    lodsb
    test al, al
    jz .done
    cmp al, ' '
    jb bad_path
    cmp al, 0x7e
    ja bad_path
    loop .byte
    jmp bad_path
.done:
    ret

next_component:
    mov si, [path_next]
    mov [component], si
    xor cx, cx
.byte:
    lodsb
    test al, al
    jz .last
    cmp al, '/'
    je .more
    inc cx
    jmp .byte
.more:
    mov byte [si-1], 0
    mov [path_next], si
    jmp .name
.last:
    mov word [path_next], 0
.name:
    test cx, cx
    jz bad_path
    mov bx, [component]
    cmp byte [bx], '.'
    jne .length
    cmp cx, 1
    je bad_path
    cmp word [bx], '..'
    jne .length
    cmp cx, 2
    je bad_path
.length:
    inc cx
    mov [component_bytes], cx
    ret

open_image:
    mov ax, 0x3d00
open_image_mode:
    mov dx, [image_name]
    int 0x21
    jc image_open_error
    mov [image_handle], ax
    mov bx, ax
    call regular_file
    jc image_open_error
    mov ax, 0x4202
    xor cx, cx
    xor dx, dx
    int 0x21
    jc read_error
    test ax, SECTOR_SIZE-1
    jnz invalid_image
    mov cx, 9
.sectors:
    shr dx, 1
    rcr ax, 1
    loop .sectors
    test dx, dx
    jnz invalid_image
    cmp ax, CF_SPOOL_MIN_SECTORS
    jb invalid_image
    cmp ax, CF_SPOOL_MAX_SECTORS
    ja invalid_image
    mov [volume_sectors], ax
    mov dx, 1
    cmp ax, CF_SPOOL_SECTORS
    jb .geometry
    mov dx, SPOOL_GROUPS
    cmp ax, CF_SPOOL_WIDE_SECTORS
    jb .geometry
    mov dx, SPOOL_WIDE_GROUPS
.geometry:
    mov ax, SPOOL_GROUP_SECTORS
    mul dx
    add ax, CF_SPOOL_LBA
    mov [past_groups], ax

    xor ax, ax
    mov dx, first_bank
    call read_sector
    mov si, volume_magic
    mov di, first_bank
    mov cx, volume_magic_end-volume_magic
    repe cmpsb
    jne invalid_image
    mov ax, CF_MOVE_LBA
    mov dx, first_bank
    call read_sector
    mov si, move_magic
    mov di, first_bank
    mov cx, move_magic_end-move_magic
    repe cmpsb
    jne .ready
    mov si, first_bank
    mov bx, MOVE_CHECKSUM
    call sector_checksum
    je pending_rename
.ready:
    ret

find_entry:
    call lookup_entry
    jz missing_entry
    ret

; Locate a given name and record the first vacant slot encountered.
lookup_entry:
    mov byte [found_slot], 0
    mov byte [vacant_slot], 0
    mov byte [group_slot], 0
    mov word [group_lba], CF_SPOOL_LBA
.group:
    mov ax, [group_lba]
    cmp ax, [past_groups]
    jae .done
    cmp byte [group_slot], SPOOL_GROUPS*(SPOOL_GROUP_FILES+1)
    jb .banks
    mov al, [spool_format]
    test al, al
    jz .banks
    cmp al, '0'+SPOOL_FORMAT_WIDE
    jb .done
.banks:
    call lookup_spool_bank
    test bx, bx
    jz .advance
    add bx, SPOOL_RECORD
    xor dx, dx
    mov dl, [group_slot]
    mov dh, SPOOL_GROUP_FILES
.record:
    inc dl
    cmp byte [bx], 0
    je .vacant
    xor ax, ax
    cmp byte [spool_format], '0'+SPOOL_FORMAT_FLAT
    je .parent
    mov al, [bx+SPOOL_PARENT_SLOT]
    mov ah, al
    and ah, SPOOL_SLOT_MASK
    mov si, [bx+SPOOL_PARENT_ID]
    cmp si, [parent_id]
    jne .skip
.parent:
    cmp ah, [parent_slot]
    jne .skip
    mov si, [component]
    mov di, bx
    mov cx, [component_bytes]
    repe cmpsb
    jne .skip
    cmp byte [found_slot], 0
    jne ambiguous_entry
    mov [found_slot], dl
    mov [found_type], al
    mov ax, [bx+SPOOL_ID]
    mov [found_id], ax
    mov ax, [bx+SPOOL_LENGTH]
    mov [file_bytes], ax
    call slot_lba
    mov [found_lba], ax
    jmp .skip
.vacant:
    cmp byte [vacant_slot], 0
    jne .skip
    mov [vacant_slot], dl
    mov ax, [group_lba]
    mov [vacant_group], ax
    call slot_lba
    mov [vacant_lba], ax
.skip:
    add bx, SPOOL_RECORD
    dec dh
    jnz .record
.advance:
    add byte [group_slot], SPOOL_GROUP_FILES+1
    add word [group_lba], SPOOL_GROUP_SECTORS
    jmp .group
.done:
    cmp byte [spool_format], 0
    je invalid_image
    cmp byte [found_slot], 0
    ret

; DH counts the slots remaining in this group, including this slot.
slot_lba:
    mov ax, SPOOL_GROUP_FILES
    sub al, dh
    imul ax, ax, SPOOL_EXTENT_SECTORS
    add ax, [group_lba]
    add ax, 2
    ret

; Return BX pointing at the newer valid bank of group_lba, or zero.
active_spool_bank:
    mov ax, [group_lba]
    mov dx, first_bank
    call read_bank
    mov [active_bank], ax
    mov ax, [group_lba]
    inc ax
    mov dx, second_bank
    call read_bank
    mov bx, [active_bank]
    test ax, ax
    jz .active
    test bx, bx
    jz .second
    mov si, ax
    mov dx, [si+GENERATION]
    sub dx, [bx+GENERATION]
    test dx, dx
    jle .active
.second:
    mov bx, ax
.active:
    ret

; Return the buffer address in AX if this directory bank is usable.
read_bank:
    push dx
    call read_sector
    pop bp
    mov si, bank_magic
    mov di, bp
    mov cx, bank_magic_end-bank_magic
    repe cmpsb
    jne .invalid
    mov ax, [di]
    cmp ax, '0'+SPOOL_FORMAT_FLAT
    jb .invalid
    cmp ax, '0'+SPOOL_FORMAT_WIDE
    ja .invalid
    cmp al, '0'+SPOOL_FORMAT_WIDE
    jne .version
    cmp word [past_groups], CF_SPOOL_LBA+SPOOL_WIDE_GROUPS*SPOOL_GROUP_SECTORS
    jne .invalid
.version:
    mov dl, [spool_format]
    test dl, dl
    jz .checksum
    cmp dl, al
    jne .invalid
.checksum:
    push ax
    mov si, bp
    mov bx, BANK_CHECKSUM
    call sector_checksum
    pop ax
    jne .invalid
    mov dx, SPOOL_LENGTH
    cmp al, '0'+SPOOL_FORMAT_FLAT
    je .format
    mov dx, SPOOL_PARENT_SLOT
.format:
    mov bx, bp
    mov si, SPOOL_GROUP_FILES
.name:
    add bx, SPOOL_RECORD
    mov di, bx
    mov cx, dx
    push ax
    xor al, al
    repne scasb
    pop ax
    jne .invalid
    dec si
    jnz .name
    mov [spool_format], al
    mov ax, bp
    ret
.invalid:
    xor ax, ax
    ret

; Compare the word checksum with the stored value, excluding its field.
sector_checksum:
    call calculate_checksum
    cmp bx, dx
    ret

calculate_checksum:
    mov dx, [si+bx]
    mov word [si+bx], 0
    mov cx, SECTOR_SIZE/2
    xor bx, bx
.word:
    lodsw
    rol bx, 1
    add bx, ax
    loop .word
    ret

read_sector:
    push dx
    call seek_sector
    pop dx
    mov cx, SECTOR_SIZE
    jmp read_exact

; Convert a 16-bit sector number to the DOS 32-bit byte position.
seek_sector:
    mov cx, SECTOR_SIZE
    mul cx
    mov cx, dx
    mov dx, ax
    mov bx, [image_handle]
    mov ax, 0x4200
    int 0x21
    jc read_error
    ret

read_exact:
    call read_chunk
    jc read_error
    cmp ax, cx
    jne read_error
    ret

read_chunk:
    mov bx, [image_handle]
    mov ah, 0x3f
    int 0x21
    jc .done
    cmp ax, cx
    je .done
    stc
.done:
    ret

regular_file:
    mov ax, 0x4400
    int 0x21
    jc .done
    test dl, 0x80
    jz .done
    stc
.done:
    ret

export_file:
    mov dx, [output_name]
    xor cx, cx
    mov ah, 0x5b
    int 0x21
    jc output_open_error
    mov [output_handle], ax
    mov bx, ax
    call regular_file
    jc output_open_error
.chunk:
    mov cx, [file_bytes]
    jcxz .close
    cmp cx, COPY_SIZE
    jbe .size
    mov cx, COPY_SIZE
.size:
    mov dx, data_buffer
    call read_chunk
    jc .incomplete
    cmp ax, cx
    jne .incomplete
    mov dx, data_buffer
    mov bx, [output_handle]
    mov ah, 0x40
    int 0x21
    jc .incomplete
    cmp ax, cx
    jne .incomplete
    sub [file_bytes], ax
    jmp .chunk
.close:
    call close_output
    jc output_error
    ret
.incomplete:
    call close_output
    jc output_error
    mov dx, [output_name]
    mov ah, 0x41
    int 0x21
    jmp output_error

close_output:
    mov bx, [output_handle]
    mov ah, 0x3e
    int 0x21
    ret

usage:
    mov dx, usage_msg
    jmp failed
no_memory:
    mov dx, memory_msg
    jmp failed
bad_path:
    mov dx, path_msg
    jmp failed
invalid_image:
    mov dx, invalid_msg
    jmp failed
boot_header_error:
    mov dx, boot_header_msg
    jmp failed
boot_checksum_error:
    mov dx, boot_checksum_msg
    jmp failed
invalid_parent:
    mov dx, invalid_parent_msg
    jmp failed
pending_rename:
    mov dx, pending_msg
    jmp failed
missing_entry:
    mov dx, missing_msg
    jmp failed
ambiguous_entry:
    mov dx, ambiguous_msg
    jmp failed
image_open_error:
    mov dx, image_msg
    jmp failed
read_error:
    mov dx, read_msg
    jmp failed
output_open_error:
    mov dx, create_msg
    jmp failed
output_error:
    mov dx, output_msg
failed:
    push dx
    call pack_cleanup
    pop dx
    mov ah, 9
    int 0x21
    mov ax, 0x4c01
    int 0x21

%include "spool-pack.inc"
%include "spool-update.inc"

usage_msg db "Usage: SPOOLGET IMAGE SPOOL-PATH NEW-FILE",13,10
          db "       SPOOLGET /C IMAGE",13,10
          db "       SPOOLGET /P IMAGE NEW-IMAGE NEW-LOADER",13,10
          db "       SPOOLGET /N WORKSTATION SERVER NEW-IMAGE NEW-LOADER",13,10
          db "       SPOOLGET /I STAGED-SERVER SERVER NEW-IMAGE NEW-LOADER",13,10
          db "       SPOOLGET /U CURRENT-IMAGE RELEASE-IMAGE [NEW-IMAGE]",13,10
          db "       SPOOLGET /R CURRENT-IMAGE RELEASE-IMAGE NEW-IMAGE",13,10,'$'
memory_msg db "SPOOLGET: insufficient DOS memory",13,10,'$'
path_msg db "SPOOLGET: use a relative spool path",13,10,'$'
invalid_msg db "SPOOLGET: invalid 286BSD CF image or spool directory",13,10,'$'
boot_header_msg db "SPOOLGET: invalid CF boot header",13,10,'$'
boot_checksum_msg db "SPOOLGET: CF kernel checksum mismatch",13,10,'$'
invalid_parent_msg db "SPOOLGET: invalid spool parent",13,10,'$'
pending_msg db "SPOOLGET: boot 286BSD to finish a pending spool rename",13,10,'$'
missing_msg db "SPOOLGET: spool file not found",13,10,'$'
ambiguous_msg db "SPOOLGET: ambiguous spool path",13,10,'$'
image_msg db "SPOOLGET: cannot open the image",13,10,'$'
read_msg db "SPOOLGET: image read failed",13,10,'$'
create_msg db "SPOOLGET: cannot create a new output file",13,10,'$'
output_msg db "SPOOLGET: output write or close failed",13,10,'$'
exported_msg db "SPOOLGET: exported file",13,10,'$'
checked_msg db "SPOOLGET: verified CF kernel and spool directory",13,10,'$'

volume_magic db "286BSD-SWAP-v1",0
volume_magic_end:
move_magic db "286BSD-MOVE-v1",0
move_magic_end:
bank_magic db "286BSD-SPOOL-v"
bank_magic_end:

image_name dw 0
output_name dw 0
image_handle dw 0
output_handle dw 0
past_groups dw 0
volume_sectors dw 0
path_next dw 0
component dw 0
component_bytes dw 0
parent_slot db 0
parent_id dw 0
group_slot db 0
group_lba dw 0
spool_format db 0
active_bank dw 0
catalog_end dw 0
found_slot db 0
found_type db 0
found_id dw 0
found_lba dw 0
file_bytes dw 0
vacant_slot db 0
vacant_group dw 0
vacant_lba dw 0

first_bank equ $
second_bank equ first_bank+SECTOR_SIZE
data_buffer equ second_bank+SECTOR_SIZE
boot_header equ data_buffer+COPY_SIZE
shell_header equ boot_header+SECTOR_SIZE
kernel_footer equ shell_header+SECTOR_SIZE
linked_overlays equ kernel_footer+LINK_FOOTER_BYTES
patches equ linked_overlays+PACK_LAYOUT_MAX*LINK_OVERLAY_BYTES
buffer_end equ patches+PACK_PATCHES*PATCH_BYTES
