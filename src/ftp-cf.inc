; The optional anonymous /cf view exposes only files in /spool/ftp.
ftp_cf_available:
    mov ax, ftp_cf_spool_name
    jmp ftp_disk_available

ftp_incoming_available:
    mov ax, ftp_incoming_name
ftp_disk_available:
    pusha
    push es
    mov si, ax
    call spool_select_directory
    pop es
    popa
    ret

ftp_cf_root:
    mov si, ftp_cf_spool_name
    jmp spool_select_directory
ftp_incoming_root:
    mov si, ftp_incoming_name
; Select a top-level spool directory named by DS:SI.
spool_select_directory:
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .missing
    call spool_select
    jc .missing
    call spool_find
    jc .missing
    call spool_is_directory
    jz .missing
    shr bx, 6
    mov [spool_parent_slot], bl
    mov ax, [es:di+SPOOL_ID]
    mov [spool_parent_id], ax
    clc
    ret
.missing:
    stc
    ret

ftp_cf_find:
    cmp byte [si], 0
    je .missing
    mov di, si
.name:
    mov al, [di]
    inc di
    cmp al, '/'
    je .missing
    test al, al
    jnz .name
    push es
    push si
    call ftp_cf_root
    pop si
    jc .restore
    call spool_find
    jc .restore
    call spool_is_directory
    jnz .restore
    mov [ftp_cf_record], bx
    mov cx, [es:di+SPOOL_LENGTH]
    pop es
    xor si, si
    mov byte [ftp_binary], FTP_FILE_CF
    clc
    ret
.restore:
    pop es
.missing:
    stc
    ret

ftp_cf_pin:
    mov bx, [ftp_cf_record]
ftp_disk_pin:
    mov [ftp_cf_pinned], bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    ret

ftp_cf_release:
    push bx
    xor bx, bx
    xchg bx, [ftp_cf_pinned]
    test bx, bx
    jz .done
    shr bx, 6
    dec byte [ss:SPOOL_REFS+bx-1]
.done:
    pop bx
    ret

ftp_cf_list:
    mov si, ftp_cf_spool_name
    jmp ftp_disk_list
ftp_incoming_list:
    mov si, ftp_incoming_name
ftp_disk_list:
    push es
    call spool_select_directory
    pop es
    jc ftp_missing
    mov al, [spool_parent_slot]
    mov [ftp_cf_list_slot], al
    mov ax, [spool_parent_id]
    mov [ftp_cf_list_id], ax
    mov byte [ftp_binary], FTP_LIST_CF
    mov si, SPOOL_RECORD
    xor cx, cx
    jmp ftp_transfer

ftp_disk_root_list:
    call ftp_incoming_available
    jc .without_incoming
    call ftp_cf_available
    jc .incoming_only
    mov si, ftp_all_root_list
    mov cx, ftp_all_root_list_end-ftp_all_root_list
    jmp ftp_transfer
.incoming_only:
    mov si, ftp_incoming_root_list
    mov cx, ftp_incoming_root_list_end-ftp_incoming_root_list
    jmp ftp_transfer
.without_incoming:
    call ftp_cf_available
    jc ftp_transfer
    mov si, ftp_cf_root_list
    mov cx, ftp_cf_root_list_end-ftp_cf_root_list
    jmp ftp_transfer

; Queue names directly from the directory table in STORE_SEG.
ftp_cf_pump_list:
    push es
    mov ax, STORE_SEG
    mov es, ax
.record:
    cmp cx, SPOOL_PARENT_SLOT+2
    jb .done
    mov bx, [ftp_position]
    cmp bx, [spool_limit]
    jae .complete
    add word [ftp_position], SPOOL_RECORD
    call spool_record_address
    jc .record
    cmp byte [es:di], 0
    je .record
    mov al, [es:di+SPOOL_PARENT_SLOT]
    test al, SPOOL_DIR
    jnz .record
    and al, SPOOL_SLOT_MASK
    cmp al, [ftp_cf_list_slot]
    jne .record
    mov ax, [es:di+SPOOL_PARENT_ID]
    cmp ax, [ftp_cf_list_id]
    jne .record
    mov si, di
.name:
    es lodsb
    test al, al
    jz .newline
    call net_put_byte
    dec cx
    jmp .name
.newline:
    mov al, 13
    call net_put_byte
    mov al, 10
    call net_put_byte
    sub cx, 2
    jmp .record
.done:
    pop es
    ret
.complete:
    pop es
    jmp ftp_cf_complete

; Read only the next sector while the data socket has room. Once queued,
; TCP owns the bytes and handles retransmission without another disk read.
ftp_cf_pump_file:
    cmp word [ftp_remaining], 0
    je ftp_cf_complete
    jcxz .done
    mov bx, [ftp_cf_pinned]
    mov si, [ftp_position]
    mov ax, si
    add ax, [ftp_remaining]
    call spool_queue_tcp
    jc .abort
    add [ftp_position], ax
    sub [ftp_remaining], ax
    jz ftp_cf_complete
.done:
    ret
.abort:
    mov byte [bp+tcp_close], 1
    ret

