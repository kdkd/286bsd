; A cross-group replacement prepares both directory banks in a fixed redo
; journal. ata_transfer flushes every write before the next phase begins.
%define MOVE_SUM 16
%define MOVE_FROM 18
%define MOVE_TO 20
%define MOVE_SUM_A 22
%define MOVE_SUM_B 24
%if CF_MOVE_LBA < CF_LOG_LBA_B+1+LOG_DISK_SECTORS || CF_MOVE_LBA+3 > CF_ROOT_LBA || CF_DATA_CACHE_SLOTS < 2
    %error Invalid CF move journal layout
%endif

; AX source record, BX replaced record, DS:SI new basename, CX its size.
spool_move:
    pusha
    push es
    mov bp, ax
    call spool_move_stage
    call spool_move_zero
    xchg bx, bp
    mov di, CF_DATA_CACHE
    call spool_move_copy
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .name
    mov al, [spool_parent_slot]
    mov [es:di+SPOOL_PARENT_SLOT], al
    mov ax, [spool_parent_id]
    mov [es:di+SPOOL_PARENT_ID], ax
.name:
    rep movsb
    mov si, CF_DATA_CACHE
    call spool_move_prepare
    mov [swap_sector+MOVE_FROM], dx
    mov [swap_sector+MOVE_SUM_A], ax
    xchg bx, bp
    mov di, CF_DATA_CACHE+512
    call spool_move_copy
    mov byte [es:di], 0
    mov si, CF_DATA_CACHE+512
    call spool_move_prepare
    mov [swap_sector+MOVE_TO], dx
    mov [swap_sector+MOVE_SUM_B], ax
    mov dx, CF_MOVE_LBA+1
    mov si, CF_DATA_CACHE
    mov cx, 2
    call spool_move_write
    jc .done
    push es
    push ds
    pop es
    mov di, swap_sector
    mov si, spool_move_magic
    mov cx, spool_move_magic_end-spool_move_magic
    rep movsb
    call spool_move_header_sum
    mov [swap_sector+MOVE_SUM], ax
    mov dx, CF_MOVE_LBA
    call spool_move_write_header
    pop es
    jc .freeze
    call spool_move_publish
    jc .freeze
    mov si, CF_DATA_CACHE+512
    call spool_move_install
    mov bx, bp
    mov si, CF_DATA_CACHE
    call spool_move_install
    clc
.done:
    pop es
    popa
    ret
.freeze:
    ; Intent may be durable. Keep the cached namespace frozen until boot.
    mov byte [spool_ready], 0
    jmp .done

spool_move_stage:
    mov word [cf_cache_lba], 0
    mov word [cf_cache_lba+2], 0
    push word STORE_SEG
    pop es
    ret

; Copy the active group to the staging bank. DI returns its record.
spool_move_copy:
    push si
    push cx
    push ds
    push es
    pop ds
    mov si, bx
    and si, -512
    add si, SPOOL_STORE
    mov cx, 256
    rep movsw
    pop ds
    pop cx
    pop si
    mov dx, bx
    and dx, 511
    lea di, [di-512]
    add di, dx
    ret

; Advance a staged bank's generation. Return its disk LBA and checksum.
spool_move_prepare:
    push bx
    inc word [es:si+SPOOL_HEADER_GEN]
    mov word [es:si+SPOOL_HEADER_SUM], 0
    mov cx, 512
    call disk_checksum_at
    mov [es:si+SPOOL_HEADER_SUM], ax
    shr bx, 9
    xor dx, dx
    mov dl, [spool_slots+bx]
    xor dl, 1
    call spool_header_lba
    call disk_checksum_at
    pop bx
    ret

spool_move_install:
    and bx, -512
    lea di, [bx+SPOOL_STORE]
    shr bx, 9
    xor byte [spool_slots+bx], 1
    push ds
    push es
    pop ds
    mov cx, 256
    rep movsw
    pop ds
    ret

; Replay is idempotent. Validate both images before applying either one.
spool_move_recover:
    mov dx, CF_MOVE_LBA
    call spool_read_block
    jc .error
    push ds
    pop es
    mov si, spool_move_magic
    mov di, swap_sector
    mov cx, spool_move_magic_end-spool_move_magic
    repe cmpsb
    jne .clean
    xor bx, bx
    xchg bx, [swap_sector+MOVE_SUM]
    call spool_move_header_sum
    cmp ax, bx
    jne .clean
    mov dx, [swap_sector+MOVE_FROM]
    call spool_move_group
    jc .error
    mov bp, ax
    mov dx, [swap_sector+MOVE_TO]
    call spool_move_group
    jc .error
    cmp ax, bp
    je .error
    call spool_move_stage
    mov di, CF_DATA_CACHE
    mov dx, CF_MOVE_LBA+1
    mov cx, 2
    mov al, 0x20
    call ata_transfer
    jc .error
    mov cx, 512
    mov si, CF_DATA_CACHE
    call disk_checksum_at
    cmp ax, [swap_sector+MOVE_SUM_A]
    jne .error
    mov si, CF_DATA_CACHE+512
    call disk_checksum_at
    cmp ax, [swap_sector+MOVE_SUM_B]
    jne .error
    jmp spool_move_publish
.clean:
    clc
    ret
.error:
    stc
    ret

; Only bank zero or one of an available spool group can be replayed.
spool_move_group:
    mov ax, dx
    sub ax, CF_SPOOL_LBA
    jc .bad
    xor dx, dx
    mov cx, SPOOL_GROUP_SECTORS
    div cx
    cmp dx, 1
    ja .bad
    shl ax, 9
    cmp ax, [spool_limit]
    cmc
    ret
.bad:
    stc
    ret

spool_move_publish:
    mov dx, [swap_sector+MOVE_FROM]
    mov si, CF_DATA_CACHE
    mov cx, 1
    call spool_move_write
    jc .done
    mov dx, [swap_sector+MOVE_TO]
    mov si, CF_DATA_CACHE+512
    call spool_move_write
    jc .done
    call spool_move_zero
    mov dx, CF_MOVE_LBA
    push es
    push ds
    pop es
    call spool_move_write_header
    pop es
.done:
    ret

spool_move_zero:
    pusha
    push es
    push ds
    pop es
    xor ax, ax
    mov di, swap_sector
    mov cx, 256
    rep stosw
    pop es
    popa
    ret

spool_move_header_sum:
    mov si, swap_sector
    mov cx, 512
    jmp disk_checksum_at

spool_move_write_header:
    mov si, swap_sector
    mov cx, 1
spool_move_write:
    pusha
    push ds
    push es
    pop ds
    mov al, 0x30
    call ata_transfer
    pop ds
    popa
    ret

spool_move_magic db "286BSD-MOVE-v1",0
spool_move_magic_end:
spool_move_error db "CF spool move recovery failed",0
