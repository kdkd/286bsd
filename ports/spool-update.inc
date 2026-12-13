; Preserve snapshots, logs, and spool files in a staged update image.
%define UPDATE_BYTES (COPY_SIZE/2)
%define UPDATE_LARGE_BYTES 16384
%define UPDATE_PROGRESS_SECTORS (1024*(1024/SECTOR_SIZE))
%define MISSING_MERGE_PARENT 0xff
%define MERGE_CATALOG_BYTES (SPOOL_WIDE_GROUPS*SECTOR_SIZE)

refresh_image:
    mov byte [update_replace], 1
update_image:
    call argument
    mov [image_name], dx
    call argument
    mov [output_name], dx
    call skip_spaces
    cmp byte [si], 0
    jne .output
    cmp byte [update_replace], 0
    jne usage
    jmp .open
.output:
    push word [output_name]
    pop word [update_release_name]
    call argument
    mov [output_name], dx
    call skip_spaces
    cmp byte [si], 0
    jne usage
    cmp sp, data_buffer+2*UPDATE_LARGE_BYTES+MERGE_CATALOG_BYTES+128
    jb .small_buffer
    mov word [update_buffer_sectors], UPDATE_LARGE_BYTES/SECTOR_SIZE
    mov word [update_readback], data_buffer+UPDATE_LARGE_BYTES
    mov word [merge_catalog_ptr], data_buffer+2*UPDATE_LARGE_BYTES
    jmp .open
.small_buffer:
    cmp sp, buffer_end+MERGE_CATALOG_BYTES+128
    jb .open
    mov word [merge_catalog_ptr], buffer_end

.open:
    call open_image
    call update_spool_format
    push word [volume_sectors]
    push word [image_handle]
    mov ax, 0x3d02
    cmp word [update_release_name], 0
    je .staged
    push word [update_release_name]
    mov ax, 0x3d00
    jmp .open_target
.staged:
    push word [output_name]
.open_target:
    pop word [image_name]
    call open_image_mode
    call update_spool_format
    pop word [update_source]
    pop ax
    cmp word [update_release_name], 0
    je .copy
    ; Both wide catalogs cover the same writable sectors. The release
    ; supplies the read-only ranges and determines the output length.
    mov ax, [image_handle]
    mov [pack_target_handle], ax
    call update_check_room
    mov dx, [output_name]
    call pack_create
    mov [pack_handle], bx
    mov byte [pack_created], 1
    mov [update_target], bx
    call update_new_image
    mov dx, update_merge_msg
    call update_message
    call merge_bundled_ports
    jmp .close
.copy:
    cmp ax, [volume_sectors]
    jne invalid_image
    mov ax, [image_handle]
    mov [update_target], ax

    mov ax, CF_SHELL_END
    mov cx, CF_ROOT_LBA
    call update_range
    call update_spool_range
.close:
    mov bx, [update_target]
    call pack_close
    mov word [pack_handle], -1
    mov dx, update_done_msg
    call update_message
    mov ax, 0x4c00
    int 0x21

update_message:
    mov ah, 9
    int 0x21
    ret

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

; Fill the new image sequentially, then verify it in a second pass.
update_new_image:
    mov dx, update_copy_msg
    call update_message
    mov byte [update_action], 1
    call update_new_ranges
    mov dx, update_verify_msg
    call update_message
    push word [update_target]
    pop word [image_handle]
    xor ax, ax
    call seek_sector
    inc byte [update_action]
    call update_new_ranges
    ; Merging keeps the release catalog sector in the packer's workspace.
    mov word [update_buffer_sectors], UPDATE_BYTES/SECTOR_SIZE
    mov word [update_readback], data_buffer+UPDATE_BYTES
    mov byte [update_action], 0
    ret

