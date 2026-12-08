; Two copies of the local log, with the header committed after the data.
%define LOG_DISK_SECTORS ((LOG_BYTES+511)/512)
%define LOG_GENERATION 16
%define LOG_HEAD 18
%define LOG_USED 20
%define LOG_DATA_SUM 22
%define LOG_HEADER_SUM 24
%define LOG_LOGIN_TAG 26
%define LOG_LOGIN_HEAD 28
%define LOG_LOGIN_USED 30
%define LOG_LOGIN_DATA_SUM 32
%define LOG_LOGIN_HEADER_SUM 34
%define LOG_STAMPS_SUM 36
%define LOG_LOGIN_PRESENT 0x4c48
%define LOG_LOGIN_BYTES (LOGIN_HISTORY_COUNT*LOGIN_HISTORY_BYTES)
%define LOG_STAMP_BYTES (LOGIN_HISTORY_COUNT*LOGIN_STAMP_BYTES)

%if LOG_BYTES+LOG_LOGIN_BYTES+LOG_STAMP_BYTES > LOG_DISK_SECTORS*512
    %error Login history exceeds the log snapshot payload
%endif

%if CF_LOG_LBA_A < SAVE_HOME_LBA_A+SAVE_HOME_SECTORS || CF_LOG_LBA_A+1+LOG_DISK_SECTORS > SAVE_HOME_LBA_B
    %error First log snapshot overlaps the home snapshots
%endif
%if CF_LOG_LBA_B < SAVE_HOME_LBA_B+SAVE_HOME_SECTORS || CF_LOG_LBA_B+1+LOG_DISK_SECTORS > CF_ROOT_LBA
    %error Second log snapshot overlaps the home snapshots or root filesystem
%endif

disk_log_restore:
    pusha
    push es
    mov bp, [log_used]           ; retain live messages on a later manual mount
    cmp word [login_used], 0
    je .initial
    or bp, 0x8000               ; retain live login history as well
.initial:
    mov word [disk_log_slot], 2
    xor bx, bx
.next:
    call disk_log_read
    jc .advance
    call disk_login_restore
    mov ax, [swap_sector+LOG_GENERATION]
    test bx, bx
    jz .select
    cmp byte [disk_log_valid], 0
    je .select
    mov dx, ax
    sub dx, [disk_log_generation]
    jle .advance
.select:
    mov [disk_log_generation], ax
    mov [disk_log_slot], bx
    mov byte [disk_log_valid], 1
    test bp, 0x00ff
    jnz .advance
    mov ax, [swap_sector+LOG_HEAD]
    mov [log_head], ax
    mov ax, [swap_sector+LOG_USED]
    mov [log_used], ax
    push ds
    mov ax, BUILD_SRC
    mov ds, ax
    mov ax, STORE_SEG
    mov es, ax
    xor si, si
    mov di, LOG_OFFSET
    mov cx, LOG_BYTES/2
    rep movsw
    pop ds
.advance:
    add bx, 2
    cmp bx, 4
    jb .next
    pop es
    popa
    ret

; Leave the checked header in swap_sector and the ring in BUILD_SRC.
disk_log_read:
    pusha
    push es
    mov ax, KD
    mov es, ax
    mov dx, [disk_log_lbas+bx]
    mov di, swap_sector
    mov cx, 1
    mov al, 0x20
    push bx
    call ata_transfer
    pop bx
    jc .bad
    mov si, disk_log_magic
    mov di, swap_sector
    mov cx, disk_log_magic_end-disk_log_magic
    repe cmpsb
    jne .bad
    mov si, swap_sector
    mov cx, LOG_HEADER_SUM
    call disk_checksum_at
    cmp ax, [swap_sector+LOG_HEADER_SUM]
    jne .bad

    mov ax, [swap_sector+LOG_HEAD]
    cmp ax, LOG_BYTES
    jae .bad
    xor dx, dx
    mov cx, LOG_RECORD_BYTES
    div cx
    test dx, dx
    jnz .bad
    mov cx, [swap_sector+LOG_USED]
    cmp cx, LOG_COUNT
    ja .bad
    je .data
    cmp cx, ax
    jne .bad
