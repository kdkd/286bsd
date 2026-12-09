; Leave room for the worker executable header before the assembled code.
; The source reader keeps only its current chunk and include frame states.
%include "as-preprocess.inc"
%define ASM_TEXT_BYTES 3072
%define ASM_RAW_BYTES 5120
asm_program_output equ cc_source+EXEC_HEADER
asm_source_buffer equ asm_program_output+ASM_RAW_BYTES
asm_native_symbols equ asm_program_output+ASM_TEXT_BYTES
asm_raw_symbols equ asm_program_output+512
%ifdef CF_AS_STORAGE
asm_disk_symbols db 0
asm_relax_phase db 0
asm_explicit_near db 0
%endif
%if asm_native_symbols+ASM_NATIVE_SYMBOL_SPACE > asm_source_buffer
    %error Native assembler symbols overlap its source buffer
%endif
%if asm_raw_symbols+ASM_RAW_SYMBOL_SPACE > asm_source_buffer
    %error Raw assembler symbols overlap its source buffer
%endif

overlay_as_program:
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    jz .usage
    mov [U(cc_output)], dx
    call shell_path_operand
    jc .usage
    mov bx, U(asm_program_output)
    mov dx, U(asm_program_output)+ASM_TEXT_BYTES-1
    cmp byte [U(asm_raw)], 0
    je .assemble
    mov dx, U(asm_program_output)+FILE_CAPACITY-1
    pusha
    mov si, [U(cc_output)]
    call spool_target_path
    popa
    jc .assemble
    xor bx, bx
    mov dx, SPOOL_MAX-1         ; Probe the first pass beyond the spool limit.
.assemble:
    mov word [U(asm_origin)], 0
    mov byte [U(asm_origin_seen)], 0
    mov word [U(asm_include_count)], 0
    mov word [U(asm_include_next)], 0
    call assemble_source
%ifdef CF_AS_STORAGE
    pushf
    cmp byte [U(asm_disk_symbols)], 0
    je .assembled
    call asm_disk_symbols_end
.assembled:
    popf
%endif
    jc .failed
    mov bx, U(asm_program_output)
    mov ax, [U(asm_cursor)]
    sub ax, [U(asm_output_base)]
    cmp byte [U(asm_raw)], 0
    jne asm_save_raw
    xor cx, cx
    mov dx, U(asm_written)
    jmp save_native_program
.usage:
    say asm_usage
.failed:
    call asm_raw_abort
    mov ax, 1
    ret

; Save the assembled bytes without a worker executable header.
asm_save_raw:
    cmp byte [U(asm_raw_stage)], 0
    jne asm_raw_publish
    pusha
    mov si, [U(cc_output)]
    call spool_target_path
    popa
    jc .ram
    mov si, bx
    mov bx, ax
    mov cx, SPOOL_REPLACE
    call spool_write_buffer
    jnz write_error
    jmp .written
.ram:
    cmp ax, FILE_CAPACITY
    ja write_error
    push ax
    push bx
    mov si, [U(cc_output)]
    call update_file
    pop si
    pop cx
    jc write_error
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_TEXT
    mov [di+FILE_LENGTH], cx
    add di, FILE_DATA
    rep movsb
    mov byte [di], 0
.written:
    mov si, U(asm_written)
    jmp save_native_program.written

; Consume a leading label. Storage declarations also allow a bare name.
asm_scoped_line:
    mov bx, si
.scan:
    mov al, [bx]
    cmp al, ':'
    je .found
    cmp al, ' '
    jbe .storage
    inc bx
    jmp .scan
.storage:
    test al, al
    jz .none
    push bx
    push si
    lea si, [bx+1]
    call skip_spaces
    call asm_named_storage
    pop si
    pop bx
    jc .none
    mov al, [si]
    sub al, '0'
    cmp al, 9
    jbe asm_invalid
.found:
    mov byte [bx], 0
    inc bx
    push bx
    call asm_scoped_label
    pop si
    jc .done
    call skip_spaces
.none:
    clc
.done:
    ret

asm_named_storage:
    mov di, U(asm_storage_directives)
.next:
    mov bx, [di]
    test bx, bx
    jz asm_invalid
    call asm_prefix
    jnc .found
    add di, 2
    jmp .next
.found:
    ret

; A nonlocal label sets the scope even on the second pass. EQU keeps it.
asm_scoped_label:
    cmp byte [si], '.'
    je .local
    push si
    call asm_label
    pop si
    jc .done
    mov di, U(asm_scope)
    call copy_string
    clc
.done:
    ret
.local:
    call asm_qualify
    jc .done
    jmp asm_label

asm_scoped_symbol:
    push si
    call asm_qualify
    jc .done
    call asm_find_symbol
.done:
    pop si
    ret

; Use the same spelling for .local and its explicitly qualified name.
asm_qualify:
    cmp byte [si], '.'
    jne .plain
    cmp byte [si+1], '.'
    je .plain
    push ax
    push cx
    push di
    push si
    mov di, U(asm_qualified)
    mov si, U(asm_scope)
    call copy_string
    dec di
    pop si
    mov cx, U(asm_qualified)+ASM_SYMBOL_NAME_BYTES
    sub cx, di
.letter:
    lodsb
    stosb
    test al, al
    loopnz .letter
    jnz .long
    mov si, U(asm_qualified)
    clc
    jmp .restore
.long:
    stc
.restore:
    pop di
    pop cx
    pop ax
    ret
.plain:
    clc
    ret

overlay_asm_db:
    push bp
    mov bp, U(asm_byte)
    jmp asm_data_list
overlay_asm_dw:
    push bp
    mov bp, U(asm_word)
asm_data_list:
.value:
    cmp bp, U(asm_byte)
    jne .number
    call skip_spaces
    cmp byte [si], '"'
    je .string
    cmp byte [si], 39
    je .string
.number:
    call asm_native_value
    jc .done
    cmp bp, U(asm_byte)
    jne .store
    test ah, ah
    jnz .invalid
.store:
    call bp
    jc .done
.separator:
    call skip_spaces
    cmp byte [si], ','
    jne .finish
    inc si
    jmp .value
.string:
    mov dl, [si]
    inc si
.character:
    lodsb
    cmp al, dl
    je .separator
    test al, al
    jz .invalid
    call asm_byte
    jnc .character
    jmp .done
.finish:
    call asm_end_line
.done:
    pop bp
    ret
.invalid:
    stc
    jmp .done

asm_native_dd:
    mov bp, 2
    jmp asm_wide_data

asm_native_dq:
    mov bp, 4
asm_wide_data:
.value:
    call asm_wide_value
    jc asm_invalid
    call asm_wide_write
    jc .done
    call skip_spaces
    cmp byte [si], ','
    jne asm_end_line
    inc si
    jmp .value
.done:
    ret

asm_wide_value:
    mov ax, bp
    shl ax, 1
    add ax, U(asm_wide_literal)
    mov [U(asm_wide_end)], ax
    mov di, U(asm_wide_literal)
    mov cx, bp
    xor ax, ax
    rep stosw
    call skip_spaces
    mov al, [si]
    cmp al, '-'
    je .number
    cmp al, '+'
    je .number
    sub al, '0'
    cmp al, 9
    jbe .number
    call asm_native_value
    mov [U(asm_wide_literal)], ax
    ret
.number:
    jmp asm_wide_number

asm_wide_write:
    mov bx, U(asm_wide_literal)
    mov cx, bp
.word:
    mov ax, [bx]
    call asm_word
    jc .done
    add bx, 2
    loop .word
    clc
.done:
    ret