update_new_ranges:
    mov word [update_progress], UPDATE_PROGRESS_SECTORS
    xor ax, ax
    mov cx, CF_SHELL_END
    call update_release_range
    mov ax, CF_SHELL_END
    mov cx, CF_ROOT_LBA
    call update_range
    mov ax, CF_ROOT_LBA
    mov cx, CF_SPOOL_LBA
    call update_release_range
    call update_spool_range
    mov ax, [past_groups]
    mov cx, [volume_sectors]
    call update_release_range
    mov dx, update_newline
    jmp update_message

update_release_range:
    push word [update_source]
    push word [pack_target_handle]
    pop word [update_source]
    call update_range
    pop word [update_source]
    ret

update_spool_range:
    mov ax, CF_SPOOL_LBA
    mov cx, [past_groups]

; Copy a range at the same LBA in both images. Skip unchanged data
; when writing to an existing extent.
update_range:
    mov dx, ax
    sub cx, ax
    cmp byte [update_action], 0
    jne update_stream
update_run:
    mov byte [update_changed], 0
    jcxz .done
    mov [update_destination], dx
    mov [update_remaining], cx
    push word [update_source]
    pop word [image_handle]
    call seek_sector
    push word [update_target]
    pop word [image_handle]
    mov ax, [update_destination]
    call seek_sector
.next:
    call update_chunk_length
    jz .done
    mov ax, [update_source]
    mov [image_handle], ax
    mov dx, data_buffer
    mov cx, [update_count]
    call read_exact
    mov ax, [update_target]
    mov [image_handle], ax
    ; Both handles are already positioned after the previous chunk.
    call update_compare_chunk
    je .advance
    mov byte [update_changed], 1
    mov ax, [update_destination]
    call seek_sector
    mov dx, data_buffer
    mov cx, [update_count]
    call pack_write
    call update_compare
    jne output_error
.advance:
    mov ax, [update_sectors]
    add [update_destination], ax
    sub [update_remaining], ax
    jmp .next
.done:
    ret

; The target position is already correct for this range. Keep both DOS
; handles moving sequentially through it to avoid repeated FAT seeks.
update_stream:
    mov [update_remaining], cx
    push word [update_source]
    pop word [image_handle]
    call seek_sector
.next:
    call update_chunk_length
    jz .done
    mov dx, data_buffer
    mov cx, [update_count]
    call read_exact
    mov bx, [update_target]
    cmp byte [update_action], 1
    jne .verify
    call pack_write
    jmp .advance
.verify:
    mov [image_handle], bx
    call update_compare_chunk
    jne output_error
    push word [update_source]
    pop word [image_handle]
.advance:
    mov ax, [update_sectors]
    sub [update_remaining], ax
    sub [update_progress], ax
    ja .next
    add word [update_progress], UPDATE_PROGRESS_SECTORS
    mov dx, update_tick
    call update_message
    jmp .next
.done:
    ret

update_chunk_length:
    mov ax, [update_remaining]
    test ax, ax
    jz .done
    mov cx, [update_buffer_sectors]
    ; The sequential write has no readback buffer to reserve.
    cmp byte [update_action], 1
    jne .limit
    shl cx, 1
.limit:
    cmp ax, cx
    jbe .length
    mov ax, cx
.length:
    mov [update_sectors], ax
    shl ax, 9
    mov [update_count], ax
.done:
    ret

update_compare:
    mov ax, [update_destination]
    call seek_sector
update_compare_chunk:
    mov dx, [update_readback]
    mov cx, [update_count]
    call read_exact
    mov si, data_buffer
    mov di, [update_readback]
    mov cx, [update_count]
    shr cx, 1
    repe cmpsw
    ret

; Cache the current catalog for preflight. With enough memory, keep it
; for the merge after the image copy preserves these active banks.
update_check_room:
    push word [update_source]
    mov ax, [update_source]
    mov [update_target], ax
    mov [image_handle], ax
    mov word [merge_slots], 0
    mov word [group_lba], CF_SPOOL_LBA
    mov di, [merge_catalog_ptr]
