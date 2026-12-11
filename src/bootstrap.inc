; Standalone two-pass assembler for the lowered kernel source records.
; Unlike clock-module linking, the assembler begins with an empty output
; arena and never consults the running COM. Symbol offsets come from pass 1.
%define BOOT_SRC_LBA 1024
%ifdef CF_ROOT
    %assign BOOT_IMAGE_LIMIT CF_BOOT_MAX*512
%else
    %define BOOT_IMAGE_LIMIT 0xfa00
%endif
%define BOOT_SYMBOLS 4096
%define BOOT_PASS 0xff00
%define BOOT_LABEL_NEXT 0xff02
%define BOOT_DIVISOR 0xff04
%define BOOT_VARIANT 0xff06
%define BOOT_LIMIT 16
%define BOOT_EXPECTED 18
%define BOOT_LABEL_COUNT 20
%define BOOT_CLOCK_PATCH 26
%define BOOT_HEADER 32
%define BOOT_CALL_COUNT 14
%assign BOOT_V4_HEADER (BOOT_HEADER+2*BOOT_CALL_COUNT)
%assign BOOT_V5_CALL_COUNT (BOOT_CALL_COUNT+0x40-0x0a)
%assign BOOT_V5_HEADER (BOOT_HEADER+2*BOOT_V5_CALL_COUNT)

proc_boot_assemble:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov cx, [bp+F_CX]
    cmp cx, CLOCK_MODULE_BYTES
    ja syscall.invalid
    jcxz .memory
    mov ax, [bp+F_DX]
    add ax, cx
    jc syscall.invalid
    cmp ax, [user_sizes+bx]
    ja syscall.invalid
.memory:
    cmp word [boot_high], 0
    je .missing
    cmp word [boot_extended], BOOT_ASM_RAM_KIB
    jb .missing
    cmp word [dos_stage_length], 0
    jne .assemble
    call media_verify_disk
    jc .missing
.assemble:
    mov word [bootstrap_size], 0
    mov ax, [bp+F_BX]
    mov [bootstrap_divisor], ax
    push bp
    call boot_assemble
    pop bp
    jc .error
    mov bx, [current]
    mov cx, [bp+F_CX]
    jcxz .ready
    mov dx, [user_alias+bx]
    mov si, [bp+F_DX]
    mov di, CLOCK_MODULE_OFFSET
    push ds
    mov ds, dx
    rep movsb
    pop ds
    mov cx, CLOCK_MODULE_OFFSET+CLOCK_MODULE_BYTES
    sub cx, di
    mov al, 0x90
    rep stosb
.ready:
    mov [bootstrap_owner], bx
    mov ax, [bootstrap_size]
    jmp sys_return
.missing:
    mov ax, -2
    jmp sys_return
.error:
    jmp syscall.invalid

boot_assemble:
    cmp word [dos_stage_length], 0
    je .disk
    mov ax, DOS_STAGE_SEG
    mov es, ax
    jmp .validate
.disk:
    mov ax, BUILD_SRC
    mov es, ax
    mov dx, BOOT_SRC_LBA
    mov cx, 1
    xor di, di
    mov al, 0x20
    call ata_transfer
    jc .failure
.validate:
    xor di, di
    call boot_source_length
    jc .failure
    mov dx, [es:BOOT_EXPECTED]
    cmp dx, CLOCK_MODULE_OFFSET+CLOCK_MODULE_BYTES
    jb .failure
    cmp dx, BOOT_IMAGE_LIMIT
    jae .failure
    mov bx, [es:BOOT_LABEL_COUNT]
    cmp bx, BOOT_SYMBOLS
    ja .failure
    mov cx, [es:BOOT_CLOCK_PATCH]
    cmp cx, CLOCK_MODULE_OFFSET
    jb .failure
    cmp cx, CLOCK_MODULE_OFFSET+CLOCK_MODULE_BYTES-3
    ja .failure
    cmp word [dos_stage_length], 0
    je .read_disk
    cmp ax, [dos_stage_length]
    jne .failure
    jmp .prepare
.read_disk:
    dec ax
    shr ax, 9
    inc ax
    mov cx, ax
    mov dx, BOOT_SRC_LBA
    xor di, di
    mov al, 0x20
    call ata_transfer
    jc .failure
