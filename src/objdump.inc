; Disassemble the instructions emitted by cc. Unknown instructions are bytes.
%define DIS_MATCH_ANY 0xff
%define DIS_BYTE 1
%define DIS_WORD 2
%define DIS_SHORT_JUMP 3
%define DIS_NEAR_JUMP 4
%define DIS_FRAME 5
%define DIS_SIGNED_BYTE 6

cmd_objdump:
    cmp word [si], '-d'
    jne .usage
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
    call select_binary
    jc file_error
    mov [U(dis_bytes)], si
    mov word [U(dis_pc)], W(worker_text)
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(binary_entry)], EXEC_HEAP_ORIGIN
    jne .next
    mov word [U(dis_pc)], EXEC_HEAP_ORIGIN
    cmp word [U(binary_buffer_end)], 0
    je .next
    mov [U(dis_stream_next)], si
    mov word [U(dis_window_end)], U(dis_window)
%endif
.next:
    cmp word [U(binary_text)], 0
    je ok
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(binary_buffer_end)], 0
    je .decode
    call dis_stream_fill
    jc file_error
.decode:
%endif
    mov si, [U(dis_bytes)]
    mov al, [si]
    mov di, U(dis_opcodes)
.search:
    cmp byte [di+2], 0
    je .unknown
    cmp al, [di]
    jne .advance
    mov ah, [di+1]
    cmp ah, DIS_MATCH_ANY
    je .found
    cmp word [U(binary_text)], 2
    jb .unknown
    cmp ah, [si+1]
    je .found
.advance:
    add di, 6
    jmp .search
.found:
    xor ah, ah
    mov al, [di+2]
    cmp ax, [U(binary_text)]
    jbe .entry
.unknown:
    mov di, U(dis_unknown)
.entry:
    mov ax, [U(dis_pc)]
    call print_hex_word
    call print_space
    mov si, [di+4]
    call print
    xor ah, ah
    mov al, [di+2]
    add [U(dis_pc)], ax
    sub [U(binary_text)], ax
    mov si, [U(dis_bytes)]
    add si, ax
    mov [U(dis_bytes)], si
    mov al, [di+3]
    test al, al
    jz .end_line
    cmp al, DIS_WORD
    je .word
    cmp al, DIS_NEAR_JUMP
    je .long_jump
%ifdef CF_COMMAND_OVERLAYS
    cmp al, DIS_FRAME
    je .frame
%endif
    mov al, [si-1]
    cmp byte [di+3], DIS_SHORT_JUMP
    je .short_jump
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di+3], DIS_SIGNED_BYTE
    je .signed_byte
%endif
    xor ah, ah
    jmp .value
%ifdef CF_COMMAND_OVERLAYS
.signed_byte:
    cbw
    jmp .value
.frame:
    mov ax, [si-3]
    call print_hex_word
    say dis_comma
    mov si, [U(dis_bytes)]
    xor ax, ax
    mov al, [si-1]
    jmp .value
%endif
.word:
    mov ax, [si-2]
    jmp .value
.short_jump:
    cbw
    jmp .destination
.long_jump:
    mov ax, [si-2]
.destination:
    add ax, [U(dis_pc)]
.value:
    call print_hex_word
.end_line:
    say newline
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(binary_buffer_end)], 0
    je .next
    mov si, [U(dis_bytes)]
    mov cx, [U(dis_window_end)]
    sub cx, si
    mov di, U(dis_window)
    rep movsb
    mov [U(dis_window_end)], di
%endif
    jmp .next
.usage:
    say dis_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
; Keep up to one decoder window across sector boundaries. The text limit
; excludes the static data bytes even when both share the final sector.
dis_stream_fill:
    mov dx, [U(binary_text)]
    cmp dx, 4
    jbe .length
    mov dx, 4
.length:
    add dx, U(dis_window)
    mov di, [U(dis_window_end)]
    mov si, [U(dis_stream_next)]
.byte:
    cmp di, dx
    jae .ready
    cmp si, [U(binary_buffer_end)]
    jb .copy
    push dx
    push di
    call [U(stream_read)]
    pop di
    pop dx
    jc .done
    jcxz .short
    add cx, si
    mov [U(binary_buffer_end)], cx
.copy:
    movsb
    jmp .byte
.ready:
    mov [U(dis_stream_next)], si
    mov [U(dis_window_end)], di
    mov word [U(dis_bytes)], U(dis_window)
.done:
    ret
.short:
    stc
    ret

dis_stream_next dw 0
dis_window_end dw 0
dis_window times 4 db 0
%endif

%macro DIS_OP 5
    db %1,%2,%3,%4
    dw U(%5)
%endmacro