; Accumulate one unsigned magnitude in little-endian 16-bit limbs.
asm_wide_number:
    mov byte [U(asm_wide_negative)], 0
    cmp byte [si], '-'
    jne .plus
    inc byte [U(asm_wide_negative)]
    inc si
    jmp .radix
.plus:
    cmp byte [si], '+'
    jne .radix
    inc si
.radix:
    mov cx, 10
    cmp word [si], 0x7830
    je .hex
    cmp word [si], 0x5830
    jne .start
.hex:
    add si, 2
    mov cx, 16
.start:
    push si
.digit:
    mov bl, [si]
    cmp bl, '0'
    jb .end
    sub bl, '0'
    cmp bl, 9
    jbe .check
    mov bl, [si]
    or bl, 0x20
    sub bl, 'a'
    cmp bl, 5
    ja .end
    add bl, 10
.check:
    xor bh, bh
    cmp bx, cx
    jae .end
    mov di, U(asm_wide_literal)
.limb:
    mov ax, [di]
    mul cx
    add ax, bx
    adc dx, 0
    stosw
    mov bx, dx
    cmp di, [U(asm_wide_end)]
    jb .limb
    test bx, bx
    jnz .overflow
    inc si
    jmp .digit
.overflow:
    pop bx
    jmp asm_invalid
.end:
    pop bx
    cmp si, bx
    je asm_invalid
    cmp byte [U(asm_wide_negative)], 0
    je .valid
    cmp word [di-2], 0x8000
    ja asm_invalid
    jb .negate
    mov bx, U(asm_wide_literal)
.lower:
    add bx, 2
    cmp bx, di
    je .negate
    cmp word [bx-2], 0
    jne asm_invalid
    jmp .lower
.negate:
    mov di, U(asm_wide_literal)
    mov cx, bp
    stc
.complement:
    not word [di]
    adc word [di], 0
    inc di
    inc di
    loop .complement
.valid:
    clc
    ret

; Try the native-only operand forms before the clock instruction table.
asm_native_instruction:
    mov bx, U(asm_native_patterns)
    cmp byte [U(asm_absolute_mode)], 0
    je .try
    mov bx, U(asm_absolute_patterns)
.try:
    mov dx, [bx]
    test dx, dx
    jz .unknown
    push bx
    mov bx, dx
    call asm_prefix
    pop bx
    jnc .emit
    add bx, 4
    jmp .try
.emit:
    push bp
    call [bx+2]
    pop bp
    jc .done
.handled:
    mov ax, 1
.done:
    ret
.unknown:
    cmp byte [U(asm_absolute_mode)], 0
    jne .equ
    call asm_native_fixed
    jc .done
    test ax, ax
    jnz .handled
.equ:
    push si
    call asm_native_equ
    pop si
    jc .done
    test ax, ax
    jnz .done
    cmp byte [U(asm_absolute_mode)], 0
    jne asm_invalid
    cmp byte [si], 'j'
    jne .other
    inc si
    call asm_native_condition
    jnc .handled
    ret
.other:
    clc
    ret

; NAME equ VALUE adds an absolute symbol to the shared label table.
asm_native_equ:
    mov bx, si
.scan:
    lodsb
    test al, al
    jz .other
    cmp al, ' '
    ja .scan
    lea di, [si-1]
    call skip_spaces
    cmp word [si], 'eq'
    jne .other
    cmp byte [si+2], 'u'
    jne .other
    cmp byte [si+3], ' '
    ja .other
    mov al, [bx]
    sub al, '0'
    cmp al, 9
    jbe asm_invalid
    mov byte [di], 0
    add si, 3
    push bx
    call asm_equ_value
    pop bx
    jc asm_invalid
    cmp byte [U(asm_pass)], 2
    je .done
    mov si, bx
    call asm_qualify
    jc asm_invalid
    mov dl, ASM_SYMBOL_ABSOLUTE
    call asm_label_define
    jc asm_invalid
.done:
    mov ax, 1
    clc
    ret
.other:
    xor ax, ax
    ret

asm_equ_value:
    call asm_absolute_expr
    jc asm_invalid
    jmp asm_end_line

asm_absolute_expr:
    mov byte [U(asm_equ_expr)], 1
    call asm_pp_logic_or
    mov byte [U(asm_equ_expr)], 0
    ret

; Repeat one data value using a count fixed on the first pass.
asm_native_times:
    call asm_absolute_expr
    jc asm_invalid
    test ax, ax
    js asm_invalid
    call skip_spaces
    push ax
    mov bp, U(asm_byte)
    mov bx, U(pattern_db)
    call asm_prefix
    jnc .value
    mov bp, U(asm_word)
    mov bx, U(pattern_dw)
    call asm_prefix
    jc .try_wide
.value:
    call asm_native_value
    pop cx
    jc asm_invalid
    jmp asm_repeat_data
.try_wide:
    mov bp, 2
    mov bx, U(native_dd)
    call asm_prefix
    jnc .wide
    mov bp, 4
    mov bx, U(native_dq)
    call asm_prefix
    jc .bad
.wide:
    call asm_wide_value
    jc .bad
    call asm_end_line
    pop cx
    jc asm_invalid
    jcxz .done
.wide_repeat:
    push cx
    call asm_wide_write
    pop cx
    jc .done
    loop .wide_repeat
.done:
    ret
.bad:
    pop ax
    jmp asm_invalid

asm_repeat_data:
    call asm_end_line
    jc asm_invalid
    cmp bp, U(asm_word)
    je .repeat
    test ah, ah
    jnz asm_invalid
.repeat:
    jcxz .done
.emit:
    call bp
    jc .done
    loop .emit
.done:
    ret

; Absolute storage advances its address without writing to the output.
asm_native_absolute:
    call asm_equ_value
    jc asm_invalid
    mov [U(asm_absolute_cursor)], ax
    mov byte [U(asm_absolute_mode)], 1
    ret

; Reservations in flat output emit zeros.
asm_native_resb:
    xor cx, cx
    jmp asm_reserve_data
asm_native_resw:
    mov cx, 1
    jmp asm_reserve_data
asm_native_resd:
    mov cx, 2
    jmp asm_reserve_data
asm_native_resq:
    mov cx, 3
asm_reserve_data:
    push cx
    call asm_equ_value
    pop cx
    jc asm_invalid
    jcxz .count
.scale:
    shl ax, 1
    jc asm_invalid
    loop .scale
.count:
    test ax, ax
    js asm_invalid
    cmp byte [U(asm_absolute_mode)], 0
    jne .absolute
    mov cx, ax
    xor ax, ax
    mov bp, U(asm_byte)
    jmp asm_repeat_data
.absolute:
    add ax, [U(asm_absolute_cursor)]
    jc asm_invalid
    mov [U(asm_absolute_cursor)], ax
    clc
    ret

asm_native_align:
    mov al, 0x90
    jmp asm_align_bytes
asm_native_alignb:
    xor ax, ax
asm_align_bytes:
    push ax
    call asm_pp_logic_or
    pop dx
    jc asm_invalid
    test ax, ax
    jz asm_invalid
    mov bx, ax
    dec bx
    test ax, bx
    jnz asm_invalid
    test [U(asm_origin)], bx
    jnz asm_invalid
    mov cx, [U(asm_output_base)]
    sub cx, [U(asm_cursor)]
    and cx, bx
    mov al, dl
    xor ah, ah
    mov bp, U(asm_byte)
    call skip_spaces
    cmp byte [si], 0
    je asm_repeat_data
    test dl, dl
    jz asm_invalid
    call asm_io_comma
    jc asm_invalid
    call skip_spaces
    mov bx, U(pattern_nop)
    call asm_prefix
    jnc .nop
    mov bx, U(pattern_db)
    call asm_prefix
    jc asm_invalid
    push cx
    call asm_native_value
    pop cx
    jc asm_invalid
    jmp asm_repeat_data
