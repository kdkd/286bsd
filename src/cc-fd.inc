cc_find_fd_call:
    mov bx, U(cc_fd_calls)
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_builtin
    jnc .done
    mov ax, [si]
    cmp al, 'f'
    je .library
    cmp ax, 'is'
    je .library
    cmp ax, 'to'
    je .library
    cmp al, 'l'
    je .library
    cmp al, 'g'
    jne .missing
.library:
    call cc_load_library
    jc .done
    jmp cc_find_library_call
.missing:
    stc
.done:
    ret
%else
    jmp cc_find_packed_token
%endif

cc_find_token:
.next:
    mov dx, [bx]
    test dx, dx
    jz .missing
    push bx
    mov bx, dx
    call cc_token
    pop bx
    jnc .found
    add bx, 4
    jmp .next
.found:
    mov ax, [bx+2]
    ret
.missing:
    stc
    ret

cc_open_expression:
    mov ax, WX(lib_open)
    push ax
%ifdef CF_COMMAND_OVERLAYS
    call cc_fd_begin_pointer
    jc cc_open_error
    call cc_fd_next_number
%else
    call cc_left_paren
    jc cc_open_error
    call cc_fd_pointer_arg
    jc cc_open_error
    call cc_comma
    jc cc_open_error
    call cc_fd_number_arg
%endif
    jc cc_open_error
    call cc_comma
    jc cc_fd_finish
    ; Mode is evaluated for side effects. The filesystem uses account
    ; ownership and has no per-file permission bits.
    call cc_expression
    jc cc_open_error
    jmp cc_fd_finish

%ifndef CF_COMMAND_OVERLAYS
cc_read_expression:
    mov ax, WX(lib_read)
    jmp cc_fd_io
cc_write_expression:
    mov ax, WX(lib_write)
cc_fd_io:
    push ax
    call cc_fd_begin_number
    jc cc_open_error
    call cc_fd_next_pointer
    jc cc_open_error
    call cc_fd_next_number
    jc cc_open_error
    jmp cc_fd_finish
%endif

cc_open_error:
    pop ax
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_stream_constants:
    cc_table_entry "stdin", 1
    cc_table_entry "stdout", 2
    cc_table_entry "stderr", 3
    db 0

cc_execl_expression:
    call cc_fd_begin_pointer
    jc .invalid
    push byte 0
.argument:
    call cc_comma
    jc .bad
    push si
    call cc_number
    pop dx
    jnc .terminator
    mov si, dx
    call cc_fd_pointer_arg
    jc .bad
    pop ax
    inc ax
    cmp ax, EXEC_ARG_COUNT
    ja .invalid
    push ax
    jmp .argument
.terminator:
    test ax, ax
    jnz .bad
    call cc_right_paren
    pop cx
    jc .invalid
    test cx, cx
    jz .invalid
    cmp di, U(literal_buffer)-13
    ja .invalid
    mov ax, 0xe289              ; mov dx, sp
    stosw
    mov al, 0xb9                ; mov cx, argument count
    stosb
    mov ax, cx
    stosw
    mov ax, 0xc483              ; add sp, argv bytes plus the path word
    stosw
    mov ax, cx
    inc ax
    shl ax, 1
    stosb
    mov al, 0xb8                ; mov ax, SYS_EXECL
    stosb
    mov ax, SYS_EXECL
    stosw
    mov ax, 0x80cd
    stosw
    clc
    ret
.bad:
    pop ax
.invalid:
    stc
    ret

cc_execvp_expression:
    push word U(cc_execvp_code)
    jmp cc_execv_expression.arguments

cc_execv_expression:
    push word U(cc_execv_code)
.arguments:
    call cc_fd_begin_pointer
    jc cc_execv_error
    call cc_comma
    jc cc_execv_error
    cmp byte [U(cc_has_args)], 0
    je .vector
    push si
    cc_match_token token_argv
    jc .pointer
    call skip_spaces
    cmp byte [si], ')'
    je .original
    cmp byte [si], '+'
    jne .pointer
    pop ax
    inc si
    call cc_expression
    jc cc_execv_error
    call cc_room
    jc cc_execv_error
    mov ax, 0xe0d1              ; shl ax, 1
    stosw
    mov al, 0x05                ; add ax, argv base
    stosb
    mov ax, W(worker_argv)
    stosw
    mov al, 0x50                ; push ax
    stosb
    jmp cc_inline_call
