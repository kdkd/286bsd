; Repack the current raw CF volume and export its rebuilt DOS loader.
%define PACK_OVERLAYS 12
%define PACK_LAYOUT_MAX (PACK_OVERLAYS+1)
%define PACK_PATCHES (4+PACK_LAYOUT_MAX)
%define LINK_FOOTER_BYTES (16+16)
%define LINK_OVERLAY_BYTES 6
%define LINK_RESIDENT_BYTES 16
%define LINK_RESIDENT_SUM 18
%define LINK_LAYOUT_AT 20
%define LINK_LAYOUT_COUNT 22
%define LINK_SWAP_AT 24
%define LINK_SWAP_BYTES 26
%define LINK_ROOT_AT 28
%define LINK_ROOT_BYTES 30
%define PATCH_LBA 0
%define PATCH_COUNT 2
%define PATCH_SOURCE 4
%define PATCH_LENGTH 6
%ifdef CF_RAW_SLOT_TOOL
%define PATCH_SUM 8
%define PATCH_BYTES 10
%else
%define PATCH_BYTES 8
%endif
%ifndef CF_RAW_SLOT_TOOL

pack_install_image:
    mov byte [pack_install_mode], 1
pack_net_image:
    mov byte [pack_net_mode], 1
pack_image:
    call argument
    mov [image_name], dx
    cmp byte [pack_net_mode], 0
    je .output
    call argument
    mov [pack_target_name], dx
.output:
    call argument
    mov [output_name], dx
    call argument
    mov [loader_name], dx
    call skip_spaces
    cmp byte [si], 0
    jne usage
    call open_image
    mov ax, [image_handle]
    mov [pack_target_handle], ax
    cmp byte [pack_net_mode], 0
    je .link
    call pack_net_open
.link:
    cmp byte [pack_install_mode], 0
    je .kernel
    mov si, pack_install_name
    call pack_artifact
.kernel:
    call pack_link_info
    call pack_boot
    call pack_shell
    cmp byte [pack_net_mode], 0
    je .sources
    call pack_runtime
.sources:
    call pack_check_sources

    mov dx, [output_name]
    call pack_create
    mov [pack_handle], bx
    mov byte [pack_created], 1
    mov dx, [loader_name]
    call pack_create
    mov [loader_handle], bx
    mov byte [loader_created], 1
    call pack_clone
    call pack_write_patches
    call pack_write_loader

    mov bx, [pack_handle]
    call pack_close
    mov word [pack_handle], -1
    mov bx, [loader_handle]
    call pack_close
    mov word [loader_handle], -1
    mov dx, pack_ok_msg
    mov ah, 9
    int 0x21
    mov ax, 0x4c00
    int 0x21

; Use the artifact directory in the build volume and copy the server image.
pack_net_open:
    mov word [component], pack_net_dir
    mov word [component_bytes], pack_net_dir_end-pack_net_dir
    call find_entry
    test byte [found_type], SPOOL_DIR
    jz missing_entry
    mov al, [found_slot]
    mov [parent_slot], al
    mov ax, [found_id]
    mov [parent_id], ax
    push word [image_handle]
    push word [past_groups]
    push word [pack_target_name]
    pop word [image_name]
    call open_image
    push word [image_handle]
    pop word [pack_target_handle]
    pop word [past_groups]
    pop word [image_handle]
    ret

pack_read_target:
    push word [image_handle]
    push word [pack_target_handle]
    pop word [image_handle]
    call read_sector
    pop word [image_handle]
    ret

; SI names a regular file in the spool root. Return its length and LBA.
pack_artifact:
    mov [component], si
    xor cx, cx
.name:
    inc cx
    lodsb
    test al, al
    jnz .name
    mov [component_bytes], cx
    call find_entry
    test byte [found_type], SPOOL_DIR
    jnz missing_entry
    mov ax, [file_bytes]
    test ax, ax
    jz pack_bad_link
    mov dx, [found_lba]
    ret

%endif

pack_link_info:
    mov si, pack_kernel_name
    call pack_artifact
    mov [kernel_length], ax
    mov [kernel_lba], dx
    sub ax, LINK_FOOTER_BYTES
    jbe pack_bad_link
    mov [footer_at], ax
    mov dx, kernel_footer
    mov cx, LINK_FOOTER_BYTES
    call pack_read_kernel