.prepare:
    mov al, [es:bootstrap_magic_end-bootstrap_magic]
    mov [es:BOOT_VARIANT], al
    mov ax, [bootstrap_divisor]
    mov [es:BOOT_DIVISOR], ax
    push ds
    push es
    mov ax, BUILD_LABELS
    mov es, ax
    xor di, di
    mov ax, -1
    mov cx, BOOT_SYMBOLS
    rep stosw
    mov ax, BUILD_DST
    mov es, ax
    pop ds
    mov byte [BOOT_PASS], 1
    call boot_pass
    jc .pass_error
    inc byte [BOOT_PASS]
    call boot_pass
    jc .pass_error
    pop ds
    mov [bootstrap_size], di
    ret
.pass_error:
    pop ds
.failure:
    stc
    ret

; Validate the record signature and byte length in ES:DI.
boot_source_length:
    mov bx, di
    mov si, bootstrap_magic
    mov cx, bootstrap_magic_end-bootstrap_magic
    repe cmpsb
    jne .invalid
    mov ax, [es:di]
    sub ax, '2'
    cmp ax, 3
    ja .invalid
    mov ax, [es:bx+BOOT_LIMIT]
    cmp ax, 33
    jb .invalid
    cmp ax, 0xff00
    ja .invalid
    clc
    ret
.invalid:
    stc
    ret

boot_pass:
    mov si, BOOT_HEADER
    cmp byte [BOOT_VARIANT], '4'
    jb .start
    mov si, BOOT_V4_HEADER
    je .start
    mov si, BOOT_V5_HEADER
.start:
    xor di, di
    mov bp, [BOOT_LIMIT]
    mov word [BOOT_LABEL_NEXT], 0
.next:
    cmp si, bp
    jae .invalid
    lodsb
    test al, al
    jz .end
    cmp al, 0x40
    jae .compact
    cmp al, 9
    jbe .legacy
    cmp byte [BOOT_VARIANT], '5'
    jne .invalid
    add al, BOOT_CALL_COUNT-0x0a
    jmp .common_index
.legacy:
    xor ah, ah
    mov bx, ax
    shl bx, 1
    jmp [cs:boot_handlers+bx-2]
.compact:
    cmp al, 0x7f
    ja .branch
    and al, 0x3f
    xor ah, ah
    mov cx, ax
    inc cx
    jmp boot_literal.length
.branch:
    cmp al, 0xb0
    jae .opcode
    cmp al, 0x81
    jbe .near
    cmp al, 0x90
    jb .common_call
    cmp al, 0x9f
    jbe .condition
    cmp al, 0xa4
    ja .invalid
    je .short_jump
    add al, 0xe0-0xa0
    jmp .short
.condition:
    sub al, 0x90-0x70
    jmp .short
.short_jump:
    mov al, 0xeb
.short:
    mov cx, 2
    call boot_room
    jc .invalid
    jmp boot_rel8.emit
.near:
    add al, 0xe8-0x80
    mov cx, 3
    call boot_room
    jc .invalid
    jmp boot_rel16.emit
.common_call:
    cmp byte [BOOT_VARIANT], '4'
    jb .invalid
    sub al, 0x82
.common_index:
    mov cx, 3
    call boot_room
    jc .invalid
    xor ah, ah
    shl ax, 1
    xchg ax, bx
    mov al, 0xe8
    stosb
    mov ax, [bx+BOOT_HEADER]
    call boot_symbol.bounds
    call boot_resolve
    jmp boot_rel16.displace
.opcode:
    cmp al, 0xbf
    jbe .stack
    cmp al, 0xc7
    jbe .mov_byte
    cmp al, 0xcf
    ja .repeat
    sub al, 0xc8-0xb8
    mov cx, 3
    call boot_room
    jc .invalid
    jmp boot_mov16.emit
.mov_byte:
    sub al, 0xc0-0xb0
    mov cx, 2
    call boot_room
    jc .invalid
    jmp boot_mov8.emit
.stack:
    sub al, 0xb0-0x50
    mov cx, 1
    call boot_room
    jc .invalid
    jmp boot_stack_op.emit
