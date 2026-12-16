%ifdef CF_COMMAND_OVERLAYS
%define ASM_PROGRESS_LINES 2048
%endif

; Assemble the small NASM-compatible dialect into the guest's module buffer.
assemble_clock:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, U(asm_output)
    mov dx, U(asm_output)+CLOCK_MODULE_BYTES-1
assemble_source:
    mov [U(asm_output_base)], bx
    mov [U(asm_output_last)], dx
    mov byte [U(asm_segment_override)], 0
    mov byte [U(asm_custom_error)], 0
    mov byte [U(asm_interrupted)], 0
    mov word [U(asm_error_text)], U(asm_error)
    mov word [U(asm_macro_base)], U(asm_macros)
    mov word [U(asm_macro_limit)], U(asm_macros_end)
%ifdef CF_AS_STORAGE
    ; Clear the adjacent disk-symbol and relaxation state bytes together.
    mov word [U(asm_disk_symbols)], 0
%endif
%endif
    cmp byte [si], 0
    je .file_error
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_output)
    je .load_clock
    call asm_source_begin
    jc .file_error
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_spill_option)], 0
    je .first_pass
    mov bx, CF_AS_STORAGE_OVERLAY
    sys SYS_SHELL_OVERLAY
    test ax, ax
    jnz .file_error
    call asm_disk_symbols_begin
    cmp byte [U(asm_relax_option)], 0
    je .first_pass
    call asm_relax_begin
    jc .failed
%endif
    jmp .first_pass
.load_clock:
%endif
    mov di, U(cc_source)
    mov cx, FILE_CAPACITY
    call read_small_file
    jc .file_error
    mov si, U(cc_source)
    mov [U(asm_start)], si
    mov [U(asm_end)], di
.first_pass:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, U(asm_native_symbols)
    mov dx, U(asm_native_symbols)+ASM_NATIVE_SYMBOL_SPACE
    cmp word [U(asm_output_base)], 0
    jne .symbols_ready
    mov ax, U(asm_raw_symbols)
    mov dx, U(asm_raw_symbols)+ASM_RAW_SYMBOL_SPACE
.symbols_ready:
    mov [U(asm_symbol_table)], ax
    mov [U(asm_symbol_limit)], dx
    mov [U(asm_symbol_end)], ax
%else
    mov word [U(asm_symbol_end)], U(asm_symbols)
%endif
    mov byte [U(asm_pass)], 1
.rewind:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_output)
    je .rewind_clock
    call asm_pp_seed
    call asm_source_rewind
    jc .file_error
    jmp .start_pass
.rewind_clock:
%endif
    mov si, [U(asm_start)]
    mov [U(asm_scan)], si
.start_pass:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(asm_progress_option)], 0
    je .pass_ready
    mov word [U(asm_progress_left)], ASM_PROGRESS_LINES
    mov si, U(asm_progress_layout)
    cmp byte [U(asm_pass)], 1
    je .report_pass
    mov si, U(asm_progress_output)
.report_pass:
    call print
.pass_ready:
    mov ax, [U(asm_output_base)]
    mov [U(asm_cursor)], ax
    mov byte [U(asm_absolute_mode)], 0
%else
    mov word [U(asm_cursor)], U(asm_output)
%endif
    mov word [U(asm_lineno)], 0
.line:
%ifdef CF_COMMAND_OVERLAYS
    ; The shell owns the terminal while the assembler is running.
    test byte [U(asm_lineno)], 31
    jnz .continue_line
    sys SYS_TTY_BREAK
    cmp al, 3
    je .interrupt
.continue_line:
%endif
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_spill_option)], 0
    je .scan_line
    cmp byte [U(asm_spill_failed)], 0
    jne .file_error
.scan_line:
%endif
    mov si, [U(asm_scan)]
    cmp si, [U(asm_end)]
%ifdef CF_COMMAND_OVERLAYS
    jb .line_ready
    cmp word [U(asm_output_base)], U(asm_output)
    je .complete
    call asm_source_next_line
    jc .file_error
    jz .complete
.line_ready:
    cmp byte [U(asm_progress_option)], 0
    je .count_line
    dec word [U(asm_progress_left)]
    jnz .count_line
    pusha
    say asm_progress_prefix
    mov ax, ASM_PROGRESS_LINES
    call print_number
    say asm_progress_suffix
    popa
    mov word [U(asm_progress_left)], ASM_PROGRESS_LINES
.count_line:
%else
    jae .complete
%endif
    inc word [U(asm_lineno)]
    mov di, U(asm_line)
%ifdef CF_COMMAND_OVERLAYS
    xor dl, dl
%endif
.copy:
    cmp si, [U(asm_end)]
%ifdef CF_COMMAND_OVERLAYS
    jae .copy_boundary
