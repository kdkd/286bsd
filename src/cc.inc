%define CC_NAMED_PREFIX 5
; Compile the small C dialect to a flat 80286 program.
%include "cc-layout.inc"
%ifdef CF_COMMAND_OVERLAYS
    %define CC_IDENT_BYTES 16
    %define CC_LINE_MARKER 1
%else
    %define CC_IDENT_BYTES 8
%endif

cmd_cc:
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
    jmp short cc_options_entry
overlay_cpp:
    mov al, 1
cc_options_entry:
    mov [U(cc_preprocess_only)], al
    mov di, U(cc_version_option)
    call same
    je .version
    mov di, U(cc_verbose_option)
    call same
    jne .compile
.version:
    say cc_version_text
    jmp ok
.compile:
%endif
    xor ax, ax
    mov [U(cc_output)], ax
%ifdef CF_COMMAND_OVERLAYS
    mov [U(literal_used)], ax
    mov word [U(cc_globals_next)], U(cc_globals)
    mov word [U(cc_functions_next)], U(cc_functions)
    mov [U(cc_enum_end)], ax
    mov word [U(cc_diagnostic)], U(syntax_msg)
    mov word [U(cc_alias_end)], U(cc_aliases)
    mov word [U(cc_macro_floor)], U(cc_source)
    mov word [U(cc_macro_top)], U(cc_source)+CC_SOURCE_MAX+1
    mov word [U(cc_include_next)], U(cc_include_paths)
    push si
    mov si, U(cc_predefined_macros)
    mov di, U(cc_macros)
    mov cx, cc_predefined_macros_end-cc_predefined_macros
    rep movsb
    mov [U(cc_macro_endptr)], di
    mov byte [U(cc_macro_count)], 2
    pop si
.options:
    mov al, 1
    cmp word [si], '-E'
    je .preprocess_option
    inc ax
    cmp word [si], '-M'
    jne .include_option
.preprocess_option:
    cmp byte [si+2], ' '
    ja .include_option
    mov [U(cc_preprocess_only)], al
    add si, 2
    call skip_spaces
    jmp .options
.include_option:
    mov ax, U(cc_include_option)
    cmp word [si], '-I'
    je .value_option
    mov ax, U(cc_define_option)
    cmp word [si], '-D'
    je .value_option
    mov ax, U(cc_undef_option)
    cmp word [si], '-U'
    jne .output
.value_option:
    add si, 2
    call ax
    jc .usage
    call skip_spaces
    jmp .options
.output:
%else
    mov [U(cc_macro_count)], al
%endif
    cmp word [si], 0x6f2d
    jne .source
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc .usage
    mov [U(cc_output)], dx
    jmp .options
%else
    call split_argument
    jc .usage
    mov [U(cc_output)], si
    mov si, bx
    call skip_spaces
%endif
.source:
%ifdef CF_COMMAND_OVERLAYS
    call shell_source_path
    jc .usage
%endif
    cmp byte [si], 0
    je .usage
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(cc_preprocess_only)], 2
    jne .open_source
    cmp word [U(cc_output)], 0
    jne .usage
    call cc_dependency_start
    jc .syntax
.open_source:
%endif
    call cc_open_source
    jc .syntax
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(cc_preprocess_only)], 2
    je .include
    cmp byte [U(cc_preprocess_only)], 1
    je cc_emit_preprocessed
%endif
    mov byte [U(executable_ready)], 0
    push si
    mov si, U(cwd_path)
    mov di, U(executable_directory)
    call copy_string
    pop si
    mov di, U(executable)
    xor ax, ax
%ifndef CF_COMMAND_OVERLAYS
    mov [U(literal_used)], ax
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov [U(cc_main_seen)], al
%else
    mov [U(cc_function_count)], al
    mov [U(cc_has_args)], al
%endif
.include:
    mov bx, U(token_include)
    call cc_token
    jc .define
    call cc_open_header
    jc .syntax
    jmp .include
.define:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(cc_preprocess_only)], 2
    jne .main
    say newline
    jmp ok
%else
    mov bx, U(cc_define_token)
    call cc_token
    jc .main
    call cc_define_macro
    jc .syntax
    jmp .include
%endif
.main:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(cc_macro_top)]
    mov [U(cc_enum_end)], ax
%endif
    call cc_translation_unit
    jc .syntax
    mov ax, di
    sub ax, U(executable)
    mov [U(executable_length)], ax
    mov byte [U(executable_ready)], 1
    cmp word [U(cc_output)], 0
    je .report
    mov bx, U(executable)
    mov cx, [U(literal_used)]
    mov dx, U(cc_written)
    jmp save_native_program
.report:
    push ax
    say compiled
    pop ax
    call print_number
    say code_bytes
    jmp ok