.group:
    push di
    call active_spool_bank
    pop di
    test bx, bx
    jz invalid_image
    mov si, bx
    mov cx, SECTOR_SIZE/2
    rep movsw
    mov cx, SPOOL_GROUP_FILES
.record:
    add bx, SPOOL_RECORD
    cmp byte [bx], 0
    jne .next
    inc word [merge_slots]
.next:
    loop .record
    add word [group_lba], SPOOL_GROUP_SECTORS
    mov ax, [group_lba]
    cmp ax, [past_groups]
    jb .group
    mov byte [merge_check], 1
    call merge_bundled_ports
    mov byte [merge_check], 0
    pop word [update_source]
    ret

lookup_spool_bank:
    cmp byte [merge_check], 0
    jne .check_handle
    cmp word [merge_catalog_ptr], data_buffer
    je active_spool_bank
.check_handle:
    mov ax, [image_handle]
    cmp ax, [update_target]
    jne active_spool_bank
    xor bx, bx
    mov bl, [group_slot]
merge_catalog_bank:
    imul bx, bx, SECTOR_SIZE/(SPOOL_GROUP_FILES+1)
    add bx, [merge_catalog_ptr]
    ret

merge_find_target:
    cmp byte [parent_slot], MISSING_MERGE_PARENT
    je .absent
    push word [update_target]
    pop word [image_handle]
    jmp lookup_entry
.absent:
    ret

merge_reserve_slot:
    cmp word [merge_slots], 0
    je merge_full
    dec word [merge_slots]
    ret

; Import bundled programs and manual pages into the staged image.
merge_bundled_ports:
    push word [pack_target_handle]
    pop word [update_source]
    call merge_root_directories
    mov word [component], merge_bin
    mov word [component_bytes], 4
    call merge_enter_directory
    jc .man
    call merge_file_children
.man:
    call merge_root_directories
    mov word [component], merge_man
    mov word [component_bytes], 4
    call merge_enter_directory
    jc .done
    mov byte [merge_section], '1'
.section:
    push word [merge_release_id]
    mov al, [merge_release_slot]
    push ax
    push word [parent_id]
    mov al, [parent_slot]
    push ax
    mov word [component], merge_section_name
    mov word [component_bytes], 5
    call merge_enter_directory
    jc .next
    call merge_file_children
.next:
    pop ax
    mov [parent_slot], al
    pop word [parent_id]
    pop ax
    mov [merge_release_slot], al
    pop word [merge_release_id]
    inc byte [merge_section]
    cmp byte [merge_section], '9'
    jbe .section
.done:
    ret

merge_root_directories:
    xor ax, ax
    mov [parent_slot], al
    mov [parent_id], ax
    mov [merge_release_slot], al
    mov [merge_release_id], ax
    ret

; Descend into a directory present in the release. Create the destination
; directory if it is absent. Keep any existing destination of another type.
merge_enter_directory:
    push word [parent_id]
    mov al, [parent_slot]
    push ax
    mov al, [merge_release_slot]
    mov [parent_slot], al
    mov ax, [merge_release_id]
    mov [parent_id], ax
    push word [update_source]
    pop word [image_handle]
    call lookup_entry
    jz .no_release
    test byte [found_type], SPOOL_DIR
    jz .no_release
    mov al, [found_slot]
    mov [merge_release_slot], al
    mov ax, [found_id]
    mov [merge_release_id], ax

    pop ax
    mov [parent_slot], al
    pop word [parent_id]
    call merge_find_target
    jz .create
    test byte [found_type], SPOOL_DIR
    jz .occupied
    jmp .parent
.create:
    cmp byte [merge_check], 0
    jne .reserve
    mov byte [merge_type], SPOOL_DIR
    mov word [merge_length], 0
    mov al, [vacant_slot]
    mov [found_slot], al
    call merge_publish
.created:
    mov [found_id], ax