; Queue up to CX bytes from record BX at offset SI. AX is the promised
; end offset. Return the bytes queued in AX, or carry on a short file or
; disk error. The caller has reserved room for CX bytes in its TCP queue.
spool_queue_tcp:
    push es
    mov dx, STORE_SEG
    mov es, dx
    cmp ax, [es:bx+SPOOL_STORE+SPOOL_LENGTH]
    pop es
    ja .error
    sub ax, si
    cmp cx, ax
    jbe .sector
    mov cx, ax
.sector:
    call spool_data_lba
    mov ax, si
    shr ax, 9
    add dx, ax
    and si, 511
    mov ax, 512
    sub ax, si
    cmp cx, ax
    jbe .count
    mov cx, ax
.count:
    jcxz .empty
    call cf_cache_fetch
    jc .error
    add si, dx
    push es
    mov ax, STORE_SEG
    mov es, ax
    push cx
.queue:
    es lodsb
    call net_put_byte
    loop .queue
    pop ax
    pop es
    clc
    ret
.empty:
    xor ax, ax
    ret
.error:
    stc
    ret

ftp_cf_complete:
    mov byte [ftp_stage], FTP_FINISH
    mov byte [bp+tcp_close], 1
    ret

; Reserve an unnamed slot until clean FIN. Ordinary spool writers skip
; this record while it is pinned, and directory readers do not see it.
ftp_incoming_reserve:
    mov di, FTP_UPLOAD_PATH
    mov dx, FTP_UPLOAD_PATH+SPOOL_PARENT_SLOT-1
    call ftp_upload_name
    jc .return
    push es
    call ftp_incoming_root
    jc .restore
    call ftp_incoming_leaf
    call spool_find
    jnc .exists
    call spool_free_slot
    jc .restore
    call ftp_disk_pin
    mov al, [spool_parent_slot]
    mov [ftp_upload_slot], al
    mov ax, [spool_parent_id]
    mov [ftp_upload_id], ax
    mov byte [ftp_upload_cf], 1
    clc
.restore:
    pop es
.return:
    ret
.exists:
    stc
    jmp .restore

ftp_incoming_receive:
    jcxz .end
    mov ax, SPOOL_MAX
    sub ax, [ftp_upload_size]
    cmp cx, ax
    ja .oversize
    mov di, FTP_STORE_OFFSET
    push cx
    call ..@ftp_read_data
    pop cx
    push es
    mov ax, STORE_SEG
    mov es, ax
    mov ax, [ftp_upload_size]
    mov bx, [ftp_cf_pinned]
    mov si, FTP_STORE_OFFSET
    call spool_write_span
    pop es
    jc .write_error
    mov [ftp_upload_size], ax
.end:
    cmp byte [bp+tcp_close], 0
    je .done
    call ftp_incoming_publish
    jc .conflict
    mov byte [ftp_stage], FTP_FINISH
.done:
    ret
.oversize:
    mov ax, ftp_incoming_full
    jmp ftp_receive.fail
.conflict:
    mov ax, ftp_incoming_conflict
    jmp ftp_receive.fail
.write_error:
    mov ax, ftp_incoming_error
    jmp ftp_receive.fail

ftp_incoming_publish:
    push es
    call ftp_incoming_root
    jc .restore
    mov al, [spool_parent_slot]
    cmp al, [ftp_upload_slot]
    jne .conflict
    mov ax, [spool_parent_id]
    cmp ax, [ftp_upload_id]
    jne .conflict
    call ftp_incoming_leaf
    call spool_find
    jnc .conflict
    call spool_name_size
    jc .restore
    mov bx, [ftp_cf_pinned]
    call spool_record_address
    jc .restore
    mov ax, [ftp_upload_size]
    mov [es:di+SPOOL_LENGTH], ax
    xor dx, dx
    call spool_publish
.restore:
    pop es
    ret
.conflict:
    stc
    jmp .restore

; Spool lookup reads basenames from the kernel data segment.
ftp_incoming_leaf:
    push ds
    push es
    push ds
    pop es
    push ss
    pop ds
    mov si, FTP_UPLOAD_PATH
    mov di, rx_packet
    mov cx, SPOOL_PARENT_SLOT
    rep movsb
    pop es
    pop ds
    mov si, rx_packet
    ret

ftp_cf_name db "cf",0
ftp_cf_spool_name db "ftp",0
ftp_incoming_name db "incoming",0
ftp_cf_pwd db '257 "/cf"',13,10,0
ftp_incoming_pwd db '257 "/incoming"',13,10,0
ftp_cf_root_list db "pub",13,10,"tmp",13,10,"cf",13,10
ftp_cf_root_list_end:
ftp_incoming_root_list db "pub",13,10,"tmp",13,10,"incoming",13,10
ftp_incoming_root_list_end:
ftp_all_root_list db "pub",13,10,"tmp",13,10,"cf",13,10,"incoming",13,10
ftp_all_root_list_end:
ftp_incoming_full db "552 Upload exceeds 32767 bytes",13,10,0
ftp_incoming_conflict db "450 Incoming directory changed during transfer",13,10,0
ftp_incoming_error db "451 Could not write to CF",13,10,0