.nop:
    mov ax, 0x90
    jmp asm_repeat_data

asm_native_org:
    mov ax, [U(asm_output_base)]
    cmp [U(asm_cursor)], ax
    jne asm_invalid
    push si
    call asm_number
    pop bx
    jc .symbol
    call asm_end_line
    jc asm_invalid
    jmp .resolved
.symbol:
    mov si, bx
    call skip_spaces
    call asm_symbol
    jc asm_invalid
    test byte [di+ASM_SYMBOL_TAG], ASM_SYMBOL_ABSOLUTE
    je asm_invalid
    mov ax, [di+ASM_SYMBOL_VALUE]
.resolved:
    cmp byte [U(asm_pass)], 2
    je .done
    cmp byte [U(asm_origin_seen)], 0
    jne asm_invalid
    mov [U(asm_origin)], ax
    inc byte [U(asm_origin_seen)]
.done:
    clc
    ret

; Evaluate immediate operands with the same precedence as EQU and %if.
asm_native_value:
    mov byte [U(asm_equ_expr)], 2
    mov word [U(asm_operand_kinds)], 0
    call asm_pp_logic_or
    mov byte [U(asm_equ_expr)], 0
    jc .done
    mov cx, [U(asm_operand_kinds)]
    test ch, ch
    jz .done
    xor ax, ax                  ; Defer byte range checks until resolution.
.done:
    ret

; Convert a stored symbol to its address in the guest program.
asm_symbol_address:
    mov ax, [di+ASM_SYMBOL_VALUE]
    test byte [di+ASM_SYMBOL_TAG], ASM_SYMBOL_ABSOLUTE
    jnz .done
    sub ax, [U(asm_output_base)]
    add ax, [U(asm_origin)]
.done:
    ret

asm_native_mov:
    mov bp, 0x88
    jmp asm_native_pair
asm_native_add:
    xor bp, bp
    jmp asm_native_pair
asm_native_or:
    mov bp, 0x08
    jmp asm_native_pair
asm_native_adc:
    mov bp, 0x10
    jmp asm_native_pair
asm_native_sbb:
    mov bp, 0x18
    jmp asm_native_pair
asm_native_and:
    mov bp, 0x20
    jmp asm_native_pair
asm_native_sub:
    mov bp, 0x28
    jmp asm_native_pair
asm_native_xor:
    mov bp, 0x30
    jmp asm_native_pair
asm_native_cmp:
    mov bp, 0x38
    jmp asm_native_pair
asm_native_xchg:
    mov bp, 0x86
asm_native_pair:
    call skip_spaces
    cmp byte [si], '['
    je asm_native_memory_left
    mov ax, [si]
    cmp ax, 'by'
    je .sized_left
    cmp ax, 'wo'
    je .sized_left
    call asm_native_register
    jc asm_invalid
    push ax
    call skip_spaces
    cmp byte [si], ','
    jne .bad_left
    inc si
    call skip_spaces
    cmp byte [si], '['
    je .memory
    call asm_native_register
    jc .literal
    pop dx
    cmp ah, 2
    je .segment
    cmp dh, 2
    je .segment
    cmp ah, dh
    jne asm_invalid
    call asm_end_line
    jc asm_invalid
    cmp bp, 0x86
    jne .modrm_register
    test ah, ah
    jz .exchange_modrm
    test al, al
    jz .exchange_ax
    test dl, dl
    jz .exchange_ax
.exchange_modrm:
    xchg al, dl                 ; NASM puts the left operand in the reg field.
.modrm_register:
    mov cl, al
    shl cl, 3
    or cl, dl
    or cl, 0xc0
    mov ax, bp
    add al, dh
    mov ah, cl
    jmp asm_word
.exchange_ax:
    or al, dl
    add al, 0x90
    jmp asm_byte
.segment:
    cmp bp, 0x88
    jne asm_invalid
    cmp dh, 2
    jne .segment_right
    cmp ah, 1
    jne asm_invalid
    cmp dl, 1                   ; CS changes through a far transfer.
    je asm_invalid
    mov bl, 0x8e
    mov cl, dl
    mov dl, al
    jmp .segment_opcode
.segment_right:
    cmp dh, 1
    jne asm_invalid
    mov bl, 0x8c
    mov cl, al
.segment_opcode:
    call asm_end_line
    jc asm_invalid
    shl cl, 3
    or cl, dl
    or cl, 0xc0
    mov al, bl
    mov ah, cl
    jmp asm_word
.bad_left:
    pop ax
    jmp asm_invalid
.memory:
    call asm_native_memory
    pop cx
    jc asm_invalid
    cmp bp, 0x84                ; TEST and XCHG use the same opcode in either order.
    je asm_native_memory_emit
    cmp bp, 0x86
    je asm_native_memory_emit
    add bp, 2
    jmp asm_native_memory_emit
.literal:
    cmp bp, 0x86
    je .bad_left
    call asm_immediate_qualifier
    call asm_native_value
    pop dx
    jc asm_invalid
    cmp dh, 2
    je asm_invalid
    call asm_end_line
    jc asm_invalid
    test dh, dh
    jnz .word_immediate
    cmp byte [U(asm_immediate_size)], 2
    je asm_invalid
    cmp ax, 255
    jbe .opcode
    cmp ax, -128
    jb asm_invalid
    jmp .opcode
.word_immediate:
%ifdef CF_AS_STORAGE
    cmp bp, 0x40
    jae .check_size
    call asm_compact_immediate
.check_size:
%endif
    cmp byte [U(asm_immediate_size)], 1
    jne .opcode
    cmp bp, 0x40
    jae asm_invalid
    call asm_signed_byte
    jc asm_invalid
    mov cx, bp
    mov bl, 0x82              ; Word destination with a sign-extended byte.
    jmp .group_immediate
.opcode:
    mov cx, bp
    cmp cl, 0x88
    je .mov_immediate
    cmp cl, 0x84
    je .test_immediate
    test dl, dl
    jz .accumulator
    mov bl, 0x80
.group_immediate:
    or cl, dl
    or cl, 0xc0
    push ax
    mov al, bl
    add al, dh
    mov ah, cl
    call asm_word
    pop ax
    jmp .value
.accumulator:
    mov cl, 4
    add cx, bp
    add cl, dh
    jmp .single_opcode
.test_immediate:
    mov cl, 0xa8
    add cl, dh
    test dl, dl
    jz .single_opcode
    xor cl, cl
    mov bl, 0xf6
    jmp .group_immediate
.mov_immediate:
    mov cl, 0xb0
    add cl, dl
    test dh, dh
    jz .single_opcode
    add cl, 8
.single_opcode:
    push ax
    mov al, cl
    call asm_byte
    pop ax
.value:
    jc asm_invalid
    test dh, dh
    jz asm_byte
    cmp byte [U(asm_immediate_size)], 1
    jne asm_word
    jmp asm_byte
.sized_left:
    call asm_native_sized_memory
    jc asm_invalid
    jmp asm_native_sized_left

; BP holds operand width in the high byte and the opcode in the low byte.
asm_native_sized_left:
    push ax
    push dx
    call asm_io_comma
    jc .bad
    call asm_native_register
    jc .literal
    mov cx, ax
    mov bx, bp
    cmp ah, 2
    jne .register_width
    mov ah, 1
.register_width:
    cmp ah, bh
    jne .bad
    and bp, 0xff
    pop dx
    pop ax
    jmp asm_native_memory_emit