.parent:
    mov al, [found_slot]
    mov [parent_slot], al
    mov ax, [found_id]
    mov [parent_id], ax
    clc
    ret
.reserve:
    call merge_reserve_slot
    mov byte [found_slot], MISSING_MERGE_PARENT
    xor ax, ax
    jmp .created
.no_release:
    pop ax
    mov [parent_slot], al
    pop word [parent_id]
.occupied:
    stc
    ret

merge_file_children:
    mov byte [merge_type], 0
    mov word [merge_group], CF_SPOOL_LBA
.group:
    mov ax, [merge_group]
    cmp ax, [past_groups]
    jae .done
    mov [group_lba], ax
    push word [update_source]
    pop word [image_handle]
    call active_spool_bank
    test bx, bx
    jz invalid_image
    mov si, bx
    mov di, boot_header
    mov cx, SECTOR_SIZE/2
    rep movsw
    mov word [merge_record], boot_header+SPOOL_RECORD
    mov word [merge_stamp], boot_header+SPOOL_HEADER_MTIME
    mov ax, [merge_group]
    add ax, 2
    mov [merge_lba], ax
.record:
    mov bx, [merge_record]
    cmp byte [bx], 0
    je .next
    mov al, [merge_release_slot]
    cmp [bx+SPOOL_PARENT_SLOT], al
    jne .next
    mov ax, [merge_release_id]
    cmp [bx+SPOOL_PARENT_ID], ax
    jne .next
    mov [component], bx
    mov di, bx
    xor ax, ax
    mov cx, SPOOL_PARENT_SLOT
    repne scasb
    sub di, bx
    mov [component_bytes], di
    mov ax, [bx+SPOOL_LENGTH]
    mov [merge_length], ax

    call merge_find_target
    jz .missing
    cmp byte [update_replace], 0
    je .next
    cmp byte [merge_check], 0
    jne .next
    test byte [found_type], SPOOL_DIR
    jnz .next
    ; A matched file can reuse its extent in the disposable output.
    xor ax, ax
    mov al, [found_slot]
    mov [vacant_slot], al
    shr al, 3
    imul ax, ax, SPOOL_GROUP_SECTORS
    add ax, CF_SPOOL_LBA
    mov [vacant_group], ax
    mov ax, [found_lba]
    mov [vacant_lba], ax
    jmp .copy
.missing:
    cmp byte [merge_check], 0
    jne .reserve
    cmp byte [vacant_slot], 0
    je merge_full
.copy:
    mov byte [update_changed], 0
    mov ax, [merge_length]
    test ax, ax
    jz .check_length
    call pack_sectors
    mov cx, ax
    mov ax, [merge_lba]
    mov dx, [vacant_lba]
    call update_run
.check_length:
    cmp byte [found_slot], 0
    je .publish
    cmp byte [update_changed], 0
    jne .publish
    mov ax, [merge_length]
    cmp ax, [file_bytes]
    je .next
.publish:
    call merge_publish
    jmp .next
.reserve:
    call merge_reserve_slot
.next:
    add word [merge_record], SPOOL_RECORD
    add word [merge_stamp], 4
    add word [merge_lba], SPOOL_EXTENT_SECTORS
    cmp word [merge_record], boot_header+SECTOR_SIZE
    jb .record
.advance:
    add word [merge_group], SPOOL_GROUP_SECTORS
    jmp .group
.done:
    ret

; Publish a new record after its data has been verified. Keep the previous
; bank valid until the replacement bank, with its new ID, has been written.
merge_publish:
    xor ax, ax
    mov al, [vacant_slot]
    test ax, ax
    jz merge_full
    mov ax, [vacant_group]
    mov [group_lba], ax
    call active_spool_bank
    test bx, bx
    jz invalid_image
    mov ax, [vacant_group]
    cmp bx, second_bank
    je .bank
    inc ax