%else
    jae .line_end
%endif
    lodsb
    cmp al, 10
    je .line_end
    cmp al, 13
    je .copy
%ifdef CF_COMMAND_OVERLAYS
    test dl, dl
    jz .unquoted
    cmp al, dl
    jne .line_byte
    xor dl, dl
    jmp .line_byte
.unquoted:
%endif
    cmp al, ';'
    je .comment
%ifdef CF_COMMAND_OVERLAYS
    cmp al, '"'
    je .quote
    cmp al, 39
    jne .line_byte
.quote:
    mov dl, al
.line_byte:
%endif
    cmp di, U(asm_line)+ASM_LINE_BYTES-1
    jae .error
    stosb
    jmp .copy
.comment:
    cmp si, [U(asm_end)]
%ifdef CF_COMMAND_OVERLAYS
    jae .comment_boundary
%else
    jae .line_end
%endif
    lodsb
    cmp al, 10
    jne .comment
.line_end:
    mov [U(asm_scan)], si
.trim:
    cmp di, U(asm_line)
    jbe .parse
    cmp byte [di-1], ' '
    ja .parse
    dec di
    jmp .trim
.parse:
    mov byte [di], 0
    mov si, U(asm_line)
    call skip_spaces
    cmp byte [si], 0
    je .line
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_output)
    je .label
    mov ax, [U(asm_absolute_cursor)]
    cmp byte [U(asm_absolute_mode)], 0
    jne .line_address
    mov ax, [U(asm_cursor)]
    sub ax, [U(asm_output_base)]
    add ax, [U(asm_origin)]
.line_address:
    mov [U(asm_line_address)], ax
    call asm_macro_expand
    jc .error
    call asm_pp_line
    jc .error
    test ax, ax
    jnz .line
    call asm_pp_expand_aliases
    jc .error
    call asm_macro_call
    jc .error
    test ax, ax
    jnz .line
    call asm_scoped_line
    jc .error
    cmp byte [si], 0
    je .line
    jmp .instruction
.label:
%endif
    cmp byte [di-1], ':'
    jne .instruction
    mov byte [di-1], 0
    call asm_label
    jc .error
    jmp .line
.instruction:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_output)
    je .legacy_instruction
    push si
    call asm_native_instruction
    pop si
    jc .error
    test ax, ax
    jnz .line
.legacy_instruction:
%endif
    mov bx, U(asm_patterns)
.try:
    mov di, [bx]
    test di, di
    jz .error
    push si
    push bx
    mov bx, di
    call asm_prefix
    pop bx
    jc .next
    call [bx+2]
    pop si
    jc .error
    jmp .line
.next:
    pop si
    add bx, 4
    jmp .try
.complete:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(asm_output_base)]
    cmp ax, U(asm_output)
    je .length
    cmp byte [U(asm_pp_depth)], 0
    jne .error
.length:
    cmp [U(asm_cursor)], ax
%else
    cmp word [U(asm_cursor)], U(asm_output)
%endif
    je .error
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_relax_phase)], 0
    je .ordinary_end
    call asm_relax_next
    jc .error
    jnz .rewind
    ret
.ordinary_end:
%endif
    cmp byte [U(asm_pass)], 2
    je .done
%ifdef CF_COMMAND_OVERLAYS
    test ax, ax
    jnz .next_pass
    call asm_raw_prepare
    jc .failed
.next_pass:
%endif
    inc byte [U(asm_pass)]
    jmp .rewind
.done:
%ifdef CF_COMMAND_OVERLAYS
    test ax, ax
    jnz .success
    mov ax, [U(asm_output_last)]
    inc ax
    cmp [U(asm_cursor)], ax
    jne .error
.success:
%endif
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.interrupt:
    mov byte [U(asm_interrupted)], 1
    jmp short .failed
%endif
.file_error:
    say asm_file
.failed:
    stc
    ret
.error:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(asm_custom_error)], 0
    jne .failed
    mov si, [U(asm_error_text)]
    call print
%else
    say asm_error
%endif
    mov ax, [U(asm_lineno)]
    call print_number
    say newline
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(asm_line)+ASM_LINE_BYTES-1], 0
    mov si, U(asm_line)
    call skip_spaces
    jz .failed
    call print
    say newline
%endif
    stc
    ret
%ifdef CF_COMMAND_OVERLAYS
.copy_boundary:
    call .refill
    jc .file_error
    jnz .copy
    jmp .line_end
.comment_boundary:
    call .refill
    jc .file_error
    jnz .comment
    jmp .line_end
.refill:
    cmp word [U(asm_output_base)], U(asm_output)
    jne .stream
    xor ax, ax
    ret
.stream:
    push di
    push dx
    call asm_source_advance
    pop dx
    pop di
    ret
%endif
