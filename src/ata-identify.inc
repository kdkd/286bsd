%define ATA_ID_MODEL 27
%define ATA_ID_MODEL_WORDS 20
%define ATA_ID_CAPABILITIES 49
%define ATA_ID_LBA_SECTORS 60
%define ATA_ID_FEATURES 82
%define ATA_ID_COMMANDS 83
%define ATA_ID_ENABLED 85
%define ATA_ID_DEFAULTS 87
%define ATA_ID_VALID_MASK 0xc000
%define ATA_ID_VALID 0x4000
%define ATA_ID_FLUSH 0x1000
%define ATA_ID_WRITE_CACHE 0x0020

; The boot volume probe has already read LBA 0. Identify that same master
; with the normal PIO data path and leave disk discovery unchanged on error.
ata_boot_log:
    push es
    push ss
    pop es
    mov si, ata_prefix
    mov di, ATA_LOG_OFFSET
    mov cx, ata_prefix_end-ata_prefix
    rep movsb
    cmp byte [ata_readable], 0
    je .unreadable
    push di
    push ds
    pop es
    mov di, swap_sector
    call ata_identify
    push ss
    pop es
    pop di
    jc .no_model
    test word [swap_sector], 4     ; An incomplete IDENTIFY response.
    jnz .no_model
    call ata_cache_policy
    mov si, swap_sector+2*ATA_ID_MODEL
    mov al, '<'
    stosb
    mov bx, di
    mov cx, ATA_ID_MODEL_WORDS
.model:
    lodsw
    xchg al, ah                   ; ATA strings store the first byte high.
    call .model_char
    mov al, ah
    call .model_char
    loop .model
.trim:
    cmp di, bx
    je .no_model_marker
    dec di
    cmp byte [ss:di], ' '
    je .trim
    inc di
    mov al, '>'
    stosb
    test word [swap_sector+2*ATA_ID_CAPABILITIES], 0x0200
    jz .end_line
    mov ax, [swap_sector+2*ATA_ID_LBA_SECTORS]
    mov dx, [swap_sector+2*ATA_ID_LBA_SECTORS+2]
    mov bx, dx
    or bx, ax
    jz .end_line
    push ax
    mov ax, ', '
    stosw
    pop ax
    call ata_log_decimal
    mov si, ata_sectors
    mov cx, ata_sectors_end-ata_sectors
    rep movsb
    jmp .publish
.end_line:
    mov ax, 0x0a0d
    stosw
    xor al, al
    stosb
.publish:
    pop es
    xor si, si
    jmp boot_log

.model_char:
    cmp al, ' '
    jb .blank
    cmp al, '~'
    jbe .printable
.blank:
    mov al, ' '
.printable:
    cmp al, ' '
    jne .store
    cmp di, bx
    je .skip
.store:
    stosb
.skip:
    ret
.no_model_marker:
    dec di
.no_model:
    mov si, ata_no_model
    mov cx, ata_no_model_end-ata_no_model
    jmp .copy_suffix
.unreadable:
    mov si, ata_no_master
    mov cx, ata_no_master_end-ata_no_master
.copy_suffix:
    rep movsb
    jmp .publish

; Keep the normal flush when supported or when the cache state is unknown.
; Completed sector writes suffice for devices with a reported uncached path.
ata_cache_policy:
    mov ax, [swap_sector+2*ATA_ID_COMMANDS]
    and ax, ATA_ID_VALID_MASK | ATA_ID_FLUSH
    cmp ax, ATA_ID_VALID
    jne .done
    test word [swap_sector+2*ATA_ID_FEATURES], ATA_ID_WRITE_CACHE
    jz .uncached
    mov ax, [swap_sector+2*ATA_ID_DEFAULTS]
    and ax, ATA_ID_VALID_MASK
    cmp ax, ATA_ID_VALID
    jne .done
    test word [swap_sector+2*ATA_ID_ENABLED], ATA_ID_WRITE_CACHE
    jnz .done
.uncached:
    mov byte [ata_flush_required], 0
.done:
    ret

; Read the primary master's IDENTIFY DEVICE block into ES:DI.
ata_identify:
    push bp
    mov bp, 1
    mov al, 0xa0
    call ata_select
    jc ata_primary_command.failure
    mov dx, ATA_DATA+2
    xor al, al
    out dx, al
    inc dx
    out dx, al
    inc dx
    out dx, al
    inc dx
    out dx, al
    add dx, 2
    mov al, 0xec
    jmp ata_primary_command.issue

; Append unsigned DX:AX in decimal to the persistent boot message.
ata_log_decimal:
    xor cx, cx
    mov bx, 10
.divide:
    mov si, ax
    mov ax, dx
    xor dx, dx
    div bx
    xchg ax, si
    div bx
    push dx
    inc cx
    mov dx, si
    or si, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    stosb
    loop .digit
    ret

%ifdef CF_XTIDE
    %define ATA_BUS "XTIDE"
%else
    %define ATA_BUS "ATA"
%endif
ata_readable db 0
ata_flush_required db 1
ata_prefix db "wdc0: ",ATA_BUS," PIO at ",ATA_DATA_TEXT,", "
ata_prefix_end:
ata_sectors db " sectors (LBA28)",13,10,0
ata_sectors_end:
ata_no_model db "primary master, model unavailable",13,10,0
ata_no_model_end:
ata_no_master db "no readable primary master",13,10,0
ata_no_master_end:
%if (ata_prefix_end-ata_prefix)+2*ATA_ID_MODEL_WORDS+14+(ata_sectors_end-ata_sectors) > ATA_LOG_BYTES
    %error ATA probe message exceeds its buffer
%endif