.original:
    pop ax
    call cc_room
    jc cc_execv_error
    mov al, 0x68                ; push the argv vector address
    stosb
    mov ax, W(worker_argv)
    stosw
    jmp cc_inline_call
.pointer:
    pop si
.vector:
    call cc_fd_pointer_arg
    jc cc_execv_error
    jmp cc_inline_call

cc_execv_error:
    pop ax
    stc
    ret

cc_fdopen_code:
    db .end-.first
.first:
    call WORKER_LIBRARY_SELECTOR:WORKER_FDOPEN_ENTRY
.end:

cc_rtcget_code:
    db .end-.first
.first:
    pop dx
    rtc_read_retry SYS_RTCGET
.end:

cc_rtcset_code:
    db .end-.first
.first:
    pop dx
    sys SYS_SETCLOCK
.end:

cc_atinfo_code:
    db .end-.first
.first:
    pop cx
    pop dx
    pop bx
    sys SYS_ATINFO
.end:

; BX points to the builtin entry. Keep the target below the signature
; so either call emitter can finish the operation and pop it.
cc_fixed_arguments:
    push word [bx]
    xor cx, cx
    mov cl, [bx+2]
    shl cx, 1
    shr cl, 1
    mov bx, U(token_lparen)
    jmp .delimiter
.next:
    shr cl, 1
    push cx
    jc .pointer
    call cc_fd_number_arg
    jmp .argument_done
.pointer:
    call cc_fd_pointer_arg
.argument_done:
    jc .fail
    pop cx
    mov bx, U(token_comma)
    cmp cl, 1
    je .finish
.delimiter:
    push cx
    call cc_token
    jc .fail
    pop cx
    cmp cl, 1
    jne .next
.finish:
    test ch, ch
    jnz cc_inline_call
    jmp cc_fd_finish
.fail:
    pop cx
    jmp cc_fd_error

cc_inline_call:
    call cc_right_paren
    pop bx
    jc .done
    xor cx, cx
    mov cl, [bx]
    inc bx
    jmp cc_emit_template
.done:
    ret

cc_getdirentries_code:
    db .end-.first
.first:
    pop si
    pop cx
    pop dx
    pop bx
    sys SYS_GETDIRENTRIES
.end:

cc_vga_code:
    db .end-.first
.first:
    pop di
    pop si
    pop cx
    pop dx
    pop bx
    sys SYS_VGA
.end:

cc_getenv_code:
    db .end-.first
.first:
    pop dx
    sys SYS_GETENV
.end:

cc_sbrk_code:
    db .end-.first
.first:
    pop bx
    sys SYS_SBRK
.end:

%include "worker-memory.inc"

cc_strdup_code:
    db 5, 0x9a
    dw WORKER_STRDUP_ENTRY, WORKER_LIBRARY_SELECTOR

cc_strndup_code:
    db 5, 0x9a
    dw WORKER_STRNDUP_ENTRY, WORKER_LIBRARY_SELECTOR

cc_strchr_code:
    db .end-.first
.first:
    pop dx
    pop si
    worker_strchr
.end:

cc_strrchr_code:
    db .end-.first
.first:
    pop dx
    pop si
    worker_strrchr
.end:

cc_strstr_code:
    db 5, 0x9a
    dw WORKER_STRSTR_ENTRY, WORKER_LIBRARY_SELECTOR

cc_strlcpy_code:
    db 5, 0x9a
    dw WORKER_STRLCPY_ENTRY, WORKER_LIBRARY_SELECTOR

cc_strnlen_code:
    db 5, 0x9a
    dw WORKER_STRNLEN_ENTRY, WORKER_LIBRARY_SELECTOR

cc_logwrite_code:
    db .end-.first
.first:
    pop dx
    xor bx, bx
    sys SYS_LOGGER
.end:

cc_chmod_code:
    db .end-.first
.first:
    pop bx
    pop dx
    mov cx, SPOOL_EXEC_MODE
    sys SYS_SPOOL_DIRECTORY
.end:

cc_rename_code:
    db .end-.first
.first:
    pop si
    pop dx
    sys SYS_RENAME
.end:

cc_execv_code:
    db .end-.first
.first:
    pop dx
    pop si
    sys SYS_EXECV