.repeat:
    cmp byte [BOOT_VARIANT], '5'
    je .output_repeat
    cmp al, 0xef
    ja .invalid
    sub al, 0xd0-5
    xor ah, ah
    mov cx, ax
    mov dx, si
    add dx, 2
    cmp dx, bp
    ja .invalid
    lodsw
    cmp ax, 32
    jb .invalid
    mov bx, ax
    add bx, cx
    jc .invalid
    mov dx, si
    sub dx, 3
    cmp bx, dx
    ja .invalid
    call boot_room
    jc .invalid
    push si
    mov si, ax
    rep movsb
    pop si
    jmp .next
.output_repeat:
    cmp al, 0xf0
    jae .short_repeat
    sub al, 0xd0-5
    xor ah, ah
    mov cx, ax
    mov dx, si
    add dx, 2
    cmp dx, bp
    ja .invalid
    lodsw
    jmp .copy_output
.short_repeat:
    sub al, 0xf0-3
    xor ah, ah
    mov cx, ax
    cmp si, bp
    jae .invalid
    lodsb
    inc ax
.copy_output:
    test ax, ax
    jz .invalid
    cmp ax, di
    ja .invalid
    call boot_room
    jc .invalid
    push si
    push ds
    mov si, di
    sub si, ax
    push es
    pop ds
    rep movsb
    pop ds
    pop si
    jmp .next
.end:
    mov ax, [BOOT_LABEL_NEXT]
    cmp ax, [BOOT_LABEL_COUNT]
    jne .invalid
    cmp si, bp
    jne .invalid
    cmp di, [BOOT_EXPECTED]
    jne .invalid
    clc
    ret
.invalid:
    stc
    ret

boot_literal:
    mov ax, si
    add ax, 2
    cmp ax, bp
    ja boot_pass.invalid
    lodsw
    mov cx, ax
.length:
    mov bx, si
    add bx, cx
    jc boot_pass.invalid
    cmp bx, bp
    ja boot_pass.invalid
    call boot_room
    jc boot_pass.invalid
    rep movsb
    jmp boot_pass.next

boot_fill:
    mov ax, si
    add ax, 3
    cmp ax, bp
    ja boot_pass.invalid
    lodsw
    mov cx, ax
    lodsb
    call boot_room
    jc boot_pass.invalid
    rep stosb
    jmp boot_pass.next

boot_label:
    mov bx, [BOOT_LABEL_NEXT]
    cmp bx, [BOOT_LABEL_COUNT]
    jae boot_pass.invalid
    inc word [BOOT_LABEL_NEXT]
    shl bx, 1
    push es
    mov ax, BUILD_LABELS
    mov es, ax
    cmp byte [BOOT_PASS], 2
    je .verify
    mov [es:bx], di
.verify:
    cmp [es:bx], di
    pop es
    jne boot_pass.invalid
    jmp boot_pass.next

boot_rel16:
    mov cx, 3
    call boot_opcode
    jc boot_pass.invalid
    cmp al, 0xe8
    je .emit
    cmp al, 0xe9
    jne boot_pass.invalid
.emit:
    stosb
    call boot_target
.displace:
    jc boot_pass.invalid
    sub ax, di
    sub ax, 2
    stosw
    jmp boot_pass.next

boot_rel8:
    mov cx, 2
    call boot_opcode
    jc boot_pass.invalid
    cmp al, 0xeb
    je .emit
    cmp al, 0x70
    jb boot_pass.invalid
    cmp al, 0x7f
    jbe .emit
    cmp al, 0xe0
    jb boot_pass.invalid
    cmp al, 0xe3
    ja boot_pass.invalid
.emit:
    stosb
    call boot_target
    jc boot_pass.invalid
    sub ax, di
    dec ax
    cmp byte [BOOT_PASS], 1
    je .byte
    cmp ax, 127
    jbe .byte
    cmp ax, -128
    jb boot_pass.invalid
.byte:
    stosb
    jmp boot_pass.next

; Resolve a numeric label in the symbol table in pass 2.
boot_target:
    call boot_symbol
boot_resolve:
    jc .done
    mov ax, di
    inc ax
    cmp byte [BOOT_PASS], 1
    je .done
    push es
    mov ax, BUILD_LABELS
    mov es, ax
    mov ax, [es:bx]
    pop es
    cmp ax, -1
    jne .valid
    stc
    ret