.syntax:
%ifdef CF_EXTENDED_IO
    push si
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(cc_diagnostic)]
    call print_stderr
%else
    say syntax_msg
%endif
%ifdef CF_EXTENDED_IO
    pop di
    mov si, U(cc_source)
    cmp di, si
    jb .failed
    cmp di, U(cc_source)+CC_SOURCE_MAX
    ja .failed
    mov cx, 1
.source_line:
    cmp si, di
    jae .line_number
    lodsb
    test al, al
    jz .line_number
%ifdef CF_COMMAND_OVERLAYS
    cmp al, CC_LINE_MARKER
    je .mapped_line
%endif
    cmp al, 10
    jne .source_line
    inc cx
%ifdef CF_COMMAND_OVERLAYS
    jnz .source_line
    dec cx
%endif
    jmp .source_line
%ifdef CF_COMMAND_OVERLAYS
.mapped_line:
    ; The marker and four encoded digits are compiler whitespace.
    xor bx, bx
    mov cx, 4
.line_digit:
    lodsb
    and ax, 15
    shl bx, 4
    or bx, ax
    loop .line_digit
    lea cx, [bx-1]
    jmp .source_line
%endif
.line_number:
    push cx
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(cc_near_line)
    call print_stderr
    pop ax
    call print_number_stderr
    mov si, U(newline)
    call print_stderr
%else
    say cc_near_line
    pop ax
    call print_number
    say newline
%endif
%endif
.failed:
    mov ax, 1
    ret
.usage:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(cc_diagnostic)], U(syntax_msg)
    jne .syntax
    jmp cpp_usage
%else
    say cc_usage
    jmp .failed
%endif

%ifdef CF_COMMAND_OVERLAYS
cc_emit_preprocessed:
    mov cl, [U(cc_macro_count)]
    mov di, [U(cc_output)]
    mov bp, [U(cc_alias_end)]
    jmp cpp_emit
cc_preprocess_only db 0       ; 1 emits preprocessed C, 2 emits dependencies
%include "cc-depend.inc"
%endif

cc_translation_unit:
%ifdef CF_COMMAND_OVERLAYS
    call skip_spaces
    jz .end
    mov bx, U(token_typedef)
    call cc_token
    jc .declaration
    call cc_define_alias
    jnc cc_translation_unit
    ret
.declaration:
    call cc_enum_definition
    jc .enum_done
    test ax, ax
    jnz .enum
    mov bx, U(cc_static_token)
    call cc_token
    xor ax, ax
    mov [U(cc_has_args)], al
    mov [U(cc_pointer_slots)], ax
    mov [U(cc_word_slots)], ax
    mov [U(cc_byte_slots)], ax
    mov [U(cc_return_type)], al
    mov [U(cc_return_word)], al
    mov [U(cc_stack_args)], al
    mov [U(cc_symbol_count)], al
    mov [U(cc_arrays_used)], al
%else
    mov byte [U(cc_symbol_count)], 0
%ifdef CF_EXTENDED_IO
    mov byte [U(cc_arrays_used)], 0
%else
    mov byte [U(cc_array_name)], 0
%endif
%endif
    call cc_integer_type
    jc .main_name
%ifdef CF_COMMAND_OVERLAYS
    call cc_declarator_star
    jc .integer_name
    mov byte [U(cc_return_word)], CC_FUNC_WORD_RETURN
    mov dl, CC_FUNC_RET_POINTER
    jmp .helper_result
.integer_name:
%endif
    mov bx, U(token_main)
    call cc_token
    jnc .entry
%ifdef CF_COMMAND_OVERLAYS
    push si
    call cc_identifier
    jc .invalid_declaration
    call skip_spaces
    cmp byte [si], '('
    pop si
    je .helper
    mov byte [U(cc_declare_word)], 1
    jmp .global
.invalid_declaration:
    pop si
    jmp cc_call_error
.enum:
    call cc_end_statement
    jnc cc_translation_unit
.enum_done:
    ret
%endif
.helper:
    call cc_define_helper
    jnc cc_translation_unit
    ret
.main_name:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, U(token_void)
    call cc_token
    mov dl, CC_FUNC_RET_VOID
    jnc .helper_result
    call cc_char_type
    jc .implicit_int
    call cc_declarator_star
    jc .char_global
    mov dl, CC_FUNC_RET_POINTER
.helper_result:
    mov bx, U(token_main)
    call cc_token
    jnc .invalid
    mov [U(cc_return_type)], dl
    jmp .helper
.char_global:
    mov byte [U(cc_declare_word)], 0
.global:
    call cc_define_global
    jnc cc_translation_unit
    ret
.implicit_int:
%endif
    mov bx, U(token_main)
    call cc_token
%ifdef CF_COMMAND_OVERLAYS
    jc .helper