.end:

cc_execvp_code:
    db .end-.first
.first:
    pop dx
    pop si
    sys SYS_EXECVP
.end:

; Store the low word and return the processor's signed overflow flag.
%macro cc_checked_template 3-4
%1:
    db %%end-%%first
%%first:
    pop si
    pop dx
    pop ax
%if %0 = 3
    %2 %3
%else
    %2 %3, %4
%endif
    mov [si], ax
    mov ax, 0
    jno %%end
    inc ax
%%end:
%endmacro
cc_checked_template cc_checked_add_code, add, ax, dx
cc_checked_template cc_checked_sub_code, sub, ax, dx
cc_checked_template cc_checked_mul_code, imul, dx
%unmacro cc_checked_template 3-4

cc_dup_code:
    db .end-.first
.first:
    pop bx
    sys SYS_DUP
.end:

cc_dup2_code:
    db .end-.first
.first:
    pop dx
    pop bx
    sys SYS_DUP2
.end:

cc_fork_code:
    db .end-.first
.first:
    sys SYS_FORK
.end:

cc_waitpid_code:
    db .end-.first
.first:
    pop cx
    pop dx
    pop bx
    sys SYS_WAITPID
.end:

cc_pipe_code:
    db .end-.first
.first:
    pop dx
    sys SYS_PIPE
.end:

cc_strcpy_code:
    db .end-.first
.first:
    pop si
    pop di
    worker_strcpy
.end:

cc_strcat_code:
    db .end-.first
.first:
    pop si
    pop di
    worker_strcat
.end:

cc_strncpy_code:
    db .end-.first
.first:
    pop cx
    pop si
    pop di
    worker_strncpy
.end:

cc_strncat_code:
    db .end-.first
.first:
    pop bx
    pop si
    pop di
    worker_strncat
.end:

cc_memcpy_code:
    db .end-.first
.first:
    pop cx
    pop si
    pop di
    worker_memcpy
.end:

cc_memmove_code:
    db .end-.first
.first:
    pop cx
    pop si
    pop di
    worker_memmove
.end:

cc_bcopy_code:
    db .end-.first
.first:
    pop cx
    pop di
    pop si
    worker_memmove
.end:

cc_memset_code:
    db .end-.first
.first:
    pop cx
    pop ax
    pop di
    worker_memset
.end:

cc_bzero_code:
    db .end-.first
.first:
    pop cx
    pop di
    xor ax, ax
    worker_memset
.end:

cc_memchr_code:
    db 5, 0x9a
    dw WORKER_MEMCHR_ENTRY, WORKER_LIBRARY_SELECTOR

cc_memcmp_code:
    db .end-.first
.first:
    pop cx
    pop di
    pop si
    worker_memcmp
.end:
%endif

%ifdef CF_COMMAND_OVERLAYS
%include "cc-socket.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
cc_ioctl_expression:
    mov ax, WX(lib_ioctl)
    push ax
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_fd_finish

cc_lseek_expression:
    mov ax, WX(lib_lseek)
    push ax
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_fd_finish_number

cc_ftruncate_expression:
    mov ax, WX(lib_ftruncate)
    push ax
    call cc_fd_begin_number
    jc cc_fd_error
cc_fd_finish_number:
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_fd_finish

%ifdef CF_EXTENDED_IO
cc_strncmp_expression:
    mov ax, WX(lib_strncmp)
    push ax
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_pointer
    jnc short .have_pointer
    jmp near cc_fd_error
.have_pointer:
    jmp cc_fd_finish_number

cc_unlink_expression:
    mov ax, WX(lib_unlink)
    jmp cc_path_operation

cc_rmdir_expression:
    mov ax, WX(lib_rmdir)
    jmp cc_path_operation

cc_chdir_expression:
    mov ax, WX(lib_chdir)
cc_path_operation:
    push ax
    call cc_fd_begin_pointer
    jc cc_fd_error
    jmp cc_fd_finish

cc_mkdir_expression:
    mov ax, WX(lib_mkdir)
    jmp cc_path_number_operation

cc_getcwd_expression:
    mov ax, WX(lib_getcwd)
cc_path_number_operation:
    push ax
    call cc_fd_begin_pointer
    jc cc_fd_error
    jmp cc_fd_finish_number