.literal:
    call asm_immediate_qualifier
    call asm_native_value
    jc .bad
    call asm_end_line
    jc .bad
    pop dx
    pop cx                     ; address displacement
    mov bx, bp
    cmp bl, 0x86
    je asm_invalid             ; XCHG needs a register or another operand form.
    mov dh, 0x80
    cmp bl, 0x88
    jne .width
    xor bl, bl                 ; MOV uses opcode extension zero.
    mov dh, 0xc6
.width:
    test bh, bh
    jnz .word
    cmp byte [U(asm_immediate_size)], 2
    je asm_invalid
    cmp ax, 255
    jbe .emit
    cmp ax, -128
    jb asm_invalid
    jmp .emit
.word:
    inc dh
%ifdef CF_AS_STORAGE
    cmp dh, 0x81
    jne .check_size
    call asm_compact_immediate
.check_size:
%endif
    cmp byte [U(asm_immediate_size)], 1
    jne .emit
    cmp dh, 0x81
    jne asm_invalid
    call asm_signed_byte
    jc asm_invalid
    mov dh, 0x83
.emit:
    push ax
    mov al, dh
    mov ah, dl
    or ah, bl
    call asm_word
    jc .bad_value
    mov ax, cx
    call asm_memory_displacement
    pop ax
    jc asm_invalid
    test bh, bh
    jz asm_byte
    cmp byte [U(asm_immediate_size)], 1
    jne asm_word
    jmp asm_byte
.bad_value:
    pop ax
    jmp asm_invalid
.bad:
    add sp, 4
    jmp asm_invalid

asm_native_memory_left:
    call asm_native_memory
    jc asm_invalid
    call skip_spaces
    cmp byte [si], ','
    jne asm_invalid
    inc si
    push ax
    call asm_native_register
    mov cx, ax
    pop ax
    jc asm_invalid

; AX holds the displacement, DL the address mode, and CX the register.
asm_native_memory_emit:
    call asm_end_line
    jc asm_invalid
    mov bx, bp
    cmp ch, 2
    je .segment
    cmp dl, 6
    jne .modrm
    test cl, cl
    jnz .modrm
    cmp bl, 0x88
    je .accumulator
    cmp bl, 0x8a
    jne .modrm
.accumulator:
    xor bl, 0x2a                 ; MOV accumulator to or from absolute memory
    add bl, ch
    push ax
    mov al, bl
    call asm_byte
    pop ax
    jc asm_invalid
    jmp asm_word
.modrm:
    add bl, ch
    jmp .reg_field
.segment:
    cmp bl, 0x88
    je .segment_store
    cmp bl, 0x8a
    jne asm_invalid
    cmp cl, 1                   ; CS changes through a far transfer.
    je asm_invalid
    mov bl, 0x8e
    jmp .reg_field
.segment_store:
    mov bl, 0x8c
.reg_field:
    shl cl, 3
    or cl, dl
    mov bh, cl
    push ax
    mov ax, bx
    call asm_word
    pop ax
    jc asm_invalid
asm_memory_displacement:
    cmp dl, 0xc0
    jae .none
    test dl, 0x40
    jnz asm_byte
    test dl, 0x80
    jnz asm_word
    cmp dl, 6
    je asm_word
.none:
    clc
    ret

%define ASM_STACK_PUSH 0x30ff
%define ASM_STACK_POP  0x008f
asm_native_push:
    mov bp, ASM_STACK_PUSH
    jmp asm_native_stack
asm_native_pop:
    mov bp, ASM_STACK_POP
asm_native_stack:
    call asm_native_register
    jc .operand
    call asm_end_line
    jc asm_invalid
    cmp ah, 1
    je .word_register
    cmp ah, 2
    jne asm_invalid
    shl al, 3
    add al, 6
    cmp bp, ASM_STACK_PUSH
    je asm_byte
    cmp al, 0x0e               ; POP CS is unavailable on the 286.
    je asm_invalid
    inc al
    jmp asm_byte
.word_register:
    add al, 0x50
    cmp bp, ASM_STACK_PUSH
    je asm_byte
    add al, 8
    jmp asm_byte
.operand:
    mov bx, U(native_strict)
    call asm_prefix
    call skip_spaces
    mov bx, U(native_word_size)
    call asm_prefix
    jnc .word
    cmp byte [si], '['
    je .memory
    cmp bp, ASM_STACK_PUSH
    jne asm_invalid
    mov bx, U(native_byte_size)
    call asm_prefix
    jc .word_immediate
    mov bp, 0x6a
    jmp .value
.word:
    call skip_spaces
    cmp byte [si], '['
    je .memory
    cmp bp, ASM_STACK_PUSH
    jne asm_invalid
.word_immediate:
    mov bp, 0x68               ; Keep forward symbol references the same size on both passes.
.value:
    call asm_native_value
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    cmp bp, 0x6a
    jne .emit_value
    call asm_signed_byte
    jc asm_invalid
.emit_value:
    push ax
    mov ax, bp
    call asm_byte
    pop ax
    jc asm_invalid
    cmp bp, 0x6a
    je asm_byte
    jmp asm_word
.memory:
    call asm_native_memory
    jc asm_invalid
asm_emit_group_operand:
    call asm_end_line
    jc asm_invalid
    push ax
    mov ax, bp
    or ah, dl
    call asm_word
    pop ax
    jc asm_invalid
    jmp asm_memory_displacement

asm_signed_byte:
    cmp ax, 127
    jg asm_invalid
    cmp ax, -128
    jl asm_invalid
    clc
    ret

%ifdef CF_AS_STORAGE
asm_compact_immediate:
    cmp byte [U(asm_relax_phase)], 0
    je .done
    cmp byte [U(asm_immediate_size)], 0
    jne .done
    cmp word [U(asm_operand_kinds)], 0
    jne .done
    call asm_signed_byte
    jc .done
    inc byte [U(asm_immediate_size)]
.done:
    ret
%endif

asm_immediate_qualifier:
    mov byte [U(asm_immediate_size)], 0
    call skip_spaces
    mov bx, U(native_strict)
    call asm_prefix
    call skip_spaces
    mov bx, U(native_byte_size)
    call asm_prefix
    jc .word
    inc byte [U(asm_immediate_size)]
    ret
.word:
    mov bx, U(native_word_size)
    call asm_prefix
    jc .done
    mov byte [U(asm_immediate_size)], 2
.done:
    ret

asm_native_lea:
    mov bp, 0x8c
    jmp asm_native_register_memory
asm_native_bound:
    mov bp, 0x61
    jmp asm_native_register_memory
asm_native_les:
    mov bp, 0xc3
    jmp asm_native_register_memory
asm_native_lds:
    mov bp, 0xc4
asm_native_register_memory:
    ; The shared emitter adds one for a word register.
    call asm_native_register
    jc asm_invalid
    cmp ah, 1
    jne asm_invalid
    push ax
    call asm_io_comma
    jc .missing_address
    call skip_spaces
    cmp byte [si], '['
    jne .missing_address
    call asm_native_memory
    pop cx
    jc asm_invalid
    jmp asm_native_memory_emit
.missing_address:
    pop ax
    jmp asm_invalid

asm_native_test:
    push si
    xor bp, bp
    call asm_native_sized_memory
    pop bx
    jnc .sized
    mov si, bx
    mov bp, 0x84
    jmp asm_native_pair
.sized:
    push ax
    push dx
    call asm_io_comma
    jc .operands
    call asm_native_value
.operands:
    pop dx
    pop cx
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    test bp, 0x100
    jnz .emit
    test ah, ah
    jnz asm_invalid
.emit:
    push ax
    mov ax, bp
    mov al, 0xf6
    add al, ah
    mov ah, dl
    call asm_word
    jc .restore
    mov ax, cx
    call asm_memory_displacement
.restore:
    pop ax
    jc .done
    test bp, 0x100
    jnz asm_word
    jmp asm_byte