%else
    jc .done
%endif
.entry:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(cc_main_seen)], 0
    jne .invalid
    inc byte [U(cc_main_seen)]
    cmp word [U(cc_functions_next)], U(cc_functions)
%else
    cmp byte [U(cc_function_count)], 0
%endif
    je .main_parameters
    mov bx, U(executable)+1
    call cc_patch
.main_parameters:
    mov bx, U(token_lparen)
    call cc_token
    jc .done
    call cc_parameters
    jc .done
    call cc_frame
    jc .done
    call cc_function_body
%ifdef CF_COMMAND_OVERLAYS
    jnc cc_translation_unit
    ret
.end:
    cmp byte [U(cc_main_seen)], 0
    je .invalid
    jmp cc_check_helpers
%else
    jc .done
    call skip_spaces
    cmp byte [si], 0
    jne .invalid
    clc
%endif
.done:
    ret

.invalid:
    stc
    ret

cc_function_body:
    mov bx, U(token_open)
    call cc_token
    jc .done
    call cc_block
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    ; Array offsets reserve room for scalar declarations that follow them.
    cmp byte [U(cc_arrays_used)], 0
    jne .epilogue
    xor ax, ax
    mov al, [U(cc_symbol_count)]
    cmp al, 8
    jae .frame_size
    mov al, 8
.frame_size:
    shl ax, 1
    mov bx, [U(cc_frame_patch)]
    mov [bx], ax
.epilogue:
%endif
    call cc_room
    jc .done
    mov ax, 0xc031             ; xor ax, ax (falling off main returns zero)
    stosw
    jmp cc_return_code
.done:
    ret

cc_frame:
    call cc_room
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    mov al, 0xc8               ; enter imm16, 0
    stosb
%else
    mov al, 0x55               ; push bp
    stosb
    mov ax, 0xe589             ; mov bp, sp
    stosw
    mov ax, 0xec81             ; sub sp, imm16
    stosw
%endif
    mov [U(cc_frame_patch)], di
    mov ax, CC_FRAME_BYTES
    stosw
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
    stosb
%endif
    clc
.done:
    ret

cc_return_code:
    mov ax, 0xc3c9             ; leave / ret
    stosw
    clc
    ret

cc_parameters:
    mov bx, U(token_void)
    call cc_token
    jnc .close
    call cc_right_paren
    jnc .done
    call .integer
    jc .traditional
    mov bx, U(token_argc)
    call cc_main_parameter_name
    jc .done
    mov bx, U(token_comma)
    call cc_token
    jc .done
    call .argv_type
    jc .done
    mov bx, U(token_argv)
    call cc_main_parameter_name
    jc .done
    call cc_right_paren
    jc .done
    jmp short .arguments
.close:
    jmp cc_right_paren
.traditional:
    mov bx, U(token_argc)
    call cc_main_parameter_name
    jc .done
    mov bx, U(token_comma)
    call cc_token
    jc .done
    mov bx, U(token_argv)
    call cc_main_parameter_name
    jc .done
    call .close
    jc .done
    call .integer
    jc .done
    mov bx, U(token_argc)
    call cc_token
    jc .done
    mov bx, U(token_semi)
    call cc_token
    jc .done
    call .argv_type
    jc .done
    mov bx, U(token_argv)
    call cc_token
    jc .done
    mov bx, U(token_semi)
    call cc_token
    jc .done
.arguments:
%ifdef CF_COMMAND_OVERLAYS
    push si
    push di
    mov si, U(token_argc)
    mov di, U(token_argv)
    call same
    pop di
    pop si
    je .duplicate
%endif
    mov byte [U(cc_has_args)], 1
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.duplicate:
    stc
    ret
%endif
.integer:
%ifdef CF_COMMAND_OVERLAYS
    call cc_register_hint
    jmp cc_integer_type
%else
    mov bx, U(token_int)
    jmp cc_token
%endif
.argv_type:
%ifdef CF_COMMAND_OVERLAYS
    call cc_register_hint
    call cc_char_type
    jc .done
    call cc_declarator_star
    jc .done
    jmp cc_declarator_star
%else
    mov bx, U(token_char)
    call cc_token
    jc .done
    mov bx, U(token_star)
    call cc_token
    jc .done
    jmp cc_token
%endif
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_main_parameter_name:
    push di
    mov di, bx
    mov cx, CC_IDENT_BYTES-1
    jmp cc_lex_identifier
%else
cc_main_parameter_name equ cc_token
%endif

cc_puts:
    mov ax, W(lib_puts)
%ifdef CF_COMMAND_OVERLAYS
    jmp cc_string_function
%else
    call cc_string_function
    jc cc_call_error
    jmp cc_end_statement
%endif