cc_stat_expression:
    mov ax, WX(lib_stat)
    push ax
    call cc_fd_begin_pointer
    jc cc_fd_error
    jmp cc_fd_finish_pointer

cc_fstat_expression:
    mov ax, WX(lib_fstat)
    push ax
    call cc_fd_begin_number
    jc cc_fd_error
cc_fd_finish_pointer:
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_fd_finish
%endif
%endif

%ifdef CF_EXTENDED_IO
cc_fd_begin_pointer:
    mov bx, U(token_lparen)
    jmp short cc_fd_pointer_delimiter
%endif

cc_fd_begin_number:
    mov bx, U(token_lparen)
    jmp short cc_fd_number_delimiter

cc_fd_next_pointer:
    mov bx, U(token_comma)
cc_fd_pointer_delimiter:
    call cc_token
    jc cc_fd_arg_error
    jmp cc_fd_pointer_arg

cc_fd_next_number:
    mov bx, U(token_comma)
cc_fd_number_delimiter:
    call cc_token
    jc cc_fd_arg_error
    jmp cc_fd_number_arg
cc_fd_arg_error:
    ret

cc_fd_finish:
    call cc_right_paren
    pop ax
    jc cc_fd_arg_error
    jmp cc_call_native

cc_fd_error:
    pop ax
    jmp cc_call_error

cc_close_expression:
    mov ax, WX(lib_close)
    jmp cc_integer_function

cc_isatty_expression:
    mov ax, WX(lib_isatty)
    jmp cc_integer_function

cc_fd_number_arg:
    push di
    call cc_expression
    pop bx
    jc .done
    ; A single MOV AX,imm16 can become a 286 immediate push.
    lea ax, [bx+3]
    cmp ax, di
    jne .register
    cmp byte [bx], 0xb8
%ifdef CF_COMMAND_OVERLAYS
    jne .memory
%else
    jne .register
%endif
.push_immediate:
    mov al, [bx+1]
    cbw
    cmp ax, [bx+1]
    mov byte [bx], 0x68        ; push imm16
    jne .immediate
    mov byte [bx], 0x6a        ; push sign-extended imm8
    dec di
.immediate:
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.memory:
    cmp word [bx], 0x468b       ; mov ax, [bp+disp8]
    jne .register
.push_local:
    mov word [bx], 0x76ff      ; push word [bp+disp8]
    clc
    ret
%endif
.register:
    call cc_room
    jc .done
    mov al, 0x50               ; push ax
    stosb
.done:
    ret

; An argv entry, string literal, local array address or char pointer argument.
cc_fd_pointer_arg:
%ifdef CF_COMMAND_OVERLAYS
    push di
    call cc_pointer_value
    pop bx
    jc cc_push_pointer.done
cc_push_pointer:
    lea ax, [bx+3]
    cmp ax, di
    jne .register
    cmp byte [bx], 0xbe        ; mov si, imm16
    je cc_fd_number_arg.push_immediate
    cmp word [bx], 0x768b      ; mov si, [bp+disp8]
    je cc_fd_number_arg.push_local
.register:
    call cc_room
    jc .done
    mov al, 0x56               ; push si
    stosb
.done:
    ret

cc_pointer_value:
    call cc_pointer_has_choice
    jc cc_pointer_choice
    call cc_pointer_term
    jc .done
; A pointer term returns its element width in ZF. Preserve it through the
; integer operand so each offset uses the original pointer's element size.
.offset:
    pushf
    call skip_spaces
    mov al, [si]
    cmp al, '+'
    je .operator
    cmp al, '-'
    jne .finish
.operator:
    push ax
    call cc_room
    jc .bad_operator
    push di
    mov al, 0x56               ; push si
    stosb
    inc si
    call cc_term
    pop bx
    jc .bad_operator
    call cc_room
    jc .bad_operator
    call cc_rhs_immediate
    pop bx
    pop dx
    jnc .constant
    test dl, 0x40
    jnz .byte
    mov ax, 0xe0d1             ; shl ax, 1
    stosw
.byte:
    mov al, 0x5e               ; pop si
    stosb
    mov ax, 0xc601             ; add si, ax
    cmp bl, '+'
    je .emit
    mov ax, 0xc629             ; sub si, ax
.emit:
    stosw
.again:
    push dx
    popf
    jmp .offset
.constant:
    test dl, 0x40
    jnz .constant_bytes
    shl cx, 1
.constant_bytes:
    cmp bl, '-'
    jne .displacement
    neg cx
.displacement:
    jcxz .again
    mov al, cl
    cbw
    cmp ax, cx
    jne .word_displacement
    mov ax, 0x748d             ; lea si, [si+disp8]
    stosw
    mov al, cl
    stosb
    jmp .again
.word_displacement:
    mov ax, 0xb48d             ; lea si, [si+disp16]
    stosw
    mov ax, cx
    jmp .emit
.finish:
    popf
.done:
    ret
.bad_operator:
    add sp, 4
    stc
    ret

cc_pointer_term:
    call skip_spaces
    cmp byte [si], '('
    je cc_pointer_parenthesized
%endif
    push si
    call cc_string_arg
    jnc .string
    pop si
%ifdef CF_COMMAND_OVERLAYS
    mov bx, U(cc_stream_constants)
    call cc_find_packed_token
    jnc .stream_constant
    push si
    call cc_number
    pop bx
    jnc .number
    mov si, bx
    call cc_defined_call
    jc .builtin_pointer
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_RET_POINTER
    jz short .bad
    jmp .call_pointer
.builtin_pointer:
    mov bx, U(cc_pointer_calls)
    call cc_find_builtin
    jnc .library_function
%endif
    cc_match_token token_address
    jnc .indexed
%ifdef CF_COMMAND_OVERLAYS
    push si
    call cc_identifier
    jc .local_pointer
    call cc_find_function
    jc .local_pointer
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_RET_POINTER
    jz .local_pointer
    pop ax
.call_pointer:
    xor dx, dx
    mov dl, [bx+CC_FUNC_WORDS]
    push dx
    call cc_user_call.invoke
    pop dx
    jmp .typed_result
.result_pointer:
    mov dx, 0
.typed_result:
    jc .bad
    call cc_room
    jc .bad
    mov ax, 0xc689             ; mov si, ax
    stosw
    test dl, CC_FUNC_WORD_RETURN
    ret
.local_pointer:
    pop si
%endif
    call cc_fd_object_name
    jnc short .have_object
    jmp near .bad
.have_object:
    call cc_room
    jc .bad
%ifdef CF_COMMAND_OVERLAYS
    cmp dx, 2
    jne .local_object
    call cc_getopt_load_argument
    jmp .byte_pointer
.local_object:
    test dx, dx
    jnz cc_pointer_operand
    test byte ARRAY_TYPE(bx), CC_ARRAY_POINTER
    jz .array_base
    call cc_at_subscript
    je .array_pointer
.array_base:
    mov dx, ARRAY_OFFSET(bx)
    jmp .constant_index
%else
    mov ax, 0xb68d             ; lea si, [bp+disp16]
    jmp .address
%endif
%ifdef CF_COMMAND_OVERLAYS
.array_pointer:
    call cc_array_read
    jmp .result_pointer
.library_function:
    call ax
    jmp .result_pointer
.bad:
    stc
    ret
%endif
.indexed:
%ifdef CF_COMMAND_OVERLAYS
    call cc_identifier
    jc .bad
    call cc_room
    jc .bad
    call cc_lookup
    jc .array_address
    call cc_pointer_symbol
    jnz cc_pointer_index
    push ax
    mov ax, 0x768d             ; lea si, [bp+disp8]
    stosw
    pop ax
    stosb
    call cc_byte_symbol
    jnz .byte_pointer
    test ax, ax                ; A word slot always has nonzero displacement.
    ret
.array_address:
    call cc_find_array
    jne .global_address
%else
    call cc_fd_object_name
    jc .bad
%endif
    call cc_array_index
    jc .bad
    call cc_room
    jc .bad
%ifdef CF_COMMAND_OVERLAYS
    test dx, dx
    jz .dynamic_index
.constant_index:
    test dx, dx
    js .stack_index
    mov al, 0xbe               ; mov si, absolute address
    stosb
    jmp .emit_index
.stack_index:
    mov ax, 0xb68d             ; lea si, [bp+disp16]
    stosw
    jmp .emit_index
.dynamic_index:
    mov ax, 0xc689             ; mov si, ax
    stosw
    mov dx, ARRAY_OFFSET(bx)
    mov ax, 0xb28d             ; lea si, [bp+si+disp16]
    test dx, dx
    js .indexed_lea
    mov ah, 0xb4               ; lea si, [si+disp16]
