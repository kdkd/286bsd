cc_find_fd_call:
    mov bx, U(cc_fd_calls)
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_packed_token
    jnc .done
    mov bx, U(cc_pointer_calls)
    call cc_find_packed_token
    jnc .done
    mov ax, [si]
    cmp ax, 'is'
    je .library
    cmp ax, 'to'
    je .library
    cmp ax, 'ls'
    je .library
    cmp ax, 'ge'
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
    jz cc_call_error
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

cc_open_expression:
    mov ax, WX(lib_open)
    push ax
%ifdef CF_COMMAND_OVERLAYS
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_number
%else
    mov bx, U(token_lparen)
    call cc_token
    jc cc_fd_error
    call cc_fd_pointer_arg
    jc cc_fd_error
    mov bx, U(token_comma)
    call cc_token
    jc cc_fd_error
    call cc_fd_number_arg
%endif
    jc cc_fd_error
    mov bx, U(token_comma)
    call cc_token
    jc cc_fd_finish
    ; Mode is evaluated for side effects. The filesystem uses account
    ; ownership and has no per-file permission bits.
    call cc_expression
    jc cc_fd_error
    jmp cc_fd_finish

cc_read_expression:
    mov ax, WX(lib_read)
    jmp cc_fd_io
cc_write_expression:
    mov ax, WX(lib_write)
cc_fd_io:
    push ax
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_fd_finish

%ifdef CF_COMMAND_OVERLAYS
cc_fgetc_expression:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_call_error
    mov bx, U(token_stdin)
    call cc_token
    jc cc_call_error
    mov bx, U(token_rparen)
    call cc_token
    jc cc_call_error
    mov ax, W(lib_getchar)
    jmp cc_call_native

token_stdin db "stdin",0

cc_pipe_expression:
    push word U(cc_pipe_code)
    jmp cc_fd_inline_pointer

cc_getenv_expression:
    push word U(cc_getenv_code)
cc_fd_inline_pointer:
    call cc_fd_begin_pointer
    jc cc_fd_error
    jmp cc_inline_call

cc_fork_expression:
    push word U(cc_fork_code)
    mov bx, U(token_lparen)
    call cc_token
    jc cc_fd_error
    jmp cc_inline_call

cc_waitpid_expression:
    push word U(cc_waitpid_code)
cc_fd_inline_npn:
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_inline_call

cc_dup_expression:
    push word U(cc_dup_code)
    call cc_fd_begin_number
    jc cc_fd_error
    jmp cc_inline_call

cc_dup2_expression:
    push word U(cc_dup2_code)
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_inline_call

cc_checked_add:
    push word U(cc_checked_add_code)
    jmp cc_checked_operands
cc_checked_sub:
    push word U(cc_checked_sub_code)
    jmp cc_checked_operands
cc_checked_mul:
    push word U(cc_checked_mul_code)
cc_checked_operands:
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_inline_call

cc_execl_expression:
    call cc_fd_begin_pointer
    jc cc_call_error
    push byte 0
.argument:
    mov bx, U(token_comma)
    call cc_token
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
    ja cc_call_error
    push ax
    jmp .argument
.terminator:
    test ax, ax
    jnz .bad
    mov bx, U(token_rparen)
    call cc_token
    pop cx
    jc cc_call_error
    test cx, cx
    jz cc_call_error
    cmp di, U(literal_buffer)-13
    ja cc_call_error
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
    jmp cc_call_error

cc_execvp_expression:
    push word U(cc_execvp_code)
    jmp cc_execv_expression.arguments

cc_execv_expression:
    push word U(cc_execv_code)
.arguments:
    call cc_fd_begin_pointer
    jc cc_fd_error
    mov bx, U(token_comma)
    call cc_token
    jc cc_fd_error
    cmp byte [U(cc_has_args)], 0
    je .vector
    push si
    mov bx, U(token_argv)
    call cc_token
    jc .pointer
    call skip_spaces
    cmp byte [si], ')'
    je .original
    cmp byte [si], '+'
    jne .pointer
    pop ax
    inc si
    call cc_expression
    jc cc_fd_error
    call cc_room
    jc cc_fd_error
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
    jc cc_fd_error
    mov al, 0x68                ; push the argv vector address
    stosb
    mov ax, W(worker_argv)
    stosw
    jmp cc_inline_call
.pointer:
    pop si
.vector:
    call cc_fd_pointer_arg
    jc cc_fd_error
    jmp cc_inline_call

cc_rename_expression:
    push word U(cc_rename_code)
    jmp cc_string_pair