%ifndef CF_RAW_SLOT_TOOL
    mov al, [pack_net_mode]
    add [pack_link_magic+14], al
%endif
    mov si, pack_link_magic
    mov di, kernel_footer
    mov cx, 16
    repe cmpsb
    jne pack_bad_link
    xor ch, ch
    mov cl, [pack_net_mode]
    add cx, PACK_OVERLAYS
    cmp [kernel_footer+LINK_LAYOUT_COUNT], cx
    jne pack_bad_link
    mov ax, [kernel_footer+LINK_LAYOUT_AT]
    imul cx, cx, LINK_OVERLAY_BYTES
    mov dx, linked_overlays
    call pack_read_field

    xor ax, ax
    mov dx, data_buffer
    call pack_read_target
    mov bp, volume_magic_end-volume_magic+4
    mov si, pack_vt_magic
    lea di, [data_buffer+bp]
    mov cx, 4
    repe cmpsb
    jne .swap_size
    mov ax, [di]
    mov dx, TTY_COUNT-1
    mul dx
    test dx, dx
    jnz pack_bad_link
    add ax, CF_VT_SWAP_LBA
    jc pack_bad_link
    cmp ax, CF_SHELL_LBA
    ja pack_bad_link
    mov [low_overlay_lba], ax
    add bp, 6
.swap_size:
    cmp bp, [kernel_footer+LINK_SWAP_BYTES]
    jne pack_bad_link
    mov ax, [kernel_footer+LINK_SWAP_AT]
    mov cx, bp
    mov dx, first_bank
    call pack_read_field
    mov si, first_bank
    mov di, data_buffer
    mov cx, bp
    repe cmpsb
    jne pack_bad_link

    mov ax, CF_ROOT_LBA
    mov dx, data_buffer
    call pack_read_target
    cmp word [kernel_footer+LINK_ROOT_BYTES], pack_root_magic_end-pack_root_magic+32
    jne pack_bad_link
    mov ax, [kernel_footer+LINK_ROOT_AT]
    mov cx, pack_root_magic_end-pack_root_magic+32
    mov dx, first_bank
    call pack_read_field
    mov si, pack_root_magic
    mov di, first_bank
    mov cx, pack_root_magic_end-pack_root_magic
    repe cmpsb
    jne pack_bad_link
    mov si, first_bank
    mov di, data_buffer
    mov cx, pack_root_magic_end-pack_root_magic+32
    repe cmpsb
    jne pack_bad_link
    ret

; AX is a kernel-relative offset, DX the buffer and CX the byte count.
pack_read_field:
    test ax, ax
    jz pack_bad_link
    mov bx, ax
    add bx, cx
    jc pack_bad_link
    cmp bx, [footer_at]
    ja pack_bad_link
%ifndef CF_RAW_SLOT_TOOL
pack_read_kernel:
    push dx
    push cx
    push ax
    mov ax, [kernel_lba]
    mov bx, SECTOR_SIZE
    mul bx
    pop bx
    add ax, bx
    adc dx, 0
    mov cx, dx
    mov dx, ax
    mov bx, [image_handle]
    mov ax, 0x4200
    int 0x21
    jc read_error
    pop cx
    pop dx
    jmp read_exact
%else
    jmp pack_read_kernel
%endif

pack_boot:
    mov ax, CF_BOOT_LBA
    mov dx, boot_header
    call pack_read_target
    mov si, pack_boot_magic
    mov di, boot_header
    mov cx, pack_boot_magic_end-pack_boot_magic
    repe cmpsb
    jne pack_bad_link
    mov ax, CF_BOOT_LBA
    mov dx, boot_header
    mov bx, SECTOR_SIZE
    mov cx, 1
    call pack_record
    mov ax, [kernel_length]
    call pack_sectors
    cmp ax, CF_BOOT_MAX
%ifdef CF_RAW_SLOT_TOOL
    ja pack_kernel_too_large
%else
    ja .external_loader
%endif
    and byte [boot_header+CF_BOOT_FLAGS], ~CF_BOOT_DOS_ONLY
    mov [boot_header+16], ax
    mov cx, ax
    mov ax, CF_BOOT_LBA+1
    mov dx, [kernel_lba]
    mov bx, [kernel_length]
    call pack_record
    call pack_checksum
    mov [boot_header+18], ax
    ret