.indexed_lea:
    stosw
.emit_index:
    mov ax, dx
    stosw
.array_width:
    test byte ARRAY_TYPE(bx), 1
    ret
.global_address:
    call cc_global_record
    jc .bad
    mov dx, ax
    jmp .constant_index
%else
    mov ax, 0xc689             ; mov si, ax
    stosw
    mov ax, 0xb28d             ; lea si, [bp+si+disp16]
.address:
    stosw
    call cc_array_displacement
    jmp .push
%endif
.string:
    add sp, 2
.push:
%ifdef CF_COMMAND_OVERLAYS
.byte_pointer:
    cmp al, al                 ; ZF indicates a byte-sized element.
%else
    call cc_room
    jc .bad
    mov al, 0x56               ; push si
    stosb
%endif
    ret
%ifdef CF_COMMAND_OVERLAYS
.number:
    test ax, ax
    jnz .bad
    call cc_room
    jc .bad
    mov ax, 0xf631             ; xor si, si
    stosw
    jmp .byte_pointer
.stream_constant:
    call cc_room
    jc .bad
    push ax
    mov al, 0xbe               ; mov si, opaque stream handle
    stosb
    pop ax
    stosw
    jmp .byte_pointer
%else
.bad:
    stc
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
cc_pointer_parenthesized:
    inc si
    call cc_cast_type
    jc .group
    test dl, 4
    jnz cc_pointer_cast_operand
    stc
    ret
.group:
    call cc_pointer_value
    jc .done
    pushf
    call cc_right_paren
    pop ax
    jc .bad
    push ax
    popf
.done:
    ret
.bad:
    stc
    ret
; A pointer cast keeps the address and changes its element width.
cc_pointer_cast_operand:
    push dx
    call cc_pointer_term
    pop dx
    jc .done
    test dl, 2
.done:
    ret
%endif

cc_fd_object_name:
    call cc_identifier
    jc .done
    call cc_array_symbol
    je .array
%ifdef CF_COMMAND_OVERLAYS
    call cc_lookup
    jc .library_pointer
    call cc_pointer_symbol
    jz .bad
    mov dx, 1
    clc
    ret
.library_pointer:
    call cc_find_file_array
    je .array
    call cc_find_global
    jc .done
    call cc_getopt_pointer
    jne .bad
    mov dx, 2
    clc
    ret
.bad:
%endif
    stc
    ret
.array:
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
%endif
.done:
    ret

token_address db "&",0
%ifdef CF_EXTENDED_IO
%endif
%ifdef CF_COMMAND_OVERLAYS
%endif
cc_fd_calls:
    cc_builtin_special "open", U(cc_open_expression)
    cc_builtin_native "read", lib_read, CC_ARGS_NPN, cc_read_expression
    cc_builtin_native "write", lib_write, CC_ARGS_NPN, cc_write_expression
    cc_builtin_special "close", U(cc_close_expression)
    cc_builtin_special "isatty", U(cc_isatty_expression)
    cc_builtin_native "ioctl", lib_ioctl, CC_ARGS_NNP, cc_ioctl_expression
    cc_builtin_native "lseek", lib_lseek, CC_ARGS_NNN, cc_lseek_expression
    cc_builtin_native "ftruncate", lib_ftruncate, CC_ARGS_NN, cc_ftruncate_expression
%ifdef CF_EXTENDED_IO
    cc_builtin_native "chdir", lib_chdir, CC_ARGS_P, cc_chdir_expression
    cc_builtin_native "getcwd", lib_getcwd, CC_ARGS_PN, cc_getcwd_expression
    cc_builtin_native "stat", lib_stat, CC_ARGS_PP, cc_stat_expression
    cc_builtin_native "fstat", lib_fstat, CC_ARGS_NP, cc_fstat_expression
    cc_builtin_native "unlink", lib_unlink, CC_ARGS_P, cc_unlink_expression
    cc_builtin_native "mkdir", lib_mkdir, CC_ARGS_PN, cc_mkdir_expression
    cc_builtin_native "rmdir", lib_rmdir, CC_ARGS_P, cc_rmdir_expression
    cc_builtin_native "strncmp", lib_strncmp, CC_ARGS_PPN, cc_strncmp_expression