cc_logwrite_expression:
    push word U(cc_logwrite_code)
    jmp cc_fd_inline_pointer

cc_rtcget_expression:
    push word U(cc_rtcget_code)
    jmp cc_fd_inline_pointer

cc_rtcget_code:
    db .end-.first
.first:
    pop dx
    rtc_read_retry SYS_RTCGET
.end:

cc_rtcset_expression:
    push word U(cc_rtcset_code)
    jmp cc_fd_inline_pointer

cc_rtcset_code:
    db .end-.first
.first:
    pop dx
    sys SYS_SETCLOCK
.end:

cc_getdirentries_expression:
    push word U(cc_getdirentries_code)
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_inline_call

cc_bootlog_expression:
    push word U(cc_bootlog_code)
    jmp cc_fd_inline_npn

cc_bootlog_code:
    db .end-.first
.first:
    pop cx
    pop dx
    pop bx
    sys SYS_BOOTLOG
.end:

cc_vga_expression:
    push word U(cc_vga_code)
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_inline_call

cc_strchr_expression:
    push word U(cc_strchr_code)
    jmp cc_find_character
cc_strrchr_expression:
    push word U(cc_strrchr_code)
cc_find_character:
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_inline_call

cc_strstr_expression:
    push word U(cc_strstr_code)
    jmp cc_string_pair
cc_strcpy_expression:
    push word U(cc_strcpy_code)
    jmp cc_string_pair
cc_strcat_expression:
    push word U(cc_strcat_code)
cc_string_pair:
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_inline_call

cc_memcpy_expression:
    push word U(cc_memcpy_code)
    jmp cc_memory_pair
cc_memmove_expression:
    push word U(cc_memmove_code)
    jmp cc_memory_pair
cc_strncpy_expression:
    push word U(cc_strncpy_code)
    jmp cc_memory_pair
cc_strncat_expression:
    push word U(cc_strncat_code)
    jmp cc_memory_pair
cc_memcmp_expression:
    push word U(cc_memcmp_code)
cc_memory_pair:
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_memory_count

cc_memset_expression:
    push word U(cc_memset_code)
    jmp cc_memory_byte
cc_memchr_expression:
    push word U(cc_memchr_code)
cc_memory_byte:
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
cc_memory_count:
    call cc_fd_next_number
    jc cc_fd_error

cc_inline_call:
    mov bx, U(token_rparen)
    call cc_token
    pop bx
    jc cc_call_error
    xor cx, cx
    mov cl, [bx]
    inc bx
    jmp cc_emit_template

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

cc_strchr_code:
    db .end-.first
.first:
    pop dx
    pop si
.next:
    lodsb
    cmp al, dl
    je .found
    test al, al
    jnz .next
    xor ax, ax
    jmp .end
.found:
    lea ax, [si-1]
.end:

cc_strrchr_code:
    db .end-.first
.first:
    pop dx
    pop si
    xor ax, ax
.next:
    mov bl, [si]
    cmp bl, dl
    jne .advance
    mov ax, si
.advance:
    inc si
    test bl, bl
    jnz .next
.end:

cc_strstr_code:
    db .end-.first
.first:
    pop dx                     ; Needle.
    pop bx                     ; Candidate within the haystack.
.candidate:
    mov di, dx
    mov si, bx
.scan:
    mov al, [di]
    test al, al
    jz .found
    cmp al, [si]
    jne .advance
    inc di
    inc si
    jmp .scan
.advance:
    cmp byte [si], 0
    je .missing
    inc bx
    jmp .candidate
.found:
    mov ax, bx
    jmp .end
.missing:
    xor ax, ax
.end:

cc_logwrite_code:
    db .end-.first
.first:
    pop dx
    xor bx, bx
    sys SYS_LOGGER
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
    mov dx, di
    cld
.copy:
    lodsb
    stosb
    test al, al
    jnz .copy
    mov ax, dx
.end:

cc_strcat_code:
    db .end-.first
.first:
    pop si
    pop di
    mov dx, di
    cld
    xor al, al
    mov cx, -1
    repne scasb
    dec di
.copy:
    lodsb
    stosb
    test al, al
    jnz .copy
    mov ax, dx
.end:

cc_strncpy_code:
    db .end-.first
.first:
    pop cx
    pop si
    pop di
    mov dx, di
    cld
    jcxz .done
.copy:
    lodsb
    stosb
    test al, al
    jz .pad
    loop .copy
    jmp .done
.pad:
    dec cx
    rep stosb
.done:
    mov ax, dx
.end:

cc_strncat_code:
    db .end-.first
