cc_find_library_call:
    mov bx, U(cc_library_calls)
    jmp cc_find_builtin

cc_library_calls:
    cc_builtin_target "fseek", CC_FSEEK_TARGET, CC_ARGS_PNN
    cc_builtin_target "ftell", CC_FTELL_TARGET, CC_ARGS_P
    cc_builtin_special "getopt", U(cc_getopt_compile)
    cc_builtin_special "isalnum", U(cc_isalnum)
    cc_builtin_special "isalpha", U(cc_isalpha)
    cc_builtin_special "isdigit", U(cc_isdigit)
    cc_builtin_special "islower", U(cc_islower)
    cc_builtin_special "isspace", U(cc_isspace)
    cc_builtin_special "isupper", U(cc_isupper)
    cc_builtin_special "isxdigit", U(cc_isxdigit)
    cc_builtin_inline "lseek32", cc_lseek32_code, CC_ARGS_NPN
    cc_builtin_special "tolower", U(cc_tolower)
    cc_builtin_special "toupper", U(cc_toupper)
    db 0

cc_lseek32_code:
    db .end-.first
.first:
    pop cx
    pop dx
    pop bx
    sys SYS_LSEEK32
.end:

cc_getopt_compile:
    cmp byte [U(cc_has_args)], 0
    je cc_call_error
    call cc_fd_begin_number
    jc cc_call_error
    mov bx, U(token_comma)
    call cc_token
    jc cc_call_error
    mov bx, U(token_argv)
    call cc_token
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov al, 0x68                ; push the argv vector address
    stosb
    mov ax, W(worker_argv)
    stosw
    call cc_fd_next_pointer
    jc cc_call_error
    mov bx, U(token_rparen)
    call cc_token
    jc cc_call_error
    call cc_getopt_storage
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov al, 0xbb                ; mov bx, option state address
    stosb
    mov ax, [U(cc_getopt_vars)]
    stosw
    cmp word [U(cc_getopt_entry)], 0
    jne .invoke
    call cc_room
    jc cc_call_error
    mov al, 0xe9                ; skip the helper during normal execution
    stosb
    mov ax, cc_getopt_end-cc_getopt_code
    stosw
    mov ax, di
    add ax, W(worker_text)-U(executable)
    mov [U(cc_getopt_entry)], ax
    mov bx, U(cc_getopt_code)
    mov cx, cc_getopt_end-cc_getopt_code
    call cc_emit_template
    jc cc_call_error
.invoke:
    mov ax, [U(cc_getopt_entry)]
    jmp cc_call_native

; Allocate the library's initial state once in the program's data image.
cc_getopt_storage:
    mov ax, [U(cc_getopt_vars)]
    test ax, ax
    jg .done
    mov bx, [U(literal_used)]
    cmp bx, FILE_CAPACITY-OPT_BYTES
    ja cc_call_error
    mov word [U(cc_getopt_entry)], 0
    push di
    lea di, [bx+U(literal_buffer)]
    mov ax, 1
    stosw
    stosw
    xor ax, ax
    mov cx, (OPT_BYTES-4)/2
    rep stosw
    pop di
    add word [U(literal_used)], OPT_BYTES
    lea ax, [bx+W(worker_literals)]
    mov [U(cc_getopt_vars)], ax
.done:
    clc
    ret

cc_getopt_find_global:
    push bx
    mov bx, U(cc_getopt_names)
    call cc_find_packed_token
    jc .done
    push ax
    call cc_getopt_storage
    pop dx
    jc .done
    add ax, dx
    clc
.done:
    pop bx
    ret

cc_getopt_load_argument:
    push ax
    mov ax, 0x368b              ; mov si, [disp16]
    stosw
    pop ax
    stosw
    ret

cc_getopt_index_argument:
    push ax
    inc si
    call cc_expression
    jc .bad
    mov bx, U(token_rbracket)
    call cc_token
    jc .bad
    call cc_room
    jc .bad
    mov ax, 0xc289              ; mov dx, ax
    stosw
    pop ax
    call cc_getopt_load_argument
    mov ax, 0xd601              ; add si, dx
    stosw
    jmp cc_read_byte
.bad:
    pop ax
    jmp cc_call_error

cc_getopt_names:
    cc_table_entry "optind", OPT_INDEX
    cc_table_entry "opterr", OPT_ERROR
    cc_table_entry "optopt", OPT_OPTION
    cc_table_entry "optarg", OPT_ARGUMENT
    cc_table_entry "optreset", OPT_RESET
    db 0
; Position-independent worker code. BX points to the option state and
; the caller pushes argc, argv and the option string.
cc_getopt_code:
    push bp
    mov bp, sp
    mov di, bx
    xor ax, ax
    mov [di+OPT_ARGUMENT], ax
    xchg ax, [di+OPT_RESET]
    test ax, ax
    jz .index
    mov word [di+OPT_SCAN], 0
.index:
    mov bx, [di+OPT_INDEX]
    test bx, bx
    jnz .argument
    inc bx
    mov [di+OPT_INDEX], bx
    mov word [di+OPT_SCAN], 0