.done:
    ret

%define ASM_EA_LABEL 1
%define ASM_EA_NEGATIVE 2

; Parse a bracketed 286 address. Return the ModR/M mode and r/m in DL.
asm_native_memory:
    inc si
    call skip_spaces
    mov ax, [si]
    mov di, U(asm_segment_names)
    mov cx, 4
    repne scasw
    jne .address
    push si
    add si, 2
    call skip_spaces
    cmp byte [si], ':'
    jne .no_segment
    add sp, 2
    inc si
    mov al, 3
    sub al, cl
    shl al, 3
    add al, 0x26
    mov [U(asm_segment_override)], al
    jmp .address
.no_segment:
    pop si
.address:
    mov word [U(asm_ea_displacement)], 0
    mov word [U(asm_ea_mask)], 0
    call skip_spaces
    cmp byte [si], '-'
    jne .term
    jmp .negative
.term:
    call asm_native_ea_register
    jc .offset
    test byte [U(asm_ea_flags)], ASM_EA_NEGATIVE
    jnz asm_invalid
    mov cl, al
    sub cl, 4
    mov al, 1
    shl al, cl
    test [U(asm_ea_mask)], al
    jnz asm_invalid
    or [U(asm_ea_mask)], al
    jmp .next
.offset:
    ; Let the address parser keep the outer + and - delimiters.
    mov byte [U(asm_equ_expr)], 2
    mov word [U(asm_operand_kinds)], 0
    call asm_pp_product
    mov byte [U(asm_equ_expr)], 0
    jc asm_invalid
    mov cl, [U(asm_operand_kinds)]
    or [U(asm_ea_flags)], cl
    test byte [U(asm_ea_flags)], ASM_EA_NEGATIVE
    jz .accumulate
    neg ax
.accumulate:
    add [U(asm_ea_displacement)], ax
.next:
    call skip_spaces
    mov al, [si]
    cmp al, ']'
    je .mode
    and byte [U(asm_ea_flags)], ~ASM_EA_NEGATIVE
    cmp al, '+'
    je .consume
    cmp al, '-'
    jne asm_invalid
.negative:
    or byte [U(asm_ea_flags)], ASM_EA_NEGATIVE
.consume:
    inc si
    jmp .term
.mode:
    xor bx, bx
    mov bl, [U(asm_ea_mask)]
    mov dl, [U(asm_ea_modes)+bx]
    cmp dl, 0xff
    je asm_invalid
    mov ax, [U(asm_ea_displacement)]
    test bl, bl
    jz .close
    test byte [U(asm_ea_flags)], ASM_EA_LABEL
    jnz .word
    test ax, ax
    jnz .displacement
    cmp dl, 6                    ; The bare BP encoding needs disp8=0.
    jne .close
.displacement:
    mov bx, ax
    cbw
    cmp ax, bx
    mov ax, bx
    jne .word
    or dl, 0x40
    jmp .close
.word:
    or dl, 0x80
.close:
    inc si
    clc
    ret

; AL is the single-register r/m value. Leave SI at the token on failure.
asm_native_ea_register:
    call skip_spaces
    mov ax, [si]
    mov di, U(asm_ea_names)
    mov cx, 4
    repne scasw
    jne asm_invalid
    mov al, [si+2]
    cmp al, ']'
    je .found
    cmp al, '+'
    je .found
    cmp al, '-'
    je .found
    cmp al, ' '
    ja asm_invalid
.found:
    mov al, 7
    sub al, cl
    add si, 2
    clc
    ret

; AL is the register number. AH is zero for byte, one for word, or two for a segment.
asm_native_register:
    call skip_spaces
    mov ax, [si]
    mov di, U(asm_register_names)
    mov cx, 8
    repne scasw
    je .word
    mov di, U(asm_byte_names)
    mov cx, 8
    repne scasw
    jne .segment
    xor ah, ah
    jmp .delimiter
.segment:
    mov di, U(asm_segment_names)
    mov cx, 4
    repne scasw
    jne .no
    add cl, 4
    mov ah, 2
    jmp .delimiter
.word:
    mov ah, 1
.delimiter:
    cmp byte [si+2], ','
    je .found
    cmp byte [si+2], ' '
    ja .no
.found:
    mov al, 7
    sub al, cl
    add si, 2
    clc
    ret
.no:
    stc
    ret

asm_native_interrupt:
    call asm_native_value
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    call asm_end_line
    jc asm_invalid
    mov ah, al
    mov al, 0xcd
    jmp asm_word

asm_native_enter:
    call asm_native_value
    jc asm_invalid
    push ax
    call asm_io_comma
    jc .bad_operand
    call asm_native_value
    jc .bad_operand
    test ah, ah
    jnz .bad_operand
    call asm_end_line
    jc .bad_operand
    mov bp, ax
    mov al, 0xc8
    call asm_byte
    pop ax
    jc asm_invalid
    call asm_word
    jc asm_invalid
    mov ax, bp
    jmp asm_byte
.bad_operand:
    pop ax
    jmp asm_invalid

asm_native_ret:
    mov bp, 0xc2
    jmp asm_native_return
asm_native_retf:
    mov bp, 0xca
asm_native_return:
    call skip_spaces
    cmp byte [si], 0
    je .plain
    call asm_native_value
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    push ax
    mov ax, bp
    call asm_byte
    pop ax
    jc asm_invalid
    jmp asm_word
.plain:
    lea ax, [bp+1]
    jmp asm_byte

asm_native_loop:
    mov dl, 0xe2
    jmp asm_native_count_branch

asm_native_loope:
    mov dl, 0xe1
    jmp asm_native_count_branch

asm_native_loopne:
    mov dl, 0xe0
    jmp asm_native_count_branch

asm_native_jcxz:
    mov dl, 0xe3
asm_native_count_branch:
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    jne asm_disk_branch
%endif
    jmp asm_native_branch

asm_native_jmp:
    call skip_spaces
    mov bx, U(native_short)
    call asm_prefix
    jc .long
    mov dl, 0xeb
    jmp asm_native_branch
.long:
%ifdef CF_AS_STORAGE
    mov byte [U(asm_explicit_near)], 0
%endif
    mov bp, 0x20ff             ; FF /4, near indirect jump.
    jmp asm_native_transfer
asm_native_call:
    mov bp, 0x10ff             ; FF /2, near indirect call.
asm_native_transfer:
    call skip_spaces
    mov bx, U(native_far)
    call asm_prefix
    jc .near
    or bp, 0x0800              ; Far indirect uses FF /5 or /3.
    jmp .sized_memory
.near:
    mov bx, U(native_near)
    call asm_prefix
%ifdef CF_AS_STORAGE
    jc .unqualified
    mov byte [U(asm_explicit_near)], 1
.unqualified:
%endif
    call skip_spaces
    mov bx, U(native_word_size)
    call asm_prefix
    jnc .memory
    cmp byte [si], '['
    je .memory
    call asm_native_register
    jc .direct
    cmp ah, 1
    jne asm_invalid
    mov dl, al
    or dl, 0xc0
    jmp asm_emit_group_operand
.sized_memory:
    call skip_spaces
    mov bx, U(native_word_size)
    call asm_prefix
.memory:
    call skip_spaces
    cmp byte [si], '['
    jne asm_invalid
    call asm_native_memory
    jc asm_invalid
    jmp asm_emit_group_operand
.direct:
    push si
    call asm_native_value
    jc .relative
    call skip_spaces
    cmp byte [si], ':'
    jne .relative
    add sp, 2
    inc si
    push ax
    call asm_native_value
    pop dx
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    push ax
    mov al, 0x9a
    test bp, 0x2000
    jz .emit_far
    mov al, 0xea