%ifndef CF_RAW_SLOT_TOOL
.external_loader:
    cmp byte [pack_net_mode], 0
    je pack_bad_link
    cmp word [kernel_length], CF_DOS_COM_MAX
    ja pack_bad_link
    or byte [boot_header+CF_BOOT_FLAGS], CF_BOOT_DOS_ONLY
    ret
%endif

pack_shell:
    mov ax, CF_SHELL_LBA
    mov dx, shell_header
    call pack_read_target
    mov si, pack_shell_magic
    mov di, shell_header
    mov cx, pack_shell_magic_end-pack_shell_magic
    repe cmpsb
    jne pack_bad_link
    mov si, pack_layout_magic
    mov di, shell_header+64
    mov cx, pack_layout_magic_end-pack_layout_magic
    repe cmpsb
    jne pack_bad_link
    mov ax, CF_SHELL_LBA
    mov dx, shell_header
    mov bx, SECTOR_SIZE
    mov cx, 1
    call pack_record

    mov si, pack_resident_name
    call pack_artifact
    cmp ax, [kernel_footer+LINK_RESIDENT_BYTES]
    jne pack_bad_link
    mov bx, ax
    ; The compiler overlay immediately follows the reserved resident sectors.
    mov cx, [shell_header+64+(pack_layout_magic_end-pack_layout_magic)]
    cmp cx, CF_SHELL_END
    ja pack_bad_link
    sub cx, CF_SHELL_LBA+1
    jbe pack_bad_link
    mov ax, [shell_header+16]
    test ax, ax
    jz pack_bad_link
    cmp byte [pack_net_mode], 0
    jne .size
    cmp ax, bx
    jne pack_bad_link
.size:
    call pack_sectors
    cmp ax, cx
    ja pack_bad_link
    mov [shell_header+16], bx
    mov ax, CF_SHELL_LBA+1
    call pack_record
    call pack_checksum
    cmp ax, [kernel_footer+LINK_RESIDENT_SUM]
    jne pack_bad_payload
    mov [shell_header+18], ax

    mov word [overlay_index], 0
.overlay:
    mov bx, [overlay_index]
    mov si, [pack_overlay_names+bx]
    call pack_artifact
    push ax
    push dx
    mov bx, [overlay_index]
    imul si, bx, 3
    mov ax, [linked_overlays+si]
    mov cx, [linked_overlays+si+2]
    cmp cx, [shell_header+20+bx]
    jne pack_bad_link
    cmp ax, [shell_header+64+(pack_layout_magic_end-pack_layout_magic)+bx]
    jne pack_bad_link
    mov dx, ax
    add dx, cx
    jc pack_bad_link
    cmp ax, [low_overlay_lba]
    jb .high
    cmp dx, CF_SHELL_END
    jbe .allowed
.high:
    cmp ax, CF_SHELL_AT_EDIT_LBA
    jne .high_commands
    cmp byte [pack_net_mode], 0
    jne pack_bad_link
    cmp bx, pack_editor_slot-pack_overlay_names
    jne pack_bad_link
    cmp dx, CF_SHELL_PIPELINE_LBA
    ja pack_bad_link
    jmp .allowed
.high_commands:
    cmp ax, CF_SHELL_PIPELINE_LBA
    jb pack_bad_link
    cmp dx, SRCFS_LBA
    jbe .allowed
    cmp bx, pack_files_slot-pack_overlay_names
    je .high_files
    cmp bx, pack_make_slot-pack_overlay_names
    jne pack_bad_link
    cmp ax, CF_SHELL_BUILD_LBA
    jne pack_bad_link
    cmp dx, CF_SHELL_BUILD_END
    ja pack_bad_link
    jmp short .allowed
.high_files:
    cmp ax, CF_SHELL_FILES_LBA
    jne pack_bad_link
    cmp dx, CF_SHELL_BUILD_LBA
    ja pack_bad_link
.allowed:
    pop dx
    pop bx
    call pack_record
    call pack_checksum
    imul si, [overlay_index], 3
    cmp ax, [linked_overlays+si+4]
    jne pack_bad_payload
    add word [overlay_index], 2
    cmp word [overlay_index], PACK_OVERLAYS*2
    jb .overlay
    ret