.valid:
    clc
.done:
    ret

boot_symbol:
    cmp byte [BOOT_VARIANT], '2'
    jne .packed
    mov bx, si
    add bx, 2
    cmp bx, bp
    ja .invalid
    lodsw
.bounds:
    cmp ax, [BOOT_LABEL_COUNT]
    jae .invalid
    mov bx, ax
    shl bx, 1
    clc
    ret
.packed:
    ; Packed references use a biased delta or a big-endian label number.
    cmp si, bp
    jae .invalid
    lodsb
    cmp byte [BOOT_VARIANT], '5'
    jne .v3
    cmp al, 0x10
    jb .absolute
    xor ah, ah
    sub ax, 136
    jmp .delta
.v3:
    test al, al
    js .relative
.absolute:
    cmp si, bp
    jae .invalid
    mov ah, al
    lodsb
    jmp .bounds
.relative:
    and ax, 0x7f
    sub ax, 64
.delta:
    add ax, [BOOT_LABEL_NEXT]
    jmp .bounds
.invalid:
    stc
    ret

boot_mov16:
    mov cx, 3
    call boot_opcode
    jc boot_pass.invalid
    cmp al, 7
    ja boot_pass.invalid
    add al, 0xb8
.emit:
    stosb
    mov ax, si
    add ax, 2
    cmp ax, bp
    ja boot_pass.invalid
    mov bx, di
    dec bx
    cmp bx, [BOOT_CLOCK_PATCH]
    jne .ordinary
    mov ax, [BOOT_DIVISOR]
    test ax, ax
    jz .ordinary
    add si, 2
    stosw
    jmp boot_pass.next
.ordinary:
    movsw
    jmp boot_pass.next

boot_mov8:
    mov cx, 2
    call boot_opcode
    jc boot_pass.invalid
    cmp al, 7
    ja boot_pass.invalid
    add al, 0xb0
.emit:
    stosb
    cmp si, bp
    jae boot_pass.invalid
    movsb
    jmp boot_pass.next

boot_stack_op:
    mov cx, 1
    call boot_opcode
    jc boot_pass.invalid
    cmp al, 15
    ja boot_pass.invalid
    add al, 0x50
.emit:
    stosb
    jmp boot_pass.next

boot_ret:
    mov cx, 1
    call boot_room
    jc boot_pass.invalid
    mov al, 0xc3
    stosb
    jmp boot_pass.next

boot_opcode:
    cmp si, bp
    jae .invalid
    call boot_room
    jc .done
    lodsb
    ret
.invalid:
    stc
.done:
    ret

boot_room:
    mov dx, di
    add dx, cx
    jc .invalid
    cmp dx, [BOOT_EXPECTED]
    ja .invalid
    clc
    ret
.invalid:
    stc
    ret

proc_boot_size:
    cmp bx, [bootstrap_owner]
    jne syscall.invalid
    mov ax, [bootstrap_size]
    test ax, ax
    jz syscall.invalid
    jmp sys_return

proc_boot_read:
    cmp bx, [bootstrap_owner]
    jne syscall.invalid
    cmp word [bootstrap_size], 0
    je syscall.invalid
    mov si, [bp+F_BX]
    mov cx, [bp+F_CX]
    cmp cx, KERNEL_COPY_LIMIT
    ja syscall.invalid
    mov ax, [bootstrap_size]
    sub ax, si
    jc syscall.invalid
    cmp cx, ax
    jbe .range
    mov cx, ax
.range:
    mov di, [bp+F_DX]
    mov ax, di
    add ax, cx
    jc syscall.invalid
    cmp ax, [user_sizes+bx]
    ja syscall.invalid
    mov es, [user_alias+bx]
    mov dx, BUILD_DST
    push ds
    mov ds, dx
    mov ax, cx
    rep movsb
    pop ds
    jmp sys_return

boot_handlers dw boot_literal,boot_fill,boot_label,boot_rel16,boot_rel8
              dw boot_mov16,boot_mov8,boot_stack_op,boot_ret
bootstrap_magic db "286BSD-NASK-v"
bootstrap_magic_end:

%macro bootstrap_bss 0
bootstrap_divisor resw 1
bootstrap_owner resw 1
bootstrap_size resw 1
%endmacro