.emit_far:
    call asm_byte
    pop ax
    jc asm_invalid
    call asm_word
    jc asm_invalid
    mov ax, dx
    jmp asm_word
.relative:
    pop si
    mov dl, 0xe8
    test bp, 0x2000
    jz asm_native_branch
    inc dl
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_relax_phase)], 0
    je asm_native_branch
    cmp byte [U(asm_explicit_near)], 0
    je asm_disk_branch
%endif
    jmp asm_native_branch

; The main table gives opcodes 70h through 7Fh in order. Four common
; carry and equality aliases use the same encodings as JB through JNZ.
asm_native_condition:
    mov ax, [si]
    inc si
    cmp ah, ' '
    ja .long
    mov ah, ' '
    jmp .lookup
.long:
    inc si
    cmp byte [si], ' '
    ja asm_invalid
.lookup:
    mov di, U(asm_condition_names)
    mov cx, 20
    repne scasw
    jne asm_invalid
    mov dl, 19
    sub dl, cl
    cmp dl, 16
    jb .opcode
    sub dl, 14
.opcode:
    add dl, 0x70
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    jne asm_disk_branch
%endif
asm_native_branch:
    push dx
    call asm_native_value
    pop dx
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    cmp byte [U(asm_pass)], 2
    je .relative
    xor ax, ax
    jmp asm_branch.emit
.relative:
    sub ax, [U(asm_line_address)]
    sub ax, 2
    jmp asm_branch.emit

; BP holds the second opcode byte and the ModR/M extension. Bit seven
; marks instructions that require a memory operand.
%macro asm_system_group 2
asm_native_%1:
    mov bp, %2
    jmp asm_system_group_operand
%endmacro
asm_system_group sldt, 0x0000
asm_system_group str,  0x0800
asm_system_group lldt, 0x1000
asm_system_group ltr,  0x1800
asm_system_group verr, 0x2000
asm_system_group verw, 0x2800
asm_system_group sgdt, 0x0081
asm_system_group sidt, 0x0881
asm_system_group lgdt, 0x1081
asm_system_group lidt, 0x1881
asm_system_group smsw, 0x2001
asm_system_group lmsw, 0x3001

asm_system_group_operand:
    call asm_system_operand
    jc asm_invalid
    jmp asm_system_emit

asm_native_lar:
    mov bp, 2
    jmp asm_system_selector
asm_native_lsl:
    mov bp, 3
asm_system_selector:
    call asm_native_register
    jc asm_invalid
    cmp ah, 1
    jne asm_invalid
    push ax
    call asm_io_comma
    jc .missing_source
    call asm_system_operand
    pop cx
    jc asm_invalid
    and cx, 7
    shl cx, 11
    or bp, cx
    jmp asm_system_emit
.missing_source:
    pop ax
    jmp asm_invalid

asm_system_operand:
    test bp, 0x80
    jnz .address
    call asm_native_register
    jc .memory
    cmp ah, 1
    jne asm_invalid
    mov dl, al
    or dl, 0xc0
    xor ax, ax
    ret
.memory:
    mov bx, U(native_word_size)
    call asm_prefix
.address:
    call skip_spaces
    cmp byte [si], '['
    jne asm_invalid
    jmp asm_native_memory

asm_system_emit:
    call asm_end_line
    jc asm_invalid
    push ax
    mov al, 0x0f
    call asm_byte
    jc .restore
    mov ax, bp
    and al, 3
    or ah, dl
    call asm_word
.restore:
    pop ax
    jc asm_invalid
    jmp asm_memory_displacement

asm_native_in:
    call asm_io_width
    jc asm_invalid
    push ax
    call asm_io_comma
    jc .missing
    call asm_native_port
.missing:
    pop cx
    jc asm_invalid
    mov al, 0xe4
    jmp asm_emit_io

asm_native_out:
    call asm_native_port
    jc asm_invalid
    push dx
    call asm_io_comma
    jc .missing
    call asm_io_width
.missing:
    pop dx
    jc asm_invalid
    mov cl, al
    mov al, 0xe6

asm_emit_io:
    add al, cl
    test dh, dh
    jz .immediate
    add al, 8
    jmp asm_native_single
.immediate:
    mov ah, dl
    call asm_end_line
    jc asm_invalid
    jmp asm_word

; DL is an immediate port, or DH is one for the DX form.
asm_native_port:
    push si
    call asm_native_register
    pop bx
    jc .numeric
    cmp ax, 0x0102              ; DX
    jne asm_invalid
    mov dx, 0x100
    clc
    ret
.numeric:
    mov si, bx
    call asm_native_value
    jc .done
    test ah, ah
    jnz asm_invalid
    mov dx, ax
.done:
    ret

asm_io_comma:
    call skip_spaces
    cmp byte [si], ','
    jne asm_invalid
    inc si
    clc
    ret

%macro asm_shift_handler 2
asm_native_%1:
    mov bp, %2
    jmp asm_native_shift
%endmacro
asm_shift_handler rol, 0xc0
asm_shift_handler ror, 0xc8
asm_shift_handler rcl, 0xd0
asm_shift_handler rcr, 0xd8
asm_shift_handler shl, 0xe0
asm_shift_handler shr, 0xe8
asm_shift_handler sar, 0xf8
asm_native_shift:
    and bp, 0x38
    call asm_native_register
    jc .memory
    cmp ah, 1
    ja asm_invalid
    mov dl, al
    or dl, 0xc0
    xor al, al
    add bp, ax
    jmp .count
.memory:
    call asm_native_sized_memory
    jc asm_invalid
.count:
    push ax
    push dx
    call asm_io_comma
    jc .bad
    call asm_native_register
    jc .immediate
    cmp ax, 1                   ; CL
    jne .bad
    mov cl, 0xd2
    jmp .emit
.immediate:
    call asm_absolute_expr
    jc .bad
    test ah, ah
    jnz .bad
    mov cl, 0xd0
    cmp al, 1
    je .emit
    mov cl, 0xc0
.emit:
    call asm_end_line
    jc .bad
    pop dx
    pop bx
    push ax
    mov ax, bp
    or al, dl
    xchg al, ah
    add al, cl
    call asm_word
    jc .restore
    mov ax, bx
    call asm_memory_displacement
.restore:
    pop ax
    jc asm_invalid
    cmp cl, 0xc0
    jne .done
    jmp asm_byte
.done:
    clc
    ret
.bad:
    add sp, 4
    jmp asm_invalid

%define ASM_UNARY_COUNTER 0x200
%macro asm_unary_handler 2
asm_native_%1:
    mov bp, %2
    jmp asm_native_unary
%endmacro
asm_unary_handler not,  0x10
asm_unary_handler neg,  0x18
asm_unary_handler mul,  0x20
asm_unary_handler div,  0x30
asm_unary_handler idiv, 0x38
asm_unary_handler inc, ASM_UNARY_COUNTER
asm_unary_handler dec, ASM_UNARY_COUNTER+8

; IMUL on the 286 permits a word destination with a signed immediate.
; With two operands, the destination is also the source.
asm_native_imul:
    push si
    call asm_native_register
    jc .unary
    cmp ah, 1
    jne .unary
    call asm_io_comma
    jc .unary
    add sp, 2
    xor ah, ah
    push ax                    ; Destination register number.
    call skip_spaces
    cmp byte [si], '['
    je .memory
    push si
    mov bx, U(native_word_size)
    call asm_prefix
    jc .restore_source
    call skip_spaces
    cmp byte [si], '['
    je .sized_memory
.restore_source:
    pop si
    call asm_native_register
    jc .shorthand
    cmp ah, 1
    jne .bad_destination
    mov dl, al
    or dl, 0xc0
    xor ax, ax
    jmp .source
