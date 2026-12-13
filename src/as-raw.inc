%ifdef CF_AS_STORAGE
; Keep the branch bitmap in the output buffer and after the repeat frames.
; Stream emitted bytes through the space after the macro table.
%define ASM_RELAX_CHUNK 64
%define ASM_RELAX_OUTPUT (CF_AS_STORAGE_ADDR-ASM_RELAX_CHUNK)
%define ASM_RELAX_HEAD_BYTES 512
%define ASM_RELAX_TAIL_BYTES 108
%define ASM_RELAX_BITS ((ASM_RELAX_HEAD_BYTES+ASM_RELAX_TAIL_BYTES)*8)

; BX is the bitmap byte index. This part fits in the main assembler overlay.
asm_relax_map:
    cmp bh, ASM_RELAX_HEAD_BYTES/256
    jae .tail
    add bx, U(asm_program_output)
    ret
.tail:
    add bx, U(asm_repeat_frames_end)-ASM_RELAX_HEAD_BYTES
    ret
%endif

; The raw spool symbol table starts after the first output sector. Move
; it behind the output if both fit, or stage output one sector at a time.
asm_raw_prepare:
    mov ax, [U(asm_cursor)]
    dec ax
    mov [U(asm_output_last)], ax
    cmp ax, 512
    jb .ready
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    jne .stage                 ; The expanded macro table occupies this buffer.
%endif
    mov si, U(asm_raw_symbols)
    mov cx, [U(asm_symbol_end)]
    sub cx, si
    inc ax
    add ax, cx
    jc .stage
    cmp ax, ASM_RAW_BYTES
    ja .stage
    add ax, U(asm_program_output)
    mov [U(asm_symbol_end)], ax
    mov [U(asm_symbol_limit)], ax
    mov di, ax
    sub ax, cx
    mov [U(asm_symbol_table)], ax
    ; The destination may overlap the original table at its higher end.
    add si, cx
    dec si
    dec di
    std
    rep movsb
    cld
    jmp .ready
.stage:
    call asm_raw_target
    jc .failed
    mov cx, SPOOL_STAGE_OPEN_REPLACE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .failed
    mov byte [U(asm_raw_stage)], 1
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
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_relax_phase)], 0
    jne asm_relax_byte
%endif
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
asm_raw_flush_from:
    mov cx, SPOOL_STAGE_WRITE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz asm_invalid
    ret

asm_raw_publish:
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_relax_phase)], 0
    jne asm_relax_publish
%endif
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
