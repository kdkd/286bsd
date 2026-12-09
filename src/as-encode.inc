asm_label:
    cmp byte [U(asm_pass)], 2
    je asm_label_valid
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(asm_cursor)]
    xor dx, dx
    cmp byte [U(asm_absolute_mode)], 0
    je asm_label_define
    mov ax, [U(asm_absolute_cursor)]
    mov dl, ASM_SYMBOL_ABSOLUTE
asm_label_define:
    push ax
    push dx
%endif
    mov bx, si
.check:
    mov al, [bx]
    test al, al
    jz .name
%ifdef CF_COMMAND_OVERLAYS
    call asm_pp_identifier_char
%else
    cmp al, '.'
    je .character
    call cc_id_char
%endif
    jc asm_label_invalid
.character:
    inc bx
    mov ax, bx
    sub ax, si
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, ASM_SYMBOL_NAME_BYTES-1
%else
    cmp ax, ASM_NAME_BYTES-1
%endif
    jbe .check
    jmp asm_label_invalid
.name:
    cmp bx, si
    je asm_label_invalid
    call asm_find_symbol
    jnc asm_label_invalid
%ifdef CF_COMMAND_OVERLAYS
    sub bx, si
    pop dx
    pop ax
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    jne asm_disk_symbol_add
%endif
    push ax
    lea ax, [bx+di+ASM_SYMBOL_NAME]
    cmp ax, [U(asm_symbol_limit)]
    ja asm_label_full
    mov [U(asm_symbol_end)], ax
    pop ax
    or bl, dl
    mov [di+ASM_SYMBOL_TAG], bl
    and bl, 0xff ^ ASM_SYMBOL_ABSOLUTE
    mov [di+ASM_SYMBOL_VALUE], ax
    push di
    push cx
    add di, ASM_SYMBOL_NAME
    mov cx, bx
    rep movsb
    pop cx
    pop di
%else
    cmp di, U(asm_symbols)+ASM_SYMBOL_COUNT*ASM_SYMBOL_BYTES
    jae asm_invalid
    mov ax, [U(asm_cursor)]
    mov [di+ASM_SYMBOL_VALUE], ax
    add word [U(asm_symbol_end)], ASM_SYMBOL_BYTES
    call copy_string
%endif
asm_label_valid:
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
asm_label_full:
    pop ax
    jmp asm_invalid
%endif

asm_label_invalid:
%ifdef CF_COMMAND_OVERLAYS
    add sp, 4
%endif
    jmp asm_invalid

; Find the full label name, or return the first unused symbol slot.
asm_symbol:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], '.'
    jne asm_find_symbol
    cmp word [U(asm_output_base)], U(asm_output)
    jne asm_scoped_symbol
%endif
asm_find_symbol:
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    jne asm_disk_symbol_find
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov di, [U(asm_symbol_table)]
    push dx
    mov dx, [U(asm_symbol_end)]
    call asm_match_symbols
    pop dx
    ret

; Search packed symbols in ES:DI up to the address in DX.
asm_match_symbols:
%else
    mov di, U(asm_symbols)
%endif
.next:
%ifdef CF_COMMAND_OVERLAYS
    cmp di, dx
%else
    cmp di, [U(asm_symbol_end)]
%endif
    je asm_invalid
%ifdef CF_COMMAND_OVERLAYS
    ; The tag stores the name length and marks absolute EQU values.
    xor ax, ax
    mov al, [di+ASM_SYMBOL_TAG]
    and al, 0xff ^ ASM_SYMBOL_ABSOLUTE
    push cx
    push si
    push di
    mov cx, ax
    add di, ASM_SYMBOL_NAME
    repe cmpsb
    jne .compared
    cmp byte [si], 0
.compared:
    pop di
    pop si
    pop cx
    je .found
    add di, ax
    add di, ASM_SYMBOL_NAME
%else
    call same
    je .found
    add di, ASM_SYMBOL_BYTES
%endif
    jmp .next
.found:
    clc
    ret

asm_jmp:
    mov dl, 0xe9
    jmp asm_branch
asm_call:
    mov dl, 0xe8
    jmp asm_branch
asm_jz:
    mov dl, 0x74
    jmp asm_branch
asm_jnz:
    mov dl, 0x75