; The last server record is a runtime LBA, exact size, and padded checksum.
%assign LINK_RUNTIME_AT PACK_OVERLAYS*LINK_OVERLAY_BYTES
pack_runtime:
    mov si, pack_runtime_name
    call pack_artifact
    cmp ax, [linked_overlays+LINK_RUNTIME_AT+2]
    jne pack_bad_payload
    mov bx, ax
    call pack_sectors
    mov cx, ax
    mov ax, [linked_overlays+LINK_RUNTIME_AT]
    cmp ax, CF_NET_RUNTIME_LBA
    jne pack_bad_link
    cmp ax, [low_overlay_lba]
    jb pack_bad_link
    mov si, ax
    add si, cx
    cmp si, CF_SHELL_EXTRA_LBA
    ja pack_bad_link
    call pack_record
    call pack_checksum
    cmp ax, [linked_overlays+LINK_RUNTIME_AT+4]
    jne pack_bad_payload
    ret

; Return ceil(AX/512), without overflowing on a 65535-byte artifact.
pack_sectors:
    dec ax
    shr ax, 9
    inc ax
    ret

; Record a tested interval. AX is LBA, CX sectors, DX source and BX bytes.
; Headers use a buffer address as their source, payloads use a spool LBA.
pack_record:
    test cx, cx
    jz pack_bad_link
    test bx, bx
    jz pack_bad_payload
    push ax
    mov ax, bx
    call pack_sectors
    cmp ax, cx
    ja pack_bad_payload
    pop ax
    mov di, [patch_end]
    mov [di+PATCH_LBA], ax
    mov [di+PATCH_COUNT], cx
    mov [di+PATCH_SOURCE], dx
    mov [di+PATCH_LENGTH], bx
    add cx, ax
    jc pack_bad_link
    cmp cx, [volume_sectors]
    ja pack_bad_link
    call pack_unoccupied
    mov bp, [patch_end]
    add word [patch_end], PATCH_BYTES
    ret

; Reject any recorded patch intersecting [AX, CX).
pack_unoccupied:
    mov di, patches
.next:
    cmp di, [patch_end]
    jae .clear
    mov dx, [di+PATCH_LBA]
    cmp dx, cx
    jae .advance
    add dx, [di+PATCH_COUNT]
    cmp dx, ax
    ja pack_overlap
.advance:
    add di, PATCH_BYTES
    jmp .next
.clear:
    ret

%ifndef CF_RAW_SLOT_TOOL
pack_check_sources:
    mov ax, SRCFS_LBA
    mov dx, data_buffer
    call pack_read_target
    mov si, pack_source_magic
    mov di, data_buffer
    mov cx, pack_source_magic_end-pack_source_magic
    repe cmpsb
    jne pack_bad_source
    mov ax, [data_buffer+20]
    test ax, ax
    jz pack_bad_source
    cmp ax, SRCFS_MAX
    ja pack_bad_source
    mov [source_records], ax
    add ax, 7
    shr ax, 3
    add ax, SRCFS_LBA+1
    cmp ax, [data_buffer+22]
    jne pack_bad_source
    cmp ax, [volume_sectors]
    ja pack_bad_source
.sector:
    mov ax, [source_sector]
    mov dx, data_buffer
    call pack_read_target
    mov bx, data_buffer
.record:
    mov ax, [bx+60]
    test ax, ax
    jz .advance
    mov si, [bx+62]
    xor dx, dx
    xor cx, cx
    mov cl, [bx+59]
    test si, 0x8000
    jz .offset
    add cx, 256
.offset:
    add ax, cx
    adc dx, 0
    add ax, SECTOR_SIZE-1
    adc dx, 0
    mov cx, SECTOR_SIZE
    div cx
    mov cx, ax
    mov ax, si
    and ax, 0x7fff
    add cx, ax
    jc pack_bad_source
    cmp cx, [volume_sectors]
    ja pack_bad_source
    call pack_unoccupied
.advance:
    dec word [source_records]
    jz .done
    add bx, 64
    cmp bx, data_buffer+SECTOR_SIZE
    jb .record
    inc word [source_sector]
    jmp .sector
.done:
    ret

%endif

; BP describes the artifact. Leave the image positioned at its first byte.
pack_begin_payload:
%ifdef CF_RAW_SLOT_TOOL
    mov si, [bp+PATCH_SOURCE]
    call raw_artifact_open
%else
    mov ax, [bp+PATCH_SOURCE]
    call seek_sector
%endif
    mov ax, [bp+PATCH_LENGTH]
    mov [payload_left], ax
    mov ax, [bp+PATCH_COUNT]
    mov [sectors_left], ax
    ret

pack_checksum:
    call pack_begin_payload
    xor si, si
.chunk:
    push si
    call pack_fill
    pop bx
    call pack_sum_words
    mov si, bx
    cmp word [sectors_left], 0
    jne .chunk
    mov ax, bx
%ifdef CF_RAW_SLOT_TOOL
    mov [bp+PATCH_SUM], ax
    call raw_artifact_close
%endif
    ret

; Update the rolling checksum in BX over the padded block.
pack_sum_words:
    shr cx, 1
    mov si, data_buffer
.word:
    lodsw
    rol bx, 1
    add bx, ax
    loop .word
    ret

; Consume up to COPY_SIZE of the requested sector span.
pack_next_chunk:
    mov ax, [sectors_left]
    cmp ax, COPY_SIZE/SECTOR_SIZE
    jbe .size
    mov ax, COPY_SIZE/SECTOR_SIZE
.size:
    sub [sectors_left], ax
    mov cx, ax
    shl cx, 9
    ret

; Read the next padded chunk of an overlay or linked kernel.
pack_fill:
    call pack_next_chunk
    push cx
    cmp cx, [payload_left]
    jbe .read
    mov cx, [payload_left]
    jcxz .pad
.read:
    mov dx, data_buffer
    call read_exact
    sub [payload_left], cx
.pad:
    mov di, data_buffer
    add di, cx
    mov bx, cx
    pop cx
    push cx
    sub cx, bx
    xor ax, ax
    rep stosb
    pop cx
    ret

%ifndef CF_RAW_SLOT_TOOL
pack_clone:
    push word [image_handle]
    push word [pack_target_handle]
    pop word [image_handle]
    xor ax, ax
    call seek_sector
    mov ax, [volume_sectors]
    mov [sectors_left], ax
.next:
    call pack_next_chunk
    mov dx, data_buffer
    call read_exact
    mov dx, data_buffer
    mov bx, [pack_handle]
    call pack_write
    cmp word [sectors_left], 0
    jne .next
    pop word [image_handle]
    ret

pack_write_patches:
    mov bp, patches
.next:
    mov ax, [bp+PATCH_LBA]
    push ax
    mov cx, SECTOR_SIZE
    mul cx
    mov cx, dx
    mov dx, ax
    mov ax, 0x4200
    mov bx, [pack_handle]
    int 0x21
    jc output_error
    pop ax
    cmp ax, CF_BOOT_LBA
    je .header
    cmp ax, CF_SHELL_LBA
    je .header
    call pack_begin_payload
.chunk:
    call pack_fill
    mov dx, data_buffer
    mov bx, [pack_handle]
    call pack_write
    cmp word [sectors_left], 0
    jne .chunk
    jmp .advance
.header:
    mov cx, SECTOR_SIZE
    mov dx, [bp+PATCH_SOURCE]
    call pack_write
.advance:
    add bp, PATCH_BYTES
    cmp bp, [patch_end]
    jb .next
    ret

pack_write_loader:
    mov ax, [kernel_lba]
    call seek_sector
    mov ax, [kernel_length]
    mov [payload_left], ax
.next:
    mov cx, [payload_left]
    cmp cx, COPY_SIZE
    jbe .size
    mov cx, COPY_SIZE
.size:
    mov dx, data_buffer
    call read_exact
    mov bx, [loader_handle]
    mov dx, data_buffer
    call pack_write
    sub [payload_left], cx
    jnz .next
    ret

pack_create:
    xor cx, cx
    mov ah, 0x5b
    int 0x21
    jc output_open_error
    mov bx, ax
    call regular_file
    jnc .done
    mov ah, 0x3e
    int 0x21
    jmp output_open_error
.done:
    ret

pack_write:
    mov ah, 0x40
    int 0x21
    jc output_error
    cmp ax, cx
    jne output_error
    ret

pack_close:
    mov ah, 0x3e
    int 0x21
    jc output_error
    ret

pack_cleanup:
    cmp byte [pack_created], 0
    je .loader
    mov bx, [pack_handle]
    mov dx, [output_name]
    call pack_discard
