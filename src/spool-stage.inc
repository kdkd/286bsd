; Each shell can fill one unnamed CF extent before publishing its filename.
spool_stage_open:
    mov bx, [current]
    cmp word [ss:SPOOL_STAGE_RECORD+bx], 0
    jne syscall.invalid
    call spool_name_size
    jc syscall.invalid
    call spool_find
    jc .reserve
    cmp word [bp+F_CX], SPOOL_STAGE_OPEN_REPLACE
    jne syscall.invalid
    call spool_is_directory
    jne syscall.invalid
.reserve:
    call spool_free_slot
    jc syscall.invalid
    mov si, [current]
    mov [ss:SPOOL_STAGE_RECORD+si], bx
    mov word [ss:SPOOL_STAGE_SIZE+si], 0
    mov al, [spool_parent_slot]
    mov [ss:SPOOL_STAGE_PARENT+si], al
    mov ax, [spool_parent_id]
    mov [ss:SPOOL_STAGE_PARENT_ID+si], ax
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    jmp vfs_empty

spool_stage_write:
    mov cx, [bp+F_BX]
    cmp cx, 512
    ja spool_stage_failed
    call vfs_user_span
    jc spool_stage_failed
    mov ax, [ss:SPOOL_STAGE_SIZE+bx]
    mov dx, SPOOL_MAX
    sub dx, ax
    cmp cx, dx
    ja spool_stage_failed
    mov bx, [ss:SPOOL_STAGE_RECORD+bx]
    test bx, bx
    jz syscall.invalid
    mov si, di
    call spool_write_span
    jc spool_stage_failed
    mov bx, [current]
    mov [ss:SPOOL_STAGE_SIZE+bx], ax
    jmp vfs_empty

spool_stage_publish:
    mov bx, [current]
    mov al, [spool_parent_slot]
    cmp al, [ss:SPOOL_STAGE_PARENT+bx]
    jne spool_stage_failed
    mov ax, [spool_parent_id]
    cmp ax, [ss:SPOOL_STAGE_PARENT_ID+bx]
    jne spool_stage_failed
    call spool_name_size
    jc spool_stage_failed
    call spool_find
    jc .new_name
    cmp word [bp+F_CX], SPOOL_STAGE_PUBLISH_REPLACE
    jne spool_stage_failed
    call spool_is_directory
    jne spool_stage_failed
    jmp .extent
.new_name:
    xor bx, bx
.extent:
    mov dx, bx
    mov di, [current]
    mov bx, [ss:SPOOL_STAGE_RECORD+di]
    test bx, bx
    jz syscall.invalid
    mov ax, [ss:SPOOL_STAGE_SIZE+di]
    call spool_record_address
    jc spool_stage_failed
    mov [es:di+SPOOL_LENGTH], ax
    test dx, dx
    jnz .replace
    xor dx, dx
    call spool_publish
.result:
    jc spool_stage_failed
    mov bx, [current]
    jmp spool_stage_abort

.replace:
    mov ax, bx
    xor ax, dx
    test ax, -512
    jnz .cross_group
    xchg di, dx
    add di, SPOOL_STORE
    mov al, [es:di]
    mov byte [es:di], 0
    push di
    push ax
    mov di, dx
    xor dx, dx
    call spool_publish
    pop ax
    pop di
    jnc .result
    mov [es:di], al
    jmp spool_stage_failed

.cross_group:
    push dx
    call spool_new_id
    call spool_mtime_address
    call spool_clock_stamp
    jnc .stamp
    xor ax, ax
    xor dx, dx
.stamp:
    mov [es:di], ax
    mov [es:di+2], dx
    ; The move journal reuses the sector containing the parsed input.
    push cx
    push ds
    pop es
    mov di, vfs_path
    rep movsb
    mov si, vfs_path
    pop cx
    mov ax, bx
    pop bx
    call spool_move
    jmp .result

spool_stage_abort:
    call spool_stage_release
    jmp vfs_empty

spool_stage_failed:
    mov bx, [current]
    call spool_stage_release
    jmp syscall.invalid

spool_stage_release:
    push di
    xor di, di
    xchg di, [ss:SPOOL_STAGE_RECORD+bx]
    test di, di
    jz .done
    shr di, 6
    dec byte [ss:SPOOL_REFS+di-1]
.done:
    pop di
    ret