dis_opcodes:
    DIS_OP 0x55, DIS_MATCH_ANY, 1, 0, dis_push_bp
    DIS_OP 0x50, DIS_MATCH_ANY, 1, 0, dis_push_ax
    DIS_OP 0x56, DIS_MATCH_ANY, 1, 0, dis_push_si
    DIS_OP 0x58, DIS_MATCH_ANY, 1, 0, dis_pop_ax
    DIS_OP 0x5e, DIS_MATCH_ANY, 1, 0, dis_pop_si
%ifdef CF_COMMAND_OVERLAYS
    DIS_OP 0xc8, DIS_MATCH_ANY, 4, DIS_FRAME, dis_enter
    DIS_OP 0xff, 0x76, 3, DIS_BYTE, dis_push_local
%endif
    DIS_OP 0xc9, DIS_MATCH_ANY, 1, 0, dis_leave
    DIS_OP 0xc3, DIS_MATCH_ANY, 1, 0, dis_ret
    DIS_OP 0x99, DIS_MATCH_ANY, 1, 0, dis_cwd
    DIS_OP 0x89, 0xe5, 2, 0, dis_move_frame
    DIS_OP 0x89, 0xc3, 2, 0, dis_move_bx
    DIS_OP 0x89, 0xc6, 2, 0, dis_move_si
    DIS_OP 0x89, 0xc2, 2, 0, dis_move_dx
    DIS_OP 0x89, 0xc1, 2, 0, dis_move_cx
    DIS_OP 0x89, 0x46, 3, DIS_BYTE, dis_store_local
    DIS_OP 0x8b, 0x46, 3, DIS_BYTE, dis_load_local
    DIS_OP 0x8b, 0x36, 4, DIS_WORD, dis_load_si
    DIS_OP 0x8b, 0xb7, 4, DIS_WORD, dis_index_si
    DIS_OP 0x8a, 0x04, 2, 0, dis_load_al
    DIS_OP 0x80, 0x3c, 3, DIS_BYTE, dis_cmp_byte
    DIS_OP 0x83, 0xec, 3, DIS_BYTE, dis_stack
    DIS_OP 0x81, 0xec, 4, DIS_WORD, dis_stack
    DIS_OP 0x83, 0xf8, 3, DIS_BYTE, dis_cmp_imm
    DIS_OP 0x31, 0xc0, 2, 0, dis_zero
    DIS_OP 0x85, 0xc9, 2, 0, dis_test_cx
    DIS_OP 0xd1, 0xe0, 2, 0, dis_shift_ax
    DIS_OP 0x93, DIS_MATCH_ANY, 1, 0, dis_exchange
    DIS_OP 0x46, DIS_MATCH_ANY, 1, 0, dis_inc_si
    DIS_OP 0xb8, DIS_MATCH_ANY, 3, DIS_WORD, dis_move_ax
    DIS_OP 0xbe, DIS_MATCH_ANY, 3, DIS_WORD, dis_move_text
    DIS_OP 0x01, 0xd8, 2, 0, dis_add
    DIS_OP 0x29, 0xd8, 2, 0, dis_sub
    DIS_OP 0x39, 0xd8, 2, 0, dis_cmp
%ifdef CF_COMMAND_OVERLAYS
    DIS_OP 0x03, 0x46, 3, DIS_BYTE, dis_add_local
    DIS_OP 0x2b, 0x46, 3, DIS_BYTE, dis_sub_local
    DIS_OP 0x3b, 0x46, 3, DIS_BYTE, dis_cmp_local
    DIS_OP 0x0b, 0x46, 3, DIS_BYTE, dis_or_local
    DIS_OP 0x23, 0x46, 3, DIS_BYTE, dis_and_local
    DIS_OP 0x33, 0x46, 3, DIS_BYTE, dis_xor_local
    DIS_OP 0x03, 0x06, 4, DIS_WORD, dis_add_global
    DIS_OP 0x2b, 0x06, 4, DIS_WORD, dis_sub_global
    DIS_OP 0x3b, 0x06, 4, DIS_WORD, dis_cmp_global
    DIS_OP 0x0b, 0x06, 4, DIS_WORD, dis_or_global
    DIS_OP 0x23, 0x06, 4, DIS_WORD, dis_and_global
    DIS_OP 0x33, 0x06, 4, DIS_WORD, dis_xor_global
%endif
    DIS_OP 0x05, DIS_MATCH_ANY, 3, DIS_WORD, dis_add_imm
    DIS_OP 0x2d, DIS_MATCH_ANY, 3, DIS_WORD, dis_sub_imm
    DIS_OP 0x3d, DIS_MATCH_ANY, 3, DIS_WORD, dis_cmp_imm
    DIS_OP 0xf7, 0xeb, 2, 0, dis_mul