.data:
    mov ax, BUILD_SRC
    mov es, ax
    mov dx, [disk_log_lbas+bx]
    inc dx
    xor di, di
    mov cx, LOG_DISK_SECTORS
    mov al, 0x20
    call ata_transfer
    jc .bad
    mov cx, LOG_BYTES
    call disk_checksum
    cmp ax, [swap_sector+LOG_DATA_SUM]
    jne .bad

    mov cx, [swap_sector+LOG_USED]
    xor di, di
    jcxz .done
.record:
    cmp word [es:di+2], HOME_ACCOUNTS
    ja .bad
    lea si, [di+4]
    mov dx, LOG_MESSAGE_BYTES+1
.terminator:
    cmp byte [es:si], 0
    je .advance
    inc si
    dec dx
    jnz .terminator
    jmp .bad
.advance:
    add di, LOG_RECORD_BYTES
    loop .record
.done:
    call disk_login_validate
    pop es
    popa
    clc
    ret
.bad:
    pop es
    popa
    stc
    ret

; A separate checksum lets an older log-only snapshot remain usable.
disk_login_validate:
    cmp word [swap_sector+LOG_LOGIN_TAG], LOG_LOGIN_PRESENT
    jne .absent
    push es
    push ds
    pop es
    mov si, swap_sector+LOG_LOGIN_TAG
    mov cx, LOG_LOGIN_HEADER_SUM-LOG_LOGIN_TAG
    call disk_checksum_at
    pop es
    cmp ax, [swap_sector+LOG_LOGIN_HEADER_SUM]
    jne .absent

    mov ax, [swap_sector+LOG_LOGIN_HEAD]
    cmp ax, LOG_LOGIN_BYTES
    jae .absent
    xor dx, dx
    mov cx, LOGIN_HISTORY_BYTES
    div cx
    test dx, dx
    jnz .absent
    mov cx, [swap_sector+LOG_LOGIN_USED]
    cmp cx, LOGIN_HISTORY_COUNT
    ja .absent
    je .data
    cmp ax, cx
    jne .absent
.data:
    mov si, LOG_BYTES
    mov cx, LOG_LOGIN_BYTES
    call disk_checksum_at
    cmp ax, [swap_sector+LOG_LOGIN_DATA_SUM]
    jne .absent
    mov cx, [swap_sector+LOG_LOGIN_USED]
    mov di, LOG_BYTES
    jcxz .done
.record:
    cmp word [es:di], 1
    jb .absent
    cmp word [es:di], HOME_ACCOUNTS
    ja .absent
    mov ax, [es:di+2]
    test al, 1
    jnz .absent
    cmp ax, 2*TTY_COUNT
    jae .absent
    add di, LOGIN_HISTORY_BYTES
    loop .record
.done:
    ; Older banks leave both the stamp payload and its checksum zero.
    ; A bad stamp checksum preserves the validated seconds-since-boot records.
    mov si, LOG_BYTES+LOG_LOGIN_BYTES
    mov cx, LOG_STAMP_BYTES
    call disk_checksum_at
    cmp ax, [swap_sector+LOG_STAMPS_SUM]
    je .return
    xor ax, ax
    mov di, si
    shr cx, 1
    rep stosw
.return:
    ret
.absent:
    mov word [swap_sector+LOG_LOGIN_TAG], 0
    ret

; Pick the newest validated login history from the usable banks.
disk_login_restore:
    test bp, 0x8000
    jnz .done
    cmp word [swap_sector+LOG_LOGIN_TAG], LOG_LOGIN_PRESENT
    jne .done
    mov ax, [swap_sector+LOG_GENERATION]
    cmp byte [disk_login_valid], 0
    je .select
    mov dx, ax
    sub dx, [disk_login_generation]
    jle .done
.select:
    mov byte [disk_login_valid], 1
    mov [disk_login_generation], ax
    mov ax, [swap_sector+LOG_LOGIN_HEAD]
    mov [login_head], ax
    mov ax, [swap_sector+LOG_LOGIN_USED]
    mov [login_used], ax
    push es
    push ds
    push ss
    pop es
    mov ax, BUILD_SRC
    mov ds, ax
    mov si, LOG_BYTES
    mov di, LOGIN_HISTORY_OFFSET
    mov cx, (LOG_LOGIN_BYTES+LOG_STAMP_BYTES)/2
    rep movsw
    pop ds
    pop es