%ifndef CF_COMMAND_OVERLAYS
cc_fputs:
    call cc_fputs_expression
    jc cc_call_error
    jmp cc_end_statement

cc_fputs_expression:
    call cc_string_start
    jc cc_call_error
    mov bx, U(token_comma)
    call cc_token
    jc cc_call_error
    mov bx, U(token_stdout)
    call cc_token
    jc cc_call_error
    call cc_right_paren
    jc cc_call_error
    mov ax, WX(lib_fputs)
    jmp cc_call_native
%endif

cc_strcmp:
    call cc_string_start
    jc cc_call_error
    mov bx, U(token_comma)
    call cc_token
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov al, 0x56                ; push si, the first string
    stosb
%ifdef CF_COMMAND_OVERLAYS
    call cc_pointer_value
%else
    call cc_string_arg
%endif
    jc cc_call_error
    call cc_right_paren
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov ax, 0xf789              ; mov di, si
    stosw
    mov al, 0x5e                ; pop si
    stosb
    mov ax, WX(lib_strcmp)
    jmp cc_call_native

%ifndef CF_COMMAND_OVERLAYS
cc_putchar:
    call cc_putchar_expression
    jc cc_call_error
    jmp cc_end_statement

cc_sleep:
    call cc_sleep_expression
    jc cc_call_error
%endif
cc_end_statement:
    mov bx, U(token_semi)
    jmp cc_token

%ifndef CF_COMMAND_OVERLAYS
cc_find_nullary:
    mov bx, U(cc_nullary_table)
    jmp cc_find_token

cc_nullary_function:
    push ax
    mov bx, U(token_lparen)
    call cc_token
    jc .error
    call cc_right_paren
    pop ax
    jc cc_call_error
    jmp cc_call_native
.error:
    pop ax
    jmp cc_call_error
%endif

cc_putchar_expression:
    mov ax, W(lib_putchar)
    jmp cc_integer_function

cc_sleep_expression:
    mov ax, W(lib_sleep)
cc_integer_function:
    push ax
    mov bx, U(token_lparen)
    call cc_token
    jc .error
    call cc_expression
    jc .error
    call cc_right_paren
    pop ax
    jc cc_call_error
    jmp cc_call_native
.error:
    pop ax
    jmp cc_call_error

cc_string_function:
    push ax
    call cc_string_start
    jc .error
    call cc_right_paren
    pop ax
    jc cc_call_error
    jmp cc_call_native
.error:
    pop ax
cc_call_error:
    stc
    ret

cc_string_start:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_call_error
%ifdef CF_COMMAND_OVERLAYS
    jmp cc_pointer_value
%else
    jmp cc_string_arg
%endif

cc_string_arg:
    call cc_room
    jc .bad
    mov bx, U(token_quote)
    call cc_token
    jc .argument
%ifdef CF_COMMAND_OVERLAYS
    call cc_literal
    jc .bad
    jmp .emit_address
.decode:
%endif
    push di
    mov di, U(literal_buffer)
    add di, [U(literal_used)]
    push di
.copy:
    lodsb
    cmp al, '"'
    je .end
    cmp al, 32
    jb .bad_string
    cmp al, 92
    jne .byte
    call cc_escape
    jc .bad_string
.byte:
    cmp di, U(literal_buffer)+FILE_CAPACITY
    jae .bad_string
    stosb
    jmp .copy
.end:
%ifdef CF_COMMAND_OVERLAYS
    call cc_next_literal
    jnc .copy
%endif
    cmp di, U(literal_buffer)+FILE_CAPACITY
    ja .bad_string
    xor al, al
    stosb
    mov ax, di
    sub ax, U(literal_buffer)
    mov [U(literal_used)], ax
    pop dx
    pop di
%ifdef CF_COMMAND_OVERLAYS
    clc
    ret
%endif
.emit_address:
    mov al, 0xbe                ; mov si, literal_buffer
    stosb
    mov ax, dx
    add ax, W(worker_literals)-U(literal_buffer)
    stosw
    clc
    ret
.argument:
%ifdef CF_COMMAND_OVERLAYS
    push si
    call cc_string_macro
    jc .not_macro
    pop ax
    jmp .emit_address
.not_macro:
    pop si
%endif
    cmp byte [U(cc_has_args)], 0
    je .bad
%ifdef CF_EXTENDED_IO
    mov bx, U(token_address)
    call cc_token
    jnc .address
%endif
    mov bx, U(token_argv)
    call cc_token
    jc .bad
    jmp cc_argv_pointer
%ifdef CF_EXTENDED_IO
.address:
    mov bx, U(token_argv)
    call cc_token
    jc .bad
    call cc_argv_pointer
    jc .bad
    call cc_argv_subscript
    jc .bad
    mov bx, U(cc_argv_address_code)
    mov cx, cc_argv_address_end-cc_argv_address_code
    jmp cc_emit_template