.first:
    pop bx
    pop si
    pop di
    mov dx, di
    cld
    xor al, al
    mov cx, -1
    repne scasb
    dec di
    mov cx, bx
    jcxz .terminate
.copy:
    lodsb
    test al, al
    jz .terminate
    stosb
    loop .copy
.terminate:
    xor al, al
    stosb
    mov ax, dx
.end:

cc_memcpy_code:
    db .end-.first
.first:
    pop cx
    pop si
    pop di
    mov ax, di
    cld
    rep movsb
.end:

cc_memmove_code:
    db .end-.first
.first:
    pop cx
    pop si
    pop di
    mov ax, di
    cld
    jcxz .end
    cmp di, si
    jbe .copy
    add si, cx
    add di, cx
    dec si
    dec di
    std
.copy:
    rep movsb
    cld
.end:

cc_memset_code:
    db .end-.first
.first:
    pop cx
    pop ax
    pop di
    mov bx, di
    cld
    rep stosb
    mov ax, bx
.end:

cc_memchr_code:
    db .end-.first
.first:
    pop cx
    pop ax
    pop di
    jcxz .missing
    cld
    repne scasb
    jne .missing
    lea ax, [di-1]
    jmp .end
.missing:
    xor ax, ax
.end:

cc_memcmp_code:
    db .end-.first
.first:
    pop cx
    pop di
    pop si
    xor ax, ax
    jcxz .end
    cld
    repe cmpsb
    je .end
    sbb ax, ax
    or ax, 1
.end:
%endif

%ifdef CF_NATIVE_SOCKETS
%include "cc-socket.inc"
%endif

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

%ifdef CF_COMMAND_OVERLAYS
cc_gettimeofday_expression:
    mov ax, WX(lib_gettimeofday)
    jmp cc_path_number_operation
%endif

cc_fd_begin_pointer:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_fd_arg_error
    jmp cc_fd_pointer_arg
%endif

cc_fd_begin_number:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_fd_arg_error
    jmp cc_fd_number_arg

cc_fd_next_pointer:
    mov bx, U(token_comma)
    call cc_token
    jc cc_fd_arg_error
    jmp cc_fd_pointer_arg

cc_fd_next_number:
    mov bx, U(token_comma)
    call cc_token
    jc cc_fd_arg_error
    jmp cc_fd_number_arg
cc_fd_arg_error:
    ret

cc_fd_finish:
    mov bx, U(token_rparen)
    call cc_token
    pop ax
    jc cc_call_error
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
    call cc_pointer_value
    jc .done
    call cc_room
    jc .done
    mov al, 0x56               ; push si
    stosb
.done:
    ret

cc_pointer_value:
    call cc_pointer_has_choice
    jc cc_pointer_choice
cc_pointer_term:
%endif
    push si
    call cc_string_arg
    jnc .string
    pop si
%ifdef CF_COMMAND_OVERLAYS
    push si
    call cc_number
    pop bx
    jnc .number
    mov si, bx
    mov bx, U(cc_pointer_calls)
    call cc_find_packed_token
    jnc .library_function
%endif
    mov bx, U(token_address)
    call cc_token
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
    call skip_spaces
    cmp byte [si], '['
    je .array_pointer
.array_base:
%endif
    mov ax, 0xb68d             ; lea si, [bp+disp16]
    jmp .address
%ifdef CF_COMMAND_OVERLAYS
.array_pointer:
    call cc_array_read
    jmp .result_pointer
.library_function:
    call ax
    jmp .result_pointer
%endif
.indexed:
    call cc_fd_object_name
    jc .bad
%ifdef CF_COMMAND_OVERLAYS
    cmp dx, 2
    je .bad
    test dx, dx
    jnz cc_pointer_index
%endif
    call cc_array_index
    jc .bad
    call cc_room
    jc .bad
%ifdef CF_COMMAND_OVERLAYS
    test dx, dx
    jz .dynamic_index
    mov ax, 0xb68d             ; lea si, [bp+disp16]
    stosw
    mov ax, dx
    stosw
    jmp .array_width
.dynamic_index:
%endif
    mov ax, 0xc689             ; mov si, ax
    stosw
    mov ax, 0xb28d             ; lea si, [bp+si+disp16]
.address:
    stosw
    call cc_array_displacement
%ifdef CF_COMMAND_OVERLAYS
.array_width:
    test byte ARRAY_TYPE(bx), 1
    ret