asm_branch:
    call skip_spaces
    xor ax, ax
    cmp byte [U(asm_pass)], 1
    je .emit
    call asm_symbol
    jc asm_invalid
    mov ax, [di+ASM_SYMBOL_VALUE]
    sub ax, [U(asm_cursor)]
    sub ax, 2
.emit:
%ifdef CF_COMMAND_OVERLAYS
    cmp dl, 0xe9
    je .near
    cmp dl, 0xe8
    je .near
%else
    test dl, 0x80
    jnz .near
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, 127
    jg asm_invalid
    cmp ax, -128
    jl asm_invalid
%endif
    mov ah, al
    mov al, dl
    jmp asm_word
.near:
    dec ax
    push ax
    mov al, dl
    call asm_byte
    pop ax
    jc asm_invalid
    jmp asm_word

asm_mov_ah:
    call asm_end_line
    jc asm_invalid
    mov ax, 0xe088
    jmp asm_word

asm_mov_al:
    call asm_number
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    mov dl, al
    call asm_end_line
    jc asm_invalid
    mov ah, dl
    mov al, 0xb0
    jmp asm_word

asm_mov_ax:
    mov al, 0xb8
    jmp asm_ax_immediate
asm_cmp_ax:
    mov al, 0x3d
    jmp asm_ax_immediate
asm_add_ax:
    mov al, 0x05
    jmp asm_ax_immediate
asm_sub_ax:
    mov al, 0x2d
asm_ax_immediate:
    push ax
    call asm_number
    pop cx
    jc asm_invalid
    mov dx, ax
    call asm_end_line
    jc asm_invalid
    mov al, cl
    call asm_byte
    jc asm_invalid
    mov ax, dx
    jmp asm_word

asm_push:
    mov dl, 0x50
    jmp asm_register
asm_pop:
    mov dl, 0x58
    jmp asm_register
asm_inc:
    mov dl, 0x40
    jmp asm_register
asm_dec:
    mov dl, 0x48
asm_register:
    call skip_spaces
    mov ax, [si]
    mov di, U(asm_register_names)
    mov cx, 8
    repne scasw
    jne asm_invalid
    add si, 2
    call asm_end_line
    jc asm_invalid
    mov al, dl
    add al, 7
    sub al, cl
    jmp asm_byte

asm_out:
    call asm_number
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    mov dl, al
    call skip_spaces
    mov bx, U(asm_out_suffix)
    call asm_prefix
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    mov ah, dl
    mov al, 0xe6
    jmp asm_word

asm_ret:
    mov al, 0xc3
    jmp asm_fixed
asm_nop:
    mov al, 0x90
    jmp asm_fixed
asm_cli:
    mov al, 0xfa
    jmp asm_fixed
asm_sti:
    mov al, 0xfb
asm_fixed:
    call asm_end_line
    jc asm_invalid
    jmp asm_byte

asm_db:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_output)
    jne overlay_asm_db
%endif
    call asm_number
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    call asm_end_line
    jc asm_invalid
    jmp asm_byte

asm_dw:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_output)
    jne overlay_asm_dw
%endif
    call asm_number
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    jmp asm_word

%ifdef CF_COMMAND_OVERLAYS
; Remove the queued prefix before emitting it so only the opcode receives it.
asm_emit_segment:
    push ax
    xor al, al
    xchg al, [U(asm_segment_override)]
    call asm_byte
    pop ax
    ret
asm_segment_override db 0
%endif

asm_word:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(asm_segment_override)], 0
    je .opcode
    call asm_emit_segment
    jc asm_invalid
.opcode:
%endif
    mov di, [U(asm_cursor)]
%ifdef CF_COMMAND_OVERLAYS
    cmp di, [U(asm_output_last)]
    jae asm_invalid
    cmp word [U(asm_output_base)], 0
    je asm_raw_word
%else
    cmp di, U(asm_output)+CLOCK_MODULE_BYTES-2
    ja asm_invalid
%endif
    stosw
    jmp asm_advance
asm_byte:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(asm_segment_override)], 0
    je .opcode
    call asm_emit_segment
    jc asm_invalid
.opcode:
%endif
    mov di, [U(asm_cursor)]
%ifdef CF_COMMAND_OVERLAYS
    cmp di, [U(asm_output_last)]
%else
    cmp di, U(asm_output)+CLOCK_MODULE_BYTES-1
%endif
    ja asm_invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], 0
    je asm_raw_byte
%endif
    stosb
asm_advance:
    mov [U(asm_cursor)], di
    clc
    ret