%endif
.bad_string:
    pop di
    pop di
.bad:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_literal equ cc_string_arg.decode
%endif
cc_emit_string_address equ cc_string_arg.emit_address

; Parse argv[expression]. Unused and out-of-range entries point at a NUL.
cc_argv_pointer:
    mov bx, U(token_lbracket)
    call cc_token
    jc .invalid
    push si
    call cc_number
    jc .indexed
    cmp ax, EXEC_ARG_COUNT
    jae .indexed
    push ax
    mov bx, U(token_rbracket)
    call cc_token
    pop dx
    jc .indexed
    add sp, 2
    call cc_room
    jc .invalid
    mov ax, 0x368b              ; mov si, [argv entry]
    stosw
    mov ax, dx
    shl ax, 1
    add ax, W(worker_argv)
    stosw
    clc
    ret
.indexed:
    pop si
    call cc_expression
    jc .invalid
    mov bx, U(token_rbracket)
    call cc_token
    jc .invalid
    mov bx, U(cc_argv_index_code)
    mov cx, cc_argv_index_end-cc_argv_index_code
    jmp cc_emit_template

.invalid:
    stc
    ret

cc_argv_index_code:
    cmp ax, EXEC_ARG_COUNT
    jae .empty
    shl ax, 1
    xchg ax, bx
    mov si, [bx+W(worker_argv)]
    jmp short .done
.empty:
    mov si, W(worker_empty)
.done:
cc_argv_index_end:

cc_argv_character:
    call cc_argv_pointer
    jc cc_argv_character_error
%ifdef CF_EXTENDED_IO
    call cc_argv_subscript
    jc cc_argv_character_error
    jmp cc_argv_char_emit
cc_argv_subscript:
%endif
    mov bx, U(token_lbracket)
    call cc_token
    jc cc_argv_character_error
    call cc_room
    jc cc_argv_character_error
    mov al, 0x56               ; push si
    stosb
    call cc_expression
    jc cc_argv_character_error
    mov bx, U(token_rbracket)
    call cc_token
%ifdef CF_EXTENDED_IO
    ret
cc_argv_char_emit:
%else
    jc cc_argv_character_error
%endif
    mov bx, U(cc_argv_byte_code)
    mov cx, cc_argv_byte_end-cc_argv_byte_code
    jmp cc_emit_template

cc_argv_character_error:
    stc
    ret

cc_argv_byte_code:
    pop si
    mov cx, ax
    xor ax, ax
    test cx, cx
    js .done
    jcxz .byte
.next:
    cmp byte [si], 0
    je .done
    inc si
    loop .next
.byte:
    mov al, [si]
.done:
cc_argv_byte_end:

%ifdef CF_EXTENDED_IO
; Return an argument suffix. Stop at the argument's terminator even
; when the subscript is too large, and use an empty string if negative.
cc_argv_address_code:
    pop si
    mov cx, ax
    test cx, cx
    js .empty
    jcxz .done
.next:
    cmp byte [si], 0
    je .done
    inc si
    loop .next
    jmp short .done
.empty:
    mov si, W(worker_empty)
.done:
cc_argv_address_end:
%endif

; Copy position-independent code at BX with length CX.
cc_emit_template:
    mov ax, U(literal_buffer)
    sub ax, cx
    cmp di, ax
    ja .invalid
    push si
    mov si, bx
    rep movsb
    pop si
    clc
    ret
.invalid:
    stc
    ret

cc_call_native:
    call cc_room
    jc cc_emit_template.invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, CC_DECIMAL_TARGET
    jae cc_call_shared
%endif
    push ax
    mov al, 0xe8               ; call rel16
    stosb
    pop ax
    add ax, U(executable)-W(worker_text)-2
    sub ax, di
    stosw
    clc
    ret

cc_escape:
    lodsb
%ifdef CF_EXTENDED_IO
    cmp al, 'x'
    je .hex
    sub al, '0'
    cmp al, 7
    jbe .octal
    add al, '0'
%endif
    push bx
    mov bx, U(cc_escape_names)
.name:
    cmp byte [bx], 0
    je .bad_name
    cmp al, [bx]
    je .named
    add bx, 2
    jmp .name
.named:
    mov al, [bx+1]
    pop bx
    clc
    ret
.bad_name:
    pop bx
    stc
    ret
%ifdef CF_EXTENDED_IO
.octal:
    push dx
    mov dl, al
    mov dh, 2
.octal_digit:
    mov al, [si]
    sub al, '0'
    cmp al, 7
    ja .numeric
    cmp dl, 31
    ja .bad_value
    shl dl, 3
    or dl, al
    inc si
    dec dh
    jnz .octal_digit
.numeric:
    mov al, dl
    pop dx
    clc
    ret