%endif
%ifdef CF_COMMAND_OVERLAYS
    cc_builtin_target "getpid", WX(lib_getpid), CC_ARGS_NONE
    cc_builtin_target "getppid", WX(lib_getppid), CC_ARGS_NONE
    cc_builtin_target "getuid", WX(lib_getuid), CC_ARGS_NONE
    cc_builtin_target "getgid", WX(lib_getgid), CC_ARGS_NONE
    cc_builtin_target "geteuid", WX(lib_getuid), CC_ARGS_NONE
    cc_builtin_target "getegid", WX(lib_getgid), CC_ARGS_NONE
    cc_builtin_target "sync", WX(lib_sync), CC_ARGS_NONE
    cc_builtin_target "getchar", W(lib_getchar), CC_ARGS_NONE
    cc_builtin_special "atoi", U(cc_factor.atoi)
    cc_builtin_special "strlen", U(cc_factor.strlen)
    cc_builtin_special "strcmp", U(cc_strcmp)
    cc_builtin_special "puts", U(cc_puts)
    cc_builtin_special "printf", U(cc_printf)
    cc_builtin_special "fprintf", U(cc_fprintf)
    cc_builtin_special "snprintf", U(cc_snprintf)
    cc_builtin_target "fputs", CC_FPUTS_TARGET, CC_ARGS_PP
    cc_builtin_special "putchar", U(cc_putchar_expression)
    cc_builtin_special "sleep", U(cc_sleep_expression)
    cc_builtin_target "fgetc", CC_FGETC_TARGET, CC_ARGS_P
    cc_builtin_target "getc", CC_FGETC_TARGET, CC_ARGS_P
    cc_builtin_target "ungetc", CC_UNGETC_TARGET, CC_ARGS_NP
    cc_builtin_target "rewind", CC_REWIND_TARGET, CC_ARGS_P
    cc_builtin_target "fclose", CC_FCLOSE_TARGET, CC_ARGS_P
    cc_builtin_target "fputc", CC_FPUTC_TARGET, CC_ARGS_NP
    cc_builtin_target "putc", CC_FPUTC_TARGET, CC_ARGS_NP
    cc_builtin_target "fread", CC_FREAD_TARGET, CC_ARGS_PNNP
    cc_builtin_target "fwrite", CC_FWRITE_TARGET, CC_ARGS_PNNP
    cc_builtin_target "feof", CC_FEOF_TARGET, CC_ARGS_P
    cc_builtin_target "ferror", CC_FERROR_TARGET, CC_ARGS_P
    cc_builtin_target "clearerr", CC_CLEARERR_TARGET, CC_ARGS_P
    cc_builtin_inline "logwrite", cc_logwrite_code, CC_ARGS_P
    cc_builtin_inline "chmod", cc_chmod_code, CC_ARGS_PN
    cc_builtin_inline "rename", cc_rename_code, CC_ARGS_PP
    cc_builtin_special "execl", U(cc_execl_expression)
    cc_builtin_special "execv", U(cc_execv_expression)
    cc_builtin_special "execvp", U(cc_execvp_expression)
    cc_builtin_inline "__builtin_add_overflow", cc_checked_add_code, CC_ARGS_NNP
    cc_builtin_inline "__builtin_sub_overflow", cc_checked_sub_code, CC_ARGS_NNP
    cc_builtin_inline "__builtin_mul_overflow", cc_checked_mul_code, CC_ARGS_NNP
    cc_builtin_inline "dup", cc_dup_code, CC_ARGS_N
    cc_builtin_inline "dup2", cc_dup2_code, CC_ARGS_NN
    cc_builtin_inline "fork", cc_fork_code, CC_ARGS_NONE
    cc_builtin_target "kill", W(lib_kill), CC_ARGS_NN
    cc_builtin_target "free", CC_FREE_TARGET, CC_ARGS_P
    cc_builtin_inline "waitpid", cc_waitpid_code, CC_ARGS_NPN
    cc_builtin_inline "pipe", cc_pipe_code, CC_ARGS_P
    cc_builtin_native "gettimeofday", lib_gettimeofday, CC_ARGS_PN, cc_gettimeofday_expression
    cc_builtin_inline "rtcget", cc_rtcget_code, CC_ARGS_P
    cc_builtin_inline "rtcset", cc_rtcset_code, CC_ARGS_P
    cc_builtin_inline "atinfo", cc_atinfo_code, CC_ARGS_NPN
    cc_builtin_inline "getdirentries", cc_getdirentries_code, CC_ARGS_NPNP
    cc_builtin_inline "vga", cc_vga_code, CC_ARGS_NPNNN
    cc_builtin_inline "memcmp", cc_memcmp_code, CC_ARGS_PPN
    cc_builtin_inline "bcmp", cc_memcmp_code, CC_ARGS_PPN
    cc_builtin_inline "bcopy", cc_bcopy_code, CC_ARGS_PPN
    cc_builtin_inline "bzero", cc_bzero_code, CC_ARGS_PN
    cc_builtin_inline "strlcpy", cc_strlcpy_code, CC_ARGS_PPN
    cc_builtin_inline "strnlen", cc_strnlen_code, CC_ARGS_PN
