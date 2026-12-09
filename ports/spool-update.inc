; Preserve snapshots, logs, and spool files in a staged update image.
%define UPDATE_BYTES (COPY_SIZE/2)
%define update_readback (data_buffer+UPDATE_BYTES)

update_image:
    call argument
    mov [image_name], dx
    call argument
    mov [output_name], dx
    call skip_spaces
    cmp byte [si], 0
    jne usage

    call open_image
    call update_spool_format
    push word [volume_sectors]
    push word [image_handle]
    push word [output_name]
    pop word [image_name]
    mov ax, 0x3d02
    call open_image_mode
    call update_spool_format
    pop word [update_source]
    pop ax
    cmp ax, [volume_sectors]
    jne invalid_image
    mov ax, [image_handle]
    mov [update_target], ax

    mov ax, CF_SHELL_END
    mov cx, CF_ROOT_LBA
    call update_range
    mov ax, CF_SPOOL_LBA
    mov cx, [past_groups]
    call update_range
    mov bx, [update_target]
    call pack_close
    mov dx, update_done_msg
    mov ah, 9
    int 0x21
    mov ax, 0x4c00
    int 0x21

update_spool_format:
    mov byte [spool_format], 0
    mov ax, CF_SPOOL_LBA
    mov dx, first_bank
    call read_bank
    test ax, ax
    jnz .ready
    mov ax, CF_SPOOL_LBA+1
    mov dx, first_bank
    call read_bank
    test ax, ax
    jz invalid_image
.ready:
    cmp byte [spool_format], '0'+SPOOL_FORMAT_WIDE
    jne invalid_image
    ret

; Copy each chunk only if it differs, then check the result by reading it.
update_range:
    mov [update_lba], ax
    mov [update_end], cx
.next:
    mov ax, [update_end]
    sub ax, [update_lba]
    jz .done
    cmp ax, UPDATE_BYTES/SECTOR_SIZE
    jbe .length
    mov ax, UPDATE_BYTES/SECTOR_SIZE
.length:
    mov [update_sectors], ax
    shl ax, 9
    mov [update_count], ax
    mov ax, [update_source]
    mov [image_handle], ax
    mov ax, [update_lba]
    call seek_sector
    mov dx, data_buffer
    mov cx, [update_count]
    call read_exact
    mov ax, [update_target]
    mov [image_handle], ax
    call update_compare
    je .advance
    mov ax, [update_lba]
    call seek_sector
    mov dx, data_buffer
    mov cx, [update_count]
    call pack_write
    call update_compare
    jne output_error
.advance:
    mov ax, [update_sectors]
    add [update_lba], ax
    jmp .next
.done:
    ret

update_compare:
    mov ax, [update_lba]
    call seek_sector
    mov dx, update_readback
    mov cx, [update_count]
    call read_exact
    mov si, data_buffer
    mov di, update_readback
    mov cx, [update_count]
    shr cx, 1
    repe cmpsw
    ret

update_source dw 0
update_target dw 0
update_lba dw 0
update_end dw 0
update_sectors dw 0
update_count dw 0
update_done_msg db "SPOOLGET: copied and verified writable CF state",13,10,'$'