%ifdef CF_COMMAND_OVERLAYS
    DIS_OP 0x69, 0xc0, 4, DIS_WORD, dis_mul_ax
    DIS_OP 0x6b, 0xc0, 3, DIS_SIGNED_BYTE, dis_mul_ax
%endif
    DIS_OP 0xf7, 0xfb, 2, 0, dis_div
    DIS_OP 0xe8, DIS_MATCH_ANY, 3, DIS_NEAR_JUMP, dis_call
    DIS_OP 0xe9, DIS_MATCH_ANY, 3, DIS_NEAR_JUMP, dis_jmp
    DIS_OP 0xeb, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jmp
    DIS_OP 0xe2, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_loop
    DIS_OP 0xe3, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jcxz
    DIS_OP 0x73, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jae
    DIS_OP 0x74, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_je
    DIS_OP 0x75, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jne
    DIS_OP 0x78, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_js
    DIS_OP 0x7c, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jl
    DIS_OP 0x7d, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jge
    DIS_OP 0x7e, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jle
    DIS_OP 0x7f, DIS_MATCH_ANY, 2, DIS_SHORT_JUMP, dis_jg
    db 0,0,0,0
    dw 0
dis_unknown:
    DIS_OP 0, DIS_MATCH_ANY, 1, DIS_BYTE, dis_data

dis_push_bp db "push bp",0
dis_push_ax db "push ax",0
dis_push_si db "push si",0
dis_pop_ax db "pop ax",0
dis_pop_si db "pop si",0
dis_leave db "leave",0
dis_ret db "ret",0
dis_cwd db "cwd",0
%ifdef CF_COMMAND_OVERLAYS
dis_enter db "enter 0x",0
dis_comma db ", 0x",0
dis_push_local db "push word [bp+disp8]  disp8=0x",0
dis_add_local db "add ax, [bp+disp8]  disp8=0x",0
dis_sub_local db "sub ax, [bp+disp8]  disp8=0x",0
dis_cmp_local db "cmp ax, [bp+disp8]  disp8=0x",0
dis_or_local db "or ax, [bp+disp8]  disp8=0x",0
dis_and_local db "and ax, [bp+disp8]  disp8=0x",0
dis_xor_local db "xor ax, [bp+disp8]  disp8=0x",0
dis_add_global db "add ax, [addr]  addr=0x",0
dis_sub_global db "sub ax, [addr]  addr=0x",0
dis_cmp_global db "cmp ax, [addr]  addr=0x",0
dis_or_global db "or ax, [addr]  addr=0x",0
dis_and_global db "and ax, [addr]  addr=0x",0
dis_xor_global db "xor ax, [addr]  addr=0x",0
%endif
dis_move_frame db "mov bp, sp",0
dis_move_ax db "mov ax, 0x",0
dis_move_bx db "mov bx, ax",0
dis_move_si db "mov si, ax",0
dis_move_dx db "mov dx, ax",0
dis_move_cx db "mov cx, ax",0
dis_store_local db "mov [bp+disp8], ax  disp8=0x",0
dis_load_local db "mov ax, [bp+disp8]  disp8=0x",0
dis_load_si db "mov si, [addr]  addr=0x",0
dis_index_si db "mov si, [bx+disp16]  disp16=0x",0
dis_load_al db "mov al, [si]",0
dis_cmp_byte db "cmp byte [si], 0x",0
dis_move_text db "mov si, 0x",0
dis_stack db "sub sp, 0x",0
dis_zero db "xor ax, ax",0
dis_test_cx db "test cx, cx",0
dis_shift_ax db "shl ax, 1",0
dis_exchange db "xchg ax, bx",0
dis_inc_si db "inc si",0
dis_add db "add ax, bx",0
dis_sub db "sub ax, bx",0
dis_cmp db "cmp ax, bx",0
dis_add_imm db "add ax, 0x",0
dis_sub_imm db "sub ax, 0x",0
dis_cmp_imm db "cmp ax, 0x",0
dis_mul db "imul bx",0
%ifdef CF_COMMAND_OVERLAYS
dis_mul_ax db "imul ax, ax, 0x",0
%endif
dis_div db "idiv bx",0
dis_call db "call 0x",0
dis_jmp db "jmp 0x",0
dis_loop db "loop 0x",0
dis_jcxz db "jcxz 0x",0
dis_jae db "jae 0x",0
dis_je db "je 0x",0
dis_jne db "jne 0x",0
dis_js db "js 0x",0
dis_jl db "jl 0x",0
dis_jge db "jge 0x",0
dis_jle db "jle 0x",0
dis_jg db "jg 0x",0
dis_data db ".byte 0x",0
dis_usage db "usage: objdump -d FILE",13,10,0
dis_bytes dw 0
dis_pc dw 0