.hex:
    push dx
    xor dl, dl
    call .hex_digit
    jc .bad_value
.hex_accumulate:
    cmp dl, 15
    ja .bad_value
    shl dl, 4
    or dl, al
    inc si
    call .hex_digit
    jnc .hex_accumulate
    jmp .numeric
.bad_value:
    pop dx
    stc
    ret
.hex_digit:
    mov al, [si]
    sub al, '0'
    cmp al, 9
    jbe .digit
    mov al, [si]
    or al, 0x20
    sub al, 'a'
    cmp al, 5
    ja .no_digit
    add al, 10
.digit:
    clc
    ret
.no_digit:
    stc
    ret
%endif

cc_escape_names db 'b',8,'n',10,'r',13,'t',9,'"', '"',39,39,92,92
%ifdef CF_EXTENDED_IO
    db 'a',7,'f',12,'v',11,'?','?'
%else
    db '0',0
%endif
    db 0

cc_right_paren:
    mov bx, U(token_rparen)
cc_token:
    call skip_spaces
    push si
    push bx
.next:
    mov al, [bx]
    test al, al
    jz .yes
    cmp al, [si]
    jne .no
    inc si
    inc bx
    jmp .next
.yes:
    pop bx
    mov al, [bx]
    call cc_id_char
    jc .accept
    mov al, [si]
    call cc_id_char
    jnc .restore
.accept:
    pop ax
    clc
    ret
.no:
    pop bx
.restore:
    pop si
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_register_hint:
    mov bx, U(token_register)
    jmp cc_token
token_register db "register",0
token_auto db "auto",0
token_signed db "signed",0
token_const db "const",0

cc_type_qualifiers:
    call skip_spaces
    cmp word [si], 'co'
    jne .done
    mov bx, U(token_const)
    call cc_token
    jnc cc_type_qualifiers
.done:
    clc
    ret

cc_type_end:
    ; Recover the original position when the base type did not match.
    pop bx
    jnc cc_type_qualifiers
    mov si, bx
    ret

cc_declarator_star:
    mov bx, U(token_star)
    call cc_token
    jnc cc_type_qualifiers
    ret
%endif

cc_integer_type:
%ifdef CF_COMMAND_OVERLAYS
    push si
    call cc_type_qualifiers
    call .word
    jmp cc_type_end
.word:
%endif
    mov bx, U(token_int)
    call cc_token
    jnc .done
    mov bx, U(token_off_t)
%ifdef CF_COMMAND_OVERLAYS
    call cc_token
    jnc .done
    mov bx, U(token_ssize_t)
    call cc_token
    jnc .done
    mov bx, U(token_size_t)
    call cc_token
    jnc .done
    mov bx, U(token_pid_t)
    call cc_token
    jnc .done
    mov bx, U(token_short)
    call cc_token
    jnc .optional_int
    mov bx, U(token_signed)
    call cc_token
    jc .enum
    call cc_type_qualifiers
    mov bx, U(token_short)
    call cc_token
.optional_int:
    call cc_type_qualifiers
    mov bx, U(token_int)
    call cc_token
    clc
%else
    jmp cc_token
%endif
.done:
    ret
%ifdef CF_COMMAND_OVERLAYS
.enum:
    push si
    mov bx, U(token_enum)
    call cc_token
    jc .alias
    call cc_find_enum_tag
    jc .alias
    pop ax
    ret
.alias:
    pop si
    jmp cc_alias_type
%endif

cc_number:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, U(cc_stream_constants)
    call cc_find_packed_token
    jnc .done
%endif
    mov bx, U(cc_predefined_ints)
    call cc_find_packed_token
    jnc .done
    call skip_spaces
    xor bp, bp
    cmp byte [si], '-'
    jne .first
    inc si
    inc bp
    call skip_spaces
.first:
    mov bl, [si]
    sub bl, '0'
    cmp bl, 9
    ja .macro
    mov cx, 10
    test bl, bl
    jnz .digits
    mov cx, 8
    mov bl, [si+1]
    or bl, 0x20
    cmp bl, 'x'
    jne .digits
    add si, 2
    mov cx, 16
.digits:
    push si
    xor ax, ax
.digit:
    mov bl, [si]
    sub bl, '0'
    cmp bl, 9
    jbe .range
    cmp cl, 16
    jne .end
    mov bl, [si]
    or bl, 0x20
    sub bl, 'a'-10
    cmp bl, 10
    jb .end
.range:
    cmp bl, cl
    jae .end
    xor bh, bh
    mul cx
    test dx, dx
    jnz .overflow
    add ax, bx
    jc .overflow
    inc si
    jmp .digit
.end:
    pop bx
    cmp si, bx
    je .bad
.sign:
    test bp, bp
    jz .done
    neg ax