.argument:
    cmp bx, [bp+8]
    jae .end
    shl bx, 1
    add bx, [bp+6]
    mov si, [bx]
    mov bx, [di+OPT_SCAN]
    test bx, bx
    jnz .next_option
    cmp byte [si], '-'
    jne .end
    cmp byte [si+1], 0
    je .end
    cmp word [si+1], '-'
    jne .first_option
    inc word [di+OPT_INDEX]
.end:
    mov ax, -1
    jmp .return
.first_option:
    inc bx
.next_option:
    add si, bx
    inc bx
    mov [di+OPT_SCAN], bx
    lodsb
    xor ah, ah
    mov [di+OPT_OPTION], ax
    mov bx, [bp+4]
    cmp al, ':'
    je .unknown
    cmp byte [bx], ':'
    jne .scan
    inc bx
.scan:
    cmp byte [bx], 0
    je .unknown
    cmp [bx], al
    je .found
    inc bx
    jmp .scan
.found:
    cmp byte [bx+1], ':'
    jne .finish_group
    cmp byte [si], 0
    jne .have_value
    inc word [di+OPT_INDEX]
    mov bx, [di+OPT_INDEX]
    cmp bx, [bp+8]
    jae .missing
    shl bx, 1
    add bx, [bp+6]
    mov si, [bx]
.have_value:
    mov [di+OPT_ARGUMENT], si
    jmp .finish_option
.finish_group:
    cmp byte [si], 0
    jne .return
.finish_option:
    call .advance
    jmp .return
.unknown:
    cmp byte [si], 0
    jne .invalid_option
    call .advance
.invalid_option:
    mov ax, '?'
    mov bx, [bp+4]
    cmp byte [bx], ':'
    je .return
    cmp word [di+OPT_ERROR], 0
    je .return
    call .unknown_message
.unknown_text:
    db 'getopt: illegal option '
.unknown_message:
    mov cx, .unknown_message-.unknown_text
    jmp .report
.missing:
    mov word [di+OPT_SCAN], 0
    mov bx, [bp+4]
    mov ax, ':'
    cmp byte [bx], ':'
    je .return
    mov ax, '?'
    cmp word [di+OPT_ERROR], 0
    je .return
    call .missing_message
.missing_text:
    db 'getopt: argument required for '
.missing_message:
    mov cx, .missing_message-.missing_text
.report:
    pop dx
    mov bx, 2
    sys SYS_FD_WRITE
    mov ax, [di+OPT_OPTION]
    mov ah, 13
    push byte 10
    push ax
    mov dx, sp
    mov cx, 3
    sys SYS_FD_WRITE
    mov ax, '?'
.return:
    leave
    ret 6
.advance:
    inc word [di+OPT_INDEX]
    mov word [di+OPT_SCAN], 0
    ret
cc_getopt_end:

%macro cc_ctype 2
%1:
    push word U(%2)
    jmp cc_ctype_expression
%endmacro

cc_ctype cc_isalnum, cc_isalnum_code
cc_ctype cc_isalpha, cc_isalpha_code
cc_ctype cc_isdigit, cc_isdigit_code
cc_ctype cc_islower, cc_islower_code
cc_ctype cc_isspace, cc_isspace_code
cc_ctype cc_isupper, cc_isupper_code
cc_ctype cc_isxdigit, cc_isxdigit_code
cc_ctype cc_tolower, cc_tolower_code
cc_ctype cc_toupper, cc_toupper_code

cc_ctype_expression:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_fd_error
    call cc_expression
    jc cc_fd_error
    jmp cc_inline_call

%macro CTYPE_RANGE 2
    sub ax, %1
    cmp ax, %2-%1+1
    sbb ax, ax
    neg ax
%endmacro

%macro CTYPE_DIGIT_BRANCH 1
    mov bx, ax
    sub bx, '0'
    cmp bx, 10
    jb %1
%endmacro

cc_isalnum_code:
    db .end-.start
.start:
    CTYPE_DIGIT_BRANCH .digit
    or al, 0x20
    CTYPE_RANGE 'a', 'z'
    jmp .end
.digit:
    mov ax, 1
.end:

cc_isalpha_code:
    db .end-.start
.start:
    or al, 0x20
    CTYPE_RANGE 'a', 'z'
.end:

cc_isdigit_code:
    db .end-.start
.start:
    CTYPE_RANGE '0', '9'
.end:

cc_islower_code:
    db .end-.start
.start:
    CTYPE_RANGE 'a', 'z'
.end:

cc_isspace_code:
    db .end-.start
.start:
    cmp ax, ' '
    je .space
    CTYPE_RANGE 9, 13
    jmp .end
.space:
    mov ax, 1
.end:

cc_isupper_code:
    db .end-.start
.start:
    CTYPE_RANGE 'A', 'Z'
.end:

cc_isxdigit_code:
    db .end-.start
.start:
    CTYPE_DIGIT_BRANCH .digit
    or al, 0x20
    CTYPE_RANGE 'a', 'f'
    jmp .end
.digit:
    mov ax, 1
.end:

cc_tolower_code:
    db .end-.start
.start:
    mov bx, ax
    sub bx, 'A'
    cmp bx, 26
    jae .end
    or al, 0x20
.end:

cc_toupper_code:
    db .end-.start
.start:
    mov bx, ax
    sub bx, 'a'
    cmp bx, 26
    jae .end
    and al, 0xdf
.end:
