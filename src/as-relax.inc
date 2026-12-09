; A wide branch keeps the original condition or CX operation and
; uses a 286 near jump for the taken path.
asm_disk_branch:
    push dx
    call skip_spaces
    mov bx, U(native_short)
    call asm_prefix
    pop dx
    jnc asm_native_branch
    push dx
    call asm_native_value
    pop dx
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    sub ax, [U(asm_line_address)]
    sub ax, 2
    cmp byte [U(asm_relax_phase)], 0
    je .wide
    call asm_relax_branch
    jc asm_invalid
    jnz .wide
    cmp dl, 0xe9
    jne asm_branch.emit
    mov dl, 0xeb
    jmp asm_branch.emit
.wide:
    cmp dl, 0xe9
    je asm_branch.emit
    cmp dl, 0xe0
    jae .loop
    sub ax, 3
    push ax
    xor dl, 1
    mov al, dl
    mov ah, 3
    call asm_word
    jmp .jump
.loop:
    sub ax, 5
    push ax
    mov al, dl
    mov ah, 2
    call asm_word
    jc .jump
    mov ax, 0x03eb
    call asm_word
.jump:
    pop ax
    jc asm_invalid
    push ax
    mov al, 0xe9
    call asm_byte
    pop ax
    jc asm_invalid
    jmp asm_word

asm_relax_changed db 0
asm_relax_at dw 0
asm_relax_count dw 0
asm_relax_size dw 0

asm_relax_begin:
    cmp word [U(asm_output_base)], 0
    jne .usage
    mov byte [U(asm_relax_phase)], ASM_RELAX_PLAN
    mov di, U(asm_program_output)
    mov cx, ASM_RELAX_HEAD_BYTES/2
    xor ax, ax
    rep stosw
    mov di, U(asm_repeat_frames_end)
    mov cl, ASM_RELAX_TAIL_BYTES/2
    rep stosw
    jmp asm_relax_rewind
.usage:
    say asm_usage
    stc
    ret

; Lay out every candidate as short initially. Replay with the label table
; and mark out-of-range branches for the next layout. No bytes are committed
; until a replay agrees with its layout and finds no more branches to widen.
asm_relax_next:
    mov ax, [U(asm_cursor)]
    mov bx, [U(asm_relax_at)]
    cmp byte [U(asm_pass)], 1
    jne .planned
    mov [U(asm_relax_size)], ax
    mov [U(asm_relax_count)], bx
    inc byte [U(asm_pass)]
    jmp asm_relax_rewind
.planned:
    cmp ax, [U(asm_relax_size)]
    jne asm_invalid
    cmp bx, [U(asm_relax_count)]
    jne asm_invalid
    cmp byte [U(asm_relax_changed)], 0
    je .emit
    call asm_disk_symbols_end
    call asm_disk_symbols_begin
    dec byte [U(asm_pass)]
    xor ax, ax
    mov [U(asm_origin_seen)], al
    mov [U(asm_origin)], ax
    jmp asm_relax_rewind
.emit:
    inc byte [U(asm_relax_phase)]
    dec ax
    mov [U(asm_output_last)], ax
    call asm_relax_rewind
    jmp asm_raw_prepare.stage

asm_relax_rewind:
    xor ax, ax
    mov [U(asm_relax_at)], ax
    mov [U(asm_relax_changed)], al
    ret

; AX holds the displacement from the end of the two-byte form.
; Return ZF for short, or CF for an error. Retain the planned width
; even after marking a branch, so later addresses do not move mid-pass.
asm_relax_branch:
    mov bx, [U(asm_relax_at)]
    cmp bx, ASM_RELAX_BITS
    jae .untracked
    inc word [U(asm_relax_at)]
    mov cx, bx
    and cl, 7
    mov ch, 1
    shl ch, cl
    shr bx, 3
    call asm_relax_map
    test [bx], ch
    jnz .done
    cmp byte [U(asm_pass)], 1
    je .zero
    call asm_signed_byte
    jnc .short
    cmp byte [U(asm_relax_phase)], ASM_RELAX_PLAN
    jne asm_invalid
    or [bx], ch
    mov byte [U(asm_relax_changed)], 1
.zero:
    xor ax, ax
.short:
    xor cx, cx
.done:
    ret
.untracked:
    or bx, bx
    ret

asm_relax_byte:
    cmp byte [U(asm_relax_phase)], ASM_RELAX_PLAN
    je .ready
    and di, ASM_RELAX_CHUNK-1
    mov [ASM_RELAX_OUTPUT+di], al
    cmp di, ASM_RELAX_CHUNK-1
    jne .ready
    pusha
    mov bx, ASM_RELAX_CHUNK
    mov dx, ASM_RELAX_OUTPUT
    call asm_raw_flush_from
    popa
    ret
.ready:
    clc
    ret

asm_relax_publish:
    mov bx, ax
    and bx, ASM_RELAX_CHUNK-1
    jz asm_raw_publish.name
    mov dx, ASM_RELAX_OUTPUT
    call asm_raw_flush_from
    jc asm_raw_publish.bad
    jmp asm_raw_publish.name
