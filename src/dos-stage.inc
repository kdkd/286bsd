; The standalone FreeDOS loader can preload source before protected mode.
; CF loaders read their source volume from disk when requested.
dos_stage_source:
    cmp word [0], 0x20cd
    jne .done
    cmp word [boot_high], 0
    je .done
    mov ax, [template_real]
    add ax, CORE_AUX_PARAS
    mov dx, ax
    add dx, 0x1000
    cmp dx, [2]
    ja .done
    mov [dos_stage_segment], ax
    mov dx, dos_source_name
    call stage_file
    mov [dos_stage_length], ax
    mov ax, [dos_stage_segment]
    cmp word [dos_stage_length], 0
    je .tree_limit
    add ax, 0x1000
.tree_limit:
    mov dx, ax
    add dx, 0x1000
    cmp dx, [2]
    ja .done
    mov [dos_tree_segment], ax
    mov dx, dos_tree_name
    call stage_open
    jc .done
    mov cx, DOS_TREE_BANK_BYTES
    call stage_read
    mov [dos_tree_length], ax
    cmp ax, DOS_TREE_BANK_BYTES
    jne .tree_close
    mov ax, [dos_tree_segment]
    add ax, 0x1000
    mov dx, ax
    add dx, 0x1000
    cmp dx, [2]
    ja .tree_close
    mov cx, DOS_TREE_BANK_BYTES
    call stage_read
    mov [dos_tree2_length], ax
.tree_close:
    call stage_close
.done:
    push cs
    pop ds
    push cs
    pop es
    cld
    ret

stage_file:
    call stage_open
    jc .missing
    mov cx, DOS_STAGE_BYTES
    call stage_read
    jmp stage_close
.missing:
    xor ax, ax
    ret

; Open DS:DX while preserving the requested real-mode destination in AX.
stage_open:
    push ax
    mov ax, 0x3d00
    int 0x21
    mov bx, ax
    pop ax
    ret

stage_read:
    push ds
    push bx
    mov ds, ax
    xor dx, dx
    mov ah, 0x3f
    int 0x21
    jnc .done
    xor ax, ax
.done:
    pop bx
    pop ds
    ret

stage_close:
    push ax
    mov ah, 0x3e
    int 0x21
    pop ax
    ret

dos_source_name db "286SRC.NSK",0
dos_tree_name db "286TREE.NSK",0