.sized_memory:
    add sp, 2
.memory:
    call asm_native_memory
    jc .bad_destination
.source:
    call asm_io_comma
    jc .bad_destination
    jmp .immediate
.shorthand:
    pop ax
    push ax
    mov dl, al
    or dl, 0xc0
    xor ax, ax
.immediate:
    push ax                    ; Effective address displacement, if any.
    push dx                    ; Address mode or source register.
    call skip_spaces
    mov bx, U(native_strict)
    call asm_prefix
    call skip_spaces
    mov bx, U(native_byte_size)
    call asm_prefix
    jc .word
    mov bp, 0x6b
    jmp .literal
.word:
    mov bx, U(native_word_size)
    call asm_prefix
    mov bp, 0x69
.literal:
    call asm_native_value
    jc .bad_immediate
    cmp bp, 0x6b
    jne .emit
    call asm_signed_byte
    jc .bad_immediate
.emit:
    pop dx
    pop bx
    pop cx
    push ax
    mov ax, bx
    call asm_native_memory_emit
    pop ax
    jc asm_invalid
    cmp bp, 0x6b
    je asm_byte
    jmp asm_word
.bad_immediate:
    add sp, 4
.bad_destination:
    pop ax
    jmp asm_invalid
.unary:
    pop si
    mov bp, 0x28

; BP holds the opcode extension and bit eight selects a word operand.
asm_native_unary:
    call asm_native_register
    jc .memory
    cmp ah, 1
    ja asm_invalid
    jne .register
    test bp, ASM_UNARY_COUNTER
    jnz .word_counter
.register:
    mov dl, al
    or dl, 0xc0
    xor al, al
    add bp, ax
    jmp .emit
.memory:
    call asm_native_sized_memory
    jc asm_invalid
.emit:
    call asm_end_line
    jc asm_invalid
    push ax
    mov ax, bp
    xchg al, ah
    test al, ASM_UNARY_COUNTER >> 8
    jz .arithmetic
    and al, 1
    add al, 0xfe
    jmp .modrm
.arithmetic:
    add al, 0xf6
.modrm:
    or ah, dl
    call asm_word
    pop ax
    jc asm_invalid
    jmp asm_memory_displacement
.word_counter:
    call asm_end_line
    jc asm_invalid
    mov cx, bp
    add al, cl
    add al, 0x40
    jmp asm_byte

; Parse byte or word followed by a bracketed address. Bit eight of BP
; marks a word, leaving the low byte available for its opcode extension.
asm_native_sized_memory:
    call skip_spaces
    mov bx, U(native_byte_size)
    call asm_prefix
    jnc .address
    mov bx, U(native_word_size)
    call asm_prefix
    jc asm_invalid
    add bp, 0x100
.address:
    call skip_spaces
    cmp byte [si], '['
    jne asm_invalid
    jmp asm_native_memory

asm_io_width:
    call asm_native_register
    jc asm_invalid
    test al, al
    jnz asm_invalid
    cmp ah, 1
    ja asm_invalid
    mov al, ah
    clc
    ret

; REP prefixes apply to string operations. F2 repeats comparisons only.
asm_native_fixed:
    xor dx, dx
    call .segment
    mov bx, U(asm_repeat_opcodes)
    call asm_fixed_opcode
    jc .string
    mov dl, al
    call skip_spaces
    test dh, dh
    jnz .string
    call .segment
.string:
    mov bx, U(asm_string_opcodes)
    call asm_fixed_opcode
    jc .no_string
    mov [U(asm_segment_override)], dh
    test dl, dl
    jz asm_native_single
    cmp dl, 0xf2
    jne .repeat
    mov ah, al
    and ah, 0xf6                ; Ignore operand width and CMPS/SCAS selection.
    cmp ah, 0xa6
    jne asm_invalid
.repeat:
    call asm_end_line
    jc asm_invalid
    mov ah, al
    mov al, dl
    jmp asm_word
.no_string:
    test dx, dx
    jnz asm_invalid
    mov bx, U(asm_fixed_opcodes)
    call asm_fixed_opcode
    jnc asm_native_single
    mov bx, U(asm_decimal_opcodes)
    call asm_fixed_opcode
    jnc asm_native_decimal
    xor ax, ax
    ret
.segment:
    mov bx, U(asm_string_segments)
    call asm_fixed_opcode
    jc .no_segment
    mov dh, al
    call skip_spaces
.no_segment:
    ret

asm_native_decimal:
    push ax
    call skip_spaces
    mov ax, 10
    cmp byte [si], 0
    je .emit
    call asm_native_value
    jc .invalid
    test ah, ah
    jnz .invalid
    call asm_end_line
    jc .invalid
.emit:
    pop dx
    mov ah, al
    mov al, dl
    jmp asm_word
.invalid:
    pop ax
    jmp asm_invalid

; Each mnemonic is followed by its opcode. Leave SI intact on a miss.
asm_fixed_opcode:
.next:
    cmp byte [bx], 0
    je asm_invalid
    mov cx, si
    push bx
    call asm_prefix
    jc .miss
    cmp byte [si], ' '
    jbe .match
    mov si, cx
.miss:
    pop bx
.skip:
    inc bx
    cmp byte [bx], 0
    jne .skip
    add bx, 2
    jmp .next
.match:
    add sp, 2
    mov al, [bx+1]
    clc
    ret

asm_native_single:
    call asm_end_line
    jc asm_invalid
    jmp asm_byte

asm_native_bits:
    mov bp, 16
    jmp asm_native_mode
asm_native_cpu:
    mov bp, 286
asm_native_mode:
    call asm_number
    jc asm_invalid
    cmp ax, bp
    jne asm_invalid
    jmp asm_end_line

%include "as-incbin.inc"
%include "as-raw.inc"
%include "as-source.inc"
%include "as-macro.inc"