.bank:
    push ax
    xor ax, ax
    mov al, [vacant_slot]
    and ax, SPOOL_GROUP_FILES
    mov di, ax
    shl di, 6
    add di, bx
    push di
    mov di, ax
    add di, bx
    add di, SPOOL_HEADER_EXEC-1
    xor dl, dl
    cmp byte [merge_type], SPOOL_DIR
    je .execute
    mov si, [merge_record]
    sub si, boot_header
    shr si, 6
    mov dl, [boot_header+SPOOL_HEADER_EXEC+si-1]
.execute:
    mov [di], dl
    shl ax, 2
    add ax, bx
    add ax, SPOOL_HEADER_MTIME-4
    mov si, ax
    xor ax, ax
    mov [si], ax
    mov [si+2], ax
    cmp byte [merge_type], SPOOL_DIR
    je .record
    mov di, si
    mov si, [merge_stamp]
    movsw
    movsw
.record:
    pop di
    push di
    xor ax, ax
    mov cx, SPOOL_RECORD/2
    rep stosw
    pop di
    push di
    mov si, [component]
    mov cx, [component_bytes]
    rep movsb
    pop di
    mov al, [parent_slot]
    or al, [merge_type]
    mov [di+SPOOL_PARENT_SLOT], al
    mov ax, [parent_id]
    mov [di+SPOOL_PARENT_ID], ax
    mov ax, [merge_length]
    mov [di+SPOOL_LENGTH], ax
    inc word [bx+GENERATION]
    mov ax, [bx+GENERATION]
    mov [di+SPOOL_ID], ax
    pop cx
    push ax
    push cx
    push bx
    mov si, bx
    mov bx, BANK_CHECKSUM
    call calculate_checksum
    pop si
    mov [si+BANK_CHECKSUM], bx
    pop ax
    push ax
    push si
    call seek_sector
    pop dx
    push dx
    mov bx, [image_handle]
    mov cx, SECTOR_SIZE
    call pack_write
    pop si
    pop ax
    push si
    mov dx, data_buffer
    call read_sector
    pop si
    mov di, data_buffer
    mov cx, SECTOR_SIZE/2
    repe cmpsw
    jne output_error
    ; Publish the verified bank to the cache used by later lookups.
    cmp word [merge_catalog_ptr], data_buffer
    je .done
    xor bx, bx
    mov bl, [vacant_slot]
    and bl, ~SPOOL_GROUP_FILES
    call merge_catalog_bank
    mov di, bx
    mov si, data_buffer
    mov cx, SECTOR_SIZE/2
    rep movsw
.done:
    pop ax
    ret

merge_full:
    mov dx, merge_full_msg
    jmp failed

merge_bin db "bin",0
merge_man db "man",0
merge_section_name db "man"
merge_section db '1',0
merge_full_msg db "SPOOLGET: no free slot for a bundled port",13,10,'$'
merge_catalog_ptr dw data_buffer
merge_check db 0
merge_slots dw 0
merge_release_slot db 0
merge_release_id dw 0
merge_group dw 0
merge_record dw 0
merge_stamp dw 0
merge_lba dw 0
merge_type db 0
merge_length dw 0
update_release_name dw 0
update_replace db 0
update_action db 0
update_changed db 0
update_source dw 0
update_target dw 0
update_destination dw 0
update_remaining dw 0
update_sectors dw 0
update_count dw 0
update_buffer_sectors dw UPDATE_BYTES/SECTOR_SIZE
update_readback dw data_buffer+UPDATE_BYTES
update_progress dw 0
update_copy_msg db "SPOOLGET: copying the new image",13,10,'$'
update_verify_msg db "SPOOLGET: verifying the image copy",13,10,'$'
update_tick db ".",'$'
update_newline db 13,10,'$'
update_merge_msg db "SPOOLGET: merging bundled programs and manuals",13,10,'$'
update_done_msg db "SPOOLGET: copied and verified writable CF state",13,10,'$'
