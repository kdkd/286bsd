; DX is the read-only root sector and BX the target data cache index.
cf_ro_root_get:
    push ax
    xor al, al
    jmp short cf_ro_root_put.transfer

cf_ro_root_put:
    push ax
    mov al, 1
.transfer:
    cmp dx, CF_ROOT_LBA
    jb .extra
    cmp dx, CF_ROOT_LBA+cf_root_sectors
    jb .root
.extra:
%if CF_ROOT_EXTRA
    cmp dx, CF_SPOOL_LBA-cf_root_extra_sectors
    jb .bad
    cmp dx, CF_SPOOL_LBA
    jae .bad
%else
    jmp .bad
%endif
.root:
    push es
    push di
    push cx
    mov cx, STORE_SEG
    mov es, cx
    mov di, bx
    shl di, 8
    add di, CF_DATA_CACHE
    test al, al
    jnz .put
    call cf_ro_get
    jmp .restore
.put:
    call cf_ro_put
.restore:
    pop cx
    pop di
    pop es
    pop ax
    ret
.bad:
    pop ax
    stc
    ret