asm_native_patterns dw U(native_mov), U(asm_native_mov), U(native_add), U(asm_native_add)
                    dw U(native_or), U(asm_native_or), U(native_and), U(asm_native_and)
                    dw U(native_adc), U(asm_native_adc), U(native_sbb), U(asm_native_sbb)
                    dw U(native_sub), U(asm_native_sub), U(native_xor), U(asm_native_xor)
                    dw U(native_cmp), U(asm_native_cmp), U(native_int), U(asm_native_interrupt)
                    dw U(native_loop), U(asm_native_loop), U(native_org), U(asm_native_org)
                    dw U(native_loope), U(asm_native_loope), U(native_loopz), U(asm_native_loope)
                    dw U(native_loopne), U(asm_native_loopne), U(native_loopnz), U(asm_native_loopne)
                    dw U(pattern_jmp), U(asm_native_jmp), U(pattern_call), U(asm_native_call)
                    dw U(native_jcxz), U(asm_native_jcxz)
                    dw U(native_times), U(asm_native_times)
                    dw U(native_absolute), U(asm_native_absolute)
                    dw U(native_resb), U(asm_native_resb), U(native_resw), U(asm_native_resw)
                    dw U(native_resd), U(asm_native_resd)
                    dw U(native_resq), U(asm_native_resq)
                    dw U(native_dd), U(asm_native_dd), U(native_dq), U(asm_native_dq)
                    dw U(native_align), U(asm_native_align), U(native_alignb), U(asm_native_alignb)
                    dw U(native_sldt), U(asm_native_sldt), U(native_str), U(asm_native_str)
                    dw U(native_lldt), U(asm_native_lldt), U(native_ltr), U(asm_native_ltr)
                    dw U(native_verr), U(asm_native_verr), U(native_verw), U(asm_native_verw)
                    dw U(native_sgdt), U(asm_native_sgdt), U(native_sidt), U(asm_native_sidt)
                    dw U(native_lgdt), U(asm_native_lgdt), U(native_smsw), U(asm_native_smsw)
                    dw U(native_lidt), U(asm_native_lidt), U(native_lmsw), U(asm_native_lmsw)
                    dw U(native_lar), U(asm_native_lar), U(native_lsl), U(asm_native_lsl)
                    dw U(native_in), U(asm_native_in)
                    dw U(pattern_out), U(asm_native_out), U(native_incbin), U(asm_native_incbin)
                    dw U(native_shl), U(asm_native_shl), U(native_shr), U(asm_native_shr)
                    dw U(native_rol), U(asm_native_rol), U(native_ror), U(asm_native_ror)
                    dw U(native_rcl), U(asm_native_rcl), U(native_rcr), U(asm_native_rcr)
                    dw U(native_sar), U(asm_native_sar)
                    dw U(native_bits), U(asm_native_bits)
                    dw U(native_cpu), U(asm_native_cpu), U(native_include), U(asm_source_include)
                    dw U(native_not), U(asm_native_not), U(native_neg), U(asm_native_neg)
                    dw U(native_mul), U(asm_native_mul), U(native_imul), U(asm_native_imul)
                    dw U(native_div), U(asm_native_div), U(native_idiv), U(asm_native_idiv)
                    dw U(pattern_inc), U(asm_native_inc), U(pattern_dec), U(asm_native_dec)
                    dw U(native_lea), U(asm_native_lea), U(native_test), U(asm_native_test)
                    dw U(native_lds), U(asm_native_lds), U(native_les), U(asm_native_les)
                    dw U(native_bound), U(asm_native_bound), U(native_enter), U(asm_native_enter)
                    dw U(native_ret), U(asm_native_ret), U(native_retf), U(asm_native_retf)
                    dw U(pattern_push), U(asm_native_push), U(pattern_pop), U(asm_native_pop)
                    dw U(native_xchg), U(asm_native_xchg), 0
asm_storage_directives dw U(pattern_db), U(pattern_dw), U(native_dd), U(native_dq)
                       dw U(native_resb), U(native_resw), U(native_resd), U(native_resq)
                       dw U(native_times), 0
asm_absolute_patterns dw U(native_absolute), U(asm_native_absolute), U(native_include), U(asm_source_include)
                      dw U(native_resb), U(asm_native_resb), U(native_resw), U(asm_native_resw)
                      dw U(native_resd), U(asm_native_resd), U(native_resq), U(asm_native_resq), 0
native_mov db "mov ",0
native_add db "add ",0
native_or db "or ",0
native_and db "and ",0
native_adc db "adc ",0
native_sbb db "sbb ",0
native_sub db "sub ",0
native_xor db "xor ",0
native_cmp db "cmp ",0
native_int db "int ",0
native_loop db "loop ",0
native_loope db "loope ",0
native_loopz db "loopz ",0
native_loopne db "loopne ",0
native_loopnz db "loopnz ",0
native_org db "org ",0
native_times db "times ",0
native_absolute db "absolute ",0
native_resb db "resb ",0
native_resw db "resw ",0
native_resd db "resd ",0
native_resq db "resq ",0
native_dd db "dd ",0
native_dq db "dq ",0
native_align db "align ",0
native_alignb db "alignb ",0
native_sldt db "sldt ",0
native_str db "str ",0
native_lldt db "lldt ",0
native_ltr db "ltr ",0
native_verr db "verr ",0
native_verw db "verw ",0
native_sgdt db "sgdt ",0
native_sidt db "sidt ",0
native_lgdt db "lgdt ",0
native_lidt db "lidt ",0
native_smsw db "smsw ",0
native_lmsw db "lmsw ",0
native_lar db "lar ",0
native_lsl db "lsl ",0
native_in db "in ",0
native_incbin db "incbin ",0
native_shl db "shl ",0
native_shr db "shr ",0
native_rol db "rol ",0
native_ror db "ror ",0
native_rcl db "rcl ",0
native_rcr db "rcr ",0
native_sar db "sar ",0
native_bits db "bits ",0
native_cpu db "cpu ",0
native_include db "%include",0
native_jcxz db "jcxz ",0
native_short db "short ",0
native_near db "near ",0
native_far db "far ",0
native_not db "not ",0
native_neg db "neg ",0
native_mul db "mul ",0
native_imul db "imul ",0
native_div db "div ",0
native_idiv db "idiv ",0
native_byte_size db "byte ",0
native_word_size db "word ",0
native_lea db "lea ",0
native_lds db "lds ",0
native_les db "les ",0
native_bound db "bound ",0
native_enter db "enter ",0
native_ret db "ret ",0
native_retf db "retf ",0
native_test db "test ",0
native_xchg db "xchg ",0
native_strict db "strict ",0
asm_immediate_size db 0
asm_absolute_mode db 0
asm_absolute_cursor dw 0
asm_wide_literal times 4 dw 0
asm_wide_end dw 0
asm_wide_negative db 0
asm_repeat_opcodes:
    db "rep",0,0xf3, "repe",0,0xf3, "repz",0,0xf3
    db "repne",0,0xf2, "repnz",0,0xf2, 0
asm_string_segments:
    db "es",0,0x26, "cs",0,0x2e, "ss",0,0x36, "ds",0,0x3e, 0
asm_decimal_opcodes:
    db "aam",0,0xd4, "aad",0,0xd5, 0
asm_string_opcodes:
    db "movsb",0,0xa4, "movsw",0,0xa5, "cmpsb",0,0xa6, "cmpsw",0,0xa7
    db "stosb",0,0xaa, "stosw",0,0xab, "lodsb",0,0xac, "lodsw",0,0xad
    db "scasb",0,0xae, "scasw",0,0xaf, "insb",0,0x6c, "insw",0,0x6d
    db "outsb",0,0x6e, "outsw",0,0x6f, 0
asm_fixed_opcodes:
    db "cbw",0,0x98, "cwd",0,0x99, "wait",0,0x9b
    db "pushf",0,0x9c, "popf",0,0x9d, "sahf",0,0x9e, "lahf",0,0x9f
    db "pusha",0,0x60, "popa",0,0x61, "iret",0,0xcf
    db "clc",0,0xf8, "stc",0,0xf9, "cmc",0,0xf5
    db "cld",0,0xfc, "std",0,0xfd, "hlt",0,0xf4
    db "daa",0,0x27, "das",0,0x2f, "aaa",0,0x37, "aas",0,0x3f
    db "xlat",0,0xd7, "xlatb",0,0xd7, "int3",0,0xcc, "into",0,0xce
    db "leave",0,0xc9, "retf",0,0xcb, 0
asm_condition_names dw 'o ','no','b ','ae','z ','nz','be','a ','s ','ns','p ','np','l ','ge','le','g '
                    dw 'c ','nc','e ','ne'
asm_byte_names dw 'al','cl','dl','bl','ah','ch','dh','bh'
asm_ea_names dw 'si','di','bp','bx'
; Index by a mask of SI, DI, BP and BX. FF marks an invalid pairing.
asm_ea_modes db 6,4,5,0xff,6,2,3,0xff,7,0,1,0xff,0xff,0xff,0xff,0xff
asm_ea_displacement dw 0
asm_ea_mask db 0
asm_ea_flags db 0
asm_segment_names dw 'es','cs','ss','ds'
asm_origin dw 0
asm_line_address dw 0
asm_origin_seen db 0
asm_raw db 0
asm_scope times ASM_SYMBOL_NAME_BYTES db 0
asm_qualified times ASM_SYMBOL_NAME_BYTES db 0
