; The raw spool symbol table starts after the first output sector. Move
; a small table aside when possible, or stage output one sector at a time.
asm_raw_prepare:
    mov ax, [U(asm_cursor)]
    dec ax
    mov [U(asm_output_last)], ax
    cmp ax, 512
    jb .ready
    cmp ax, ASM_RAW_BYTES
    jae .stage
    mov si, U(asm_raw_symbols)
    mov cx, [U(asm_symbol_end)]
    sub cx, si
    cmp cx, ASM_SYMBOL_COUNT*ASM_SYMBOL_BYTES
    ja .stage
    mov di, U(asm_symbols)
    mov [U(asm_symbol_table)], di
    mov word [U(asm_symbol_limit)], U(asm_symbols)+ASM_SYMBOL_COUNT*ASM_SYMBOL_BYTES
    rep movsb
    mov [U(asm_symbol_end)], di
    jmp .ready
.stage:
    call asm_raw_target
    jc .failed
    mov cx, SPOOL_STAGE_OPEN_REPLACE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .failed
    inc byte [U(asm_raw_stage)]
.ready:
    clc
    ret
.failed:
    say not_writable
    stc
    ret

asm_raw_word:
    call asm_byte
    jc .done
    xchg al, ah
    call asm_byte
    xchg al, ah
.done:
    ret

asm_raw_byte:
    inc word [U(asm_cursor)]
    cmp byte [U(asm_pass)], 1
    je .ready
    cmp byte [U(asm_raw_stage)], 0
    je .store
    and di, 511
.store:
    mov [U(asm_program_output)+di], al
    cmp di, 511
    jne .ready
    cmp byte [U(asm_raw_stage)], 0
    je .ready
    pusha
    mov bx, 512
    call asm_raw_flush
    popa
    ret
.ready:
    clc
    ret

asm_raw_flush:
    mov dx, U(asm_program_output)
    mov cx, SPOOL_STAGE_WRITE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz asm_invalid
    ret

asm_raw_publish:
    mov bx, ax
    and bx, 511
    jz .name
    call asm_raw_flush
    jc .bad
.name:
    call asm_raw_target
    jc .bad
    mov cx, SPOOL_STAGE_PUBLISH_REPLACE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jz asm_save_raw.written
.bad:
    call asm_raw_abort
    jmp write_error

asm_raw_target:
    mov si, [U(cc_output)]
    call spool_target_path
    mov dx, U(path_buf)
    ret

asm_raw_abort:
    cmp byte [U(asm_raw_stage)], 0
    je .done
    mov cx, SPOOL_STAGE_ABORT
    sys SYS_SPOOL_DIRECTORY
.done:
    ret

asm_raw_stage db 0