.done:
    clc
    ret
.overflow:
    pop bx
    jmp .bad
.macro:
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_enum_value
    jnc .sign
%endif
    call cc_macro_identifier
    jc .bad
    call cc_lookup_macro
    jc .bad
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [bx+CC_MACRO_KIND], CC_MACRO_EXPRESSION
    je .expression
    cmp byte [bx+CC_MACRO_KIND], 0
    jne .bad
%endif
    mov ax, [bx+CC_MACRO_VALUE]
    jmp .sign
%ifdef CF_COMMAND_OVERLAYS
.expression:
    push si
    push bp
    push di
    mov si, [bx+CC_MACRO_VALUE]
    xor cl, cl
    mov ch, [U(cc_pp_skip_value)]
    mov di, U(cc_pp_binary)
    call cc_pp_descend
    jc .expression_done
    call cc_pp_end
.expression_done:
    pop di
    pop bp
    pop si
    jc .bad
    jmp .sign
%endif
.bad:
    stc
    ret

; Packed tables store each token alongside its word value.
cc_find_packed_token:
%ifdef CF_COMMAND_OVERLAYS
    push dx
    mov dx, 2
    call cc_find_token_stride
    pop dx
    ret

; BX points to the matched entry if a fixed-signature parser needs it.
cc_find_builtin:
    push dx
    mov dx, 3
    call cc_find_token_stride
    pop dx
    jc .done
    cmp byte [bx+2], 0
    je .direct
    mov ax, U(cc_fixed_arguments)
.direct:
    clc
.done:
    ret
cc_find_token_stride:
%endif
.next:
    cmp byte [bx], 0
    je .missing
    call cc_token
    pushf
.skip:
    mov al, [bx]
    inc bx
    test al, al
    jnz .skip
    popf
    jnc .found
%ifdef CF_COMMAND_OVERLAYS
    add bx, dx
%else
    add bx, 2
%endif
    jmp .next
.missing:
    stc
    ret
.found:
    mov ax, [bx]
    ret

literal_used dw 0
token_include db "#include",0
cc_predefined_ints:
    cc_table_entry "EXIT_SUCCESS", 0
    cc_table_entry "EXIT_FAILURE", 1
%ifdef CF_COMMAND_OVERLAYS
    cc_table_entry "NULL", 0
%endif
    cc_table_entry "EOF", -1
    cc_table_entry "O_RDONLY", 0
    cc_table_entry "O_WRONLY", O_WRONLY
    cc_table_entry "O_RDWR", O_RDWR
    cc_table_entry "O_APPEND", O_APPEND
    cc_table_entry "O_CREAT", O_CREAT
    cc_table_entry "O_TRUNC", O_TRUNC
    cc_table_entry "O_EXCL", O_EXCL
    cc_table_entry "STDIN_FILENO", 0
    cc_table_entry "STDOUT_FILENO", 1
    cc_table_entry "STDERR_FILENO", 2
    cc_table_entry "TIOCGWINSZ", TIOCGWINSZ
    cc_table_entry "SEEK_SET", SEEK_SET
    cc_table_entry "SEEK_CUR", SEEK_CUR
    cc_table_entry "SEEK_END", SEEK_END
%ifdef CF_EXTENDED_IO
    cc_table_entry "S_IFMT", ST_TYPE_MASK
    cc_table_entry "S_IFIFO", ST_TYPE_FIFO
    cc_table_entry "S_IFCHR", ST_TYPE_CHAR
    cc_table_entry "S_IFDIR", ST_TYPE_DIR
    cc_table_entry "S_IFREG", ST_TYPE_FILE
%endif
%ifdef CF_COMMAND_OVERLAYS
    cc_table_entry "DT_CHR", DIR_TYPE_CHR
    cc_table_entry "DT_DIR", DIR_TYPE_DIR
    cc_table_entry "DT_REG", DIR_TYPE_REG
    cc_table_entry "WNOHANG", 1
    cc_table_entry "VGA_ENTER", VGA_ENTER
    cc_table_entry "VGA_LEAVE", VGA_LEAVE
    cc_table_entry "VGA_PALETTE", VGA_PALETTE
    cc_table_entry "VGA_WRITE", VGA_WRITE
    cc_table_entry "VGA_PRESENT", VGA_PRESENT
    cc_table_entry "VGA_TEXT", VGA_TEXT
    cc_table_entry "VGA_MOUSE_OPEN", VGA_MOUSE_OPEN
    cc_table_entry "VGA_MOUSE_HIDE", VGA_MOUSE_HIDE
    cc_table_entry "VGA_MOUSE_READ", VGA_MOUSE_READ
    cc_table_entry "VGA_KEY", VGA_KEY
    cc_table_entry "VGA_WIDTH", VGA_WIDTH
    cc_table_entry "VGA_HEIGHT", VGA_HEIGHT