.done:
    ret

disk_log_sync:
    cmp byte [disk_log_dirty], 0
    je .clean
    call media_verify_disk
    jc .error
    pusha
    push es
    mov ax, BUILD_SRC
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, LOG_DISK_SECTORS*256
    rep stosw
    push ds
    imul cx, [log_used], LOG_RECORD_BYTES/2
    mov ax, STORE_SEG
    mov ds, ax
    mov si, LOG_OFFSET
    xor di, di
    rep movsw
    pop ds
    mov cx, (LOG_LOGIN_BYTES+LOG_STAMP_BYTES)/2
    push ds
    push ss
    pop ds
    mov si, LOGIN_HISTORY_OFFSET
    mov di, LOG_BYTES
    rep movsw
    pop ds
    mov si, LOG_BYTES
    mov cx, LOG_LOGIN_BYTES
    call disk_checksum_at
    mov [disk_login_sum], ax
    add si, LOG_LOGIN_BYTES
    mov cx, LOG_STAMP_BYTES
    call disk_checksum_at
    mov [disk_stamp_sum], ax
    mov cx, LOG_BYTES
    call disk_checksum

    mov bx, [disk_log_slot]
    xor bx, 2
    push ax
    push bx
    mov dx, [disk_log_lbas+bx]
    inc dx
    push ds
    mov ax, BUILD_SRC
    mov ds, ax
    xor si, si
    mov cx, LOG_DISK_SECTORS
    mov al, 0x30
    call ata_transfer
    pop ds
    pop bx
    pop ax
    jc .bad

    push ax
    push ds
    pop es
    mov di, swap_sector
    xor ax, ax
    mov cx, 256
    rep stosw
    mov di, swap_sector
    mov si, disk_log_magic
    mov cx, disk_log_magic_end-disk_log_magic
    rep movsb
    pop ax
    mov [swap_sector+LOG_DATA_SUM], ax
    mov ax, [log_head]
    mov [swap_sector+LOG_HEAD], ax
    mov ax, [log_used]
    mov [swap_sector+LOG_USED], ax
    mov ax, [disk_log_generation]
    inc ax
    mov [swap_sector+LOG_GENERATION], ax
    mov si, swap_sector
    mov cx, LOG_HEADER_SUM
    call disk_checksum_at
    mov [swap_sector+LOG_HEADER_SUM], ax
    mov word [swap_sector+LOG_LOGIN_TAG], LOG_LOGIN_PRESENT
    mov ax, [login_head]
    mov [swap_sector+LOG_LOGIN_HEAD], ax
    mov ax, [login_used]
    mov [swap_sector+LOG_LOGIN_USED], ax
    mov ax, [disk_login_sum]
    mov [swap_sector+LOG_LOGIN_DATA_SUM], ax
    mov si, swap_sector+LOG_LOGIN_TAG
    mov cx, LOG_LOGIN_HEADER_SUM-LOG_LOGIN_TAG
    call disk_checksum_at
    mov [swap_sector+LOG_LOGIN_HEADER_SUM], ax
    mov ax, [disk_stamp_sum]
    mov [swap_sector+LOG_STAMPS_SUM], ax
    mov dx, [disk_log_lbas+bx]
    mov si, swap_sector
    mov cx, 1
    mov al, 0x30
    push bx
    call ata_transfer
    pop bx
    jc .bad
    inc word [disk_log_generation]
    mov [disk_log_slot], bx
    mov byte [disk_log_dirty], 0
    mov byte [disk_write_error], 0
    pop es
    popa
.clean:
    clc
    ret
.bad:
    pop es
    popa
.error:
    stc
    ret

disk_log_magic db "286BSD-LOG-v1",0
disk_log_magic_end:
disk_log_lbas dw CF_LOG_LBA_A, CF_LOG_LBA_B

%macro logdisk_bss 0
disk_log_slot resw 1
disk_log_generation resw 1
disk_log_valid resb 1
disk_log_loaded resb 1
disk_log_dirty resb 1
disk_login_valid resb 1
disk_login_generation resw 1
disk_login_sum resw 1
disk_stamp_sum resw 1
%endmacro