%else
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
%endif
.bad:
    stc
    ret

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
    cc_table_entry "open", U(cc_open_expression)
    cc_table_entry "read", U(cc_read_expression)
    cc_table_entry "write", U(cc_write_expression)
    cc_table_entry "close", U(cc_close_expression)
    cc_table_entry "isatty", U(cc_isatty_expression)
    cc_table_entry "ioctl", U(cc_ioctl_expression)
    cc_table_entry "lseek", U(cc_lseek_expression)
    cc_table_entry "ftruncate", U(cc_ftruncate_expression)
%ifdef CF_EXTENDED_IO
    cc_table_entry "chdir", U(cc_chdir_expression)
    cc_table_entry "getcwd", U(cc_getcwd_expression)
    cc_table_entry "stat", U(cc_stat_expression)
    cc_table_entry "fstat", U(cc_fstat_expression)
    cc_table_entry "unlink", U(cc_unlink_expression)
    cc_table_entry "mkdir", U(cc_mkdir_expression)
    cc_table_entry "rmdir", U(cc_rmdir_expression)
    cc_table_entry "strncmp", U(cc_strncmp_expression)
%endif
%ifdef CF_COMMAND_OVERLAYS
    cc_table_entry "atoi", U(cc_factor.atoi)
    cc_table_entry "strlen", U(cc_factor.strlen)
    cc_table_entry "strcmp", U(cc_strcmp)
    cc_table_entry "puts", U(cc_puts)
    cc_table_entry "fputs", U(cc_fputs_expression)
    cc_table_entry "putchar", U(cc_putchar_expression)
    cc_table_entry "sleep", U(cc_sleep_expression)
    cc_table_entry "fgetc", U(cc_fgetc_expression)
    cc_table_entry "getc", U(cc_fgetc_expression)
    cc_table_entry "logwrite", U(cc_logwrite_expression)
    cc_table_entry "rename", U(cc_rename_expression)
    cc_table_entry "execl", U(cc_execl_expression)
    cc_table_entry "execv", U(cc_execv_expression)
    cc_table_entry "execvp", U(cc_execvp_expression)
    cc_table_entry "__builtin_add_overflow", U(cc_checked_add)
    cc_table_entry "__builtin_sub_overflow", U(cc_checked_sub)
    cc_table_entry "__builtin_mul_overflow", U(cc_checked_mul)
    cc_table_entry "dup", U(cc_dup_expression)
    cc_table_entry "dup2", U(cc_dup2_expression)
    cc_table_entry "fork", U(cc_fork_expression)
    cc_table_entry "waitpid", U(cc_waitpid_expression)
    cc_table_entry "pipe", U(cc_pipe_expression)
    cc_table_entry "gettimeofday", U(cc_gettimeofday_expression)
    cc_table_entry "rtcget", U(cc_rtcget_expression)
    cc_table_entry "rtcset", U(cc_rtcset_expression)
    cc_table_entry "bootlog", U(cc_bootlog_expression)
    cc_table_entry "getdirentries", U(cc_getdirentries_expression)
    cc_table_entry "vga", U(cc_vga_expression)
    cc_table_entry "memcmp", U(cc_memcmp_expression)
%endif
%ifdef CF_NATIVE_SOCKETS
    cc_table_entry "resolve", U(cc_resolve_expression)
    cc_table_entry "socket", U(cc_socket_expression)
    cc_table_entry "bind", U(cc_bind_expression)
    cc_table_entry "sendto", U(cc_sendto_expression)
    cc_table_entry "recvfrom", U(cc_recvfrom_expression)
    cc_table_entry "connect", U(cc_connect_expression)
    cc_table_entry "poll", U(cc_poll_expression)
    cc_table_entry "shutdown", U(cc_shutdown_expression)
    cc_table_entry "listen", U(cc_listen_expression)
    cc_table_entry "accept", U(cc_accept_expression)
%endif
    db 0

%ifdef CF_COMMAND_OVERLAYS
cc_pointer_calls:
    cc_table_entry "getenv", U(cc_getenv_expression)
    cc_table_entry "strchr", U(cc_strchr_expression)
    cc_table_entry "strrchr", U(cc_strrchr_expression)
    cc_table_entry "strstr", U(cc_strstr_expression)
    cc_table_entry "strcpy", U(cc_strcpy_expression)
    cc_table_entry "strcat", U(cc_strcat_expression)
    cc_table_entry "strncpy", U(cc_strncpy_expression)
    cc_table_entry "strncat", U(cc_strncat_expression)
    cc_table_entry "memchr", U(cc_memchr_expression)
    cc_table_entry "memcpy", U(cc_memcpy_expression)
    cc_table_entry "memmove", U(cc_memmove_expression)
    cc_table_entry "memset", U(cc_memset_expression)
    db 0
%endif