.loader:
    cmp byte [loader_created], 0
    je pack_discard.done
    mov bx, [loader_handle]
    mov dx, [loader_name]
pack_discard:
    cmp bx, -1
    je .delete
    push dx
    mov ah, 0x3e
    int 0x21
    pop dx
    jc .done
.delete:
    mov ah, 0x41
    int 0x21
.done:
    ret

%endif

%ifdef CF_RAW_SLOT_TOOL
pack_kernel_too_large:
    mov dx, pack_large_msg
    jmp failed
pack_large_msg db "cfinstall: rebuilt kernel exceeds 127 sectors",13,10,'$'
%endif
pack_bad_link:
    mov dx, pack_link_msg
    jmp failed
pack_bad_payload:
    mov dx, pack_payload_msg
    jmp failed
pack_overlap:
    mov dx, pack_overlap_msg
    jmp failed
pack_bad_source:
    mov dx, pack_source_msg
    jmp failed

%ifdef CF_RAW_SLOT_TOOL
%define PACK_PROGRAM "cfinstall"
%else
%define PACK_PROGRAM "SPOOLGET"
%endif
pack_link_msg db PACK_PROGRAM, ": linked kernel and CF image have incompatible layouts",13,10,'$'
pack_payload_msg db PACK_PROGRAM, ": rebuilt artifact has an invalid size or checksum",13,10,'$'
pack_overlap_msg db PACK_PROGRAM, ": rebuilt payload would overwrite another CF extent",13,10,'$'
pack_source_msg db PACK_PROGRAM, ": invalid CF source index",13,10,'$'
%ifndef CF_RAW_SLOT_TOOL
pack_ok_msg db PACK_PROGRAM, ": wrote the rebuilt image and loader",13,10,'$'
%endif

pack_kernel_name db "linked-kernel.com",0
pack_install_name db "install",0
pack_net_dir db "build",0
pack_net_dir_end:
pack_resident_name db "shell.bin",0
pack_cc_name db "cc.ovl",0
pack_editor_name db "editor.ovl",0
pack_filters_name db "filters.ovl",0
pack_admin_name db "admin.ovl",0
pack_as_name db "as.ovl",0
pack_language_name db "language.ovl",0
pack_library_name db "cc-lib.ovl",0
pack_make_name db "make.ovl",0
pack_pager_name db "pager.ovl",0
pack_files_name db "files.ovl",0
pack_storage_name db "as-storage.ovl",0
pack_pipeline_name db "pipeline.ovl",0
pack_runtime_name db "286net.rt",0
pack_overlay_names dw pack_cc_name
pack_editor_slot   dw pack_editor_name, pack_filters_name, pack_admin_name
                   dw pack_as_name, pack_language_name, pack_library_name
pack_make_slot     dw pack_make_name
                   dw pack_pager_name
pack_files_slot    dw pack_files_name, pack_storage_name, pack_pipeline_name

%ifdef CF_RAW_SLOT_TOOL
pack_link_magic db "286BSD-CF-LINK3",0
%else
pack_link_magic db "286BSD-CF-LINK1",0
%endif
pack_vt_magic db "VTv1"
pack_boot_magic db "286BSD-BOOT-v1",0
pack_boot_magic_end:
pack_root_magic db "286BSD-ROOT-v3",0
pack_root_magic_end:
pack_shell_magic db "286BSD-SHELL-v1",0
pack_shell_magic_end:
pack_layout_magic db "286BSD-LAYOUT-v1",0
pack_layout_magic_end:
pack_source_magic db "286BSD-SRCFS-v2",0
pack_source_magic_end:

loader_name dw 0
%ifdef CF_RAW_SLOT_TOOL
pack_net_mode db 1
%else
pack_net_mode db 0
%endif
pack_install_mode db 0
pack_target_name dw 0
pack_target_handle dw 0
loader_handle dw -1
pack_handle dw -1
loader_created db 0
pack_created db 0
kernel_length dw 0
kernel_lba dw 0
footer_at dw 0
patch_end dw patches
low_overlay_lba dw CF_BOOT_LBA+1+CF_BOOT_MAX
overlay_index dw 0
source_sector dw SRCFS_LBA+1
source_records dw 0
payload_left dw 0
sectors_left dw 0