%endif
%ifdef CF_NATIVE_SOCKETS
    cc_builtin_inline "resolve", cc_resolve_code, CC_ARGS_PP
    cc_builtin_inline "socket", cc_socket_code, CC_ARGS_NNN
    cc_builtin_inline "bind", cc_bind_code, CC_ARGS_NPN
    cc_builtin_inline "sendto", cc_sendto_code, CC_ARGS_NPNNPN
    cc_builtin_inline "recvfrom", cc_recvfrom_code, CC_ARGS_NPNNPP
    cc_builtin_inline "connect", cc_connect_code, CC_ARGS_NPN
%endif
%ifdef CF_COMMAND_OVERLAYS
    cc_builtin_inline "poll", cc_poll_code, CC_ARGS_PNN
%endif
%ifdef CF_NATIVE_SOCKETS
    cc_builtin_inline "shutdown", cc_shutdown_code, CC_ARGS_NN
    cc_builtin_inline "listen", cc_listen_code, CC_ARGS_NN
    cc_builtin_inline "accept", cc_accept_code, CC_ARGS_NPP
%endif
%ifdef CF_COMMAND_OVERLAYS
; Scalar lookup can use either table. Pointer expressions start here.
cc_pointer_calls:
    cc_builtin_target "fgets", CC_FGETS_TARGET, CC_ARGS_PNP
    cc_builtin_target "fopen", CC_FOPEN_TARGET, CC_ARGS_PP
    cc_builtin_inline "fdopen", cc_fdopen_code, CC_ARGS_NP
    cc_builtin_target "malloc", CC_MALLOC_TARGET, CC_ARGS_N
    cc_builtin_target "calloc", CC_CALLOC_TARGET, CC_ARGS_NN
    cc_builtin_target "realloc", CC_REALLOC_TARGET, CC_ARGS_PN
    cc_builtin_inline "getenv", cc_getenv_code, CC_ARGS_P
    cc_builtin_inline "sbrk", cc_sbrk_code, CC_ARGS_N
    cc_builtin_inline "strchr", cc_strchr_code, CC_ARGS_PN
    cc_builtin_inline "strrchr", cc_strrchr_code, CC_ARGS_PN
    cc_builtin_inline "index", cc_strchr_code, CC_ARGS_PN
    cc_builtin_inline "rindex", cc_strrchr_code, CC_ARGS_PN
    cc_builtin_inline "strstr", cc_strstr_code, CC_ARGS_PP
    cc_builtin_inline "strcpy", cc_strcpy_code, CC_ARGS_PP
    cc_builtin_inline "strcat", cc_strcat_code, CC_ARGS_PP
    cc_builtin_inline "strncpy", cc_strncpy_code, CC_ARGS_PPN
    cc_builtin_inline "strncat", cc_strncat_code, CC_ARGS_PPN
    cc_builtin_inline "strdup", cc_strdup_code, CC_ARGS_P
    cc_builtin_inline "strndup", cc_strndup_code, CC_ARGS_PN
    cc_builtin_inline "memchr", cc_memchr_code, CC_ARGS_PNN
    cc_builtin_inline "memcpy", cc_memcpy_code, CC_ARGS_PPN
    cc_builtin_inline "memmove", cc_memmove_code, CC_ARGS_PPN
    cc_builtin_inline "memset", cc_memset_code, CC_ARGS_PNN
%endif
    db 0