%endif
%ifdef CF_NATIVE_SOCKETS
    cc_table_entry "AF_INET", 2
    cc_table_entry "SOCK_STREAM", 1
    cc_table_entry "SOCK_DGRAM", 2
    cc_table_entry "IPPROTO_TCP", 6
    cc_table_entry "IPPROTO_UDP", 17
    cc_table_entry "MSG_DONTWAIT", 0x80
%endif
%ifdef CF_COMMAND_OVERLAYS
    cc_table_entry "POLLIN", POLLIN
    cc_table_entry "POLLOUT", POLLOUT
    cc_table_entry "POLLERR", POLLERR
    cc_table_entry "POLLHUP", POLLHUP
    cc_table_entry "POLLNVAL", POLLNVAL
%endif
%ifdef CF_NATIVE_SOCKETS
    cc_table_entry "SHUT_RD", SHUT_RD
    cc_table_entry "SHUT_WR", SHUT_WR
    cc_table_entry "SHUT_RDWR", SHUT_RDWR
%endif
    db 0
%ifdef CF_COMMAND_OVERLAYS
token_FILE db "FILE",0
%endif
cc_headers:
    db "stdio.h>",0,"stdlib.h>",0,"sys/types.h>",0,"string.h>",0
    db "unistd.h>",0,"fcntl.h>",0,"sys/ioctl.h>",0
%ifdef CF_EXTENDED_IO
    db "sys/stat.h>",0
%endif
%ifdef CF_COMMAND_OVERLAYS
    db "ctype.h>",0,"sys/dirent.h>",0,"sys/time.h>",0,"sys/wait.h>",0
    db "sys/vga.h>",0,"sys/cdefs.h>",0,"sys/npx.h>",0
%endif
%ifdef CF_NATIVE_SOCKETS
    db "netdb.h>",0,"sys/socket.h>",0,"netinet/in.h>",0
%endif
%ifdef CF_COMMAND_OVERLAYS
    db "poll.h>",0
%endif
    db 0
%ifdef CF_EXTENDED_IO
%endif
%ifdef CF_COMMAND_OVERLAYS
%endif
%ifdef CF_NATIVE_SOCKETS
%endif

%include "cc-functions.inc"
%include "cc-array.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "cc-pointer.inc"
%endif
token_int db "int",0
token_off_t db "off_t",0
%ifdef CF_COMMAND_OVERLAYS
token_ssize_t db "ssize_t",0
token_size_t db "size_t",0
token_pid_t db "pid_t",0
token_short db "short",0
%endif
token_char db "char",0
%ifdef CF_COMMAND_OVERLAYS
token_unsigned db "unsigned",0
%endif
%ifdef CF_COMMAND_OVERLAYS
token_argc times CC_IDENT_BYTES db 0
token_argv times CC_IDENT_BYTES db 0
%else
token_argc db "argc",0
token_argv db "argv",0
%endif
token_star db "*",0
token_comma db ",",0
token_lbracket db "[",0
token_rbracket db "]",0
cc_has_args db 0
%ifdef CF_COMMAND_OVERLAYS
cc_main_seen db 0
%endif
token_main db "main",0
token_void db "void",0
token_lparen db "(",0
token_rparen db ")",0
token_open db "{",0
token_close db "}",0
%ifndef CF_COMMAND_OVERLAYS
token_puts db "puts",0
token_putchar db "putchar",0
token_sleep db "sleep",0
token_fputs db "fputs",0
%endif
token_return db "return",0
token_semi db ";",0
token_quote db '"',0
%ifndef CF_COMMAND_OVERLAYS
token_getchar db "getchar",0
token_getpid db "getpid",0
token_getppid db "getppid",0
token_getuid db "getuid",0
token_getgid db "getgid",0
token_sync db "sync",0
cc_nullary_table:
    dw U(token_getchar), W(lib_getchar)
    dw U(token_getpid), WX(lib_getpid)
    dw U(token_getppid), WX(lib_getppid)
    dw U(token_getuid), WX(lib_getuid)
    dw U(token_getgid), WX(lib_getgid)
    dw U(token_sync), WX(lib_sync)
    dw 0
token_atoi db "atoi",0
token_strlen db "strlen",0
token_strcmp db "strcmp",0
%endif
%ifndef CF_COMMAND_OVERLAYS
token_stdout db "stdout",0
%endif
%include "cc-messages.inc"
compiled db "cc: a.out: ",0

%include "cc-expression.inc"
%include "cc-fd.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "cc-printf.inc"
%include "cc-getopt.inc"
%endif

%include "cc-control.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "cc-global.inc"
%include "cc-enum.inc"
%endif

%include "cc-source.inc"
