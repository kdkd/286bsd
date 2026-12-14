cc_find_library_call:
    mov bx, U(cc_library_calls)
    jmp cc_find_builtin

cc_library_calls:
    cc_builtin_inline "fileno", cc_fileno_code, CC_ARGS_P
    cc_builtin_target "fseek", CC_FSEEK_TARGET, CC_ARGS_PNN
    cc_builtin_target "ftell", CC_FTELL_TARGET, CC_ARGS_P
    cc_builtin_inline "ftruncate32", cc_ftruncate32_code, CC_ARGS_NP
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

cc_fileno_code:
    db .end-.first
.first:
    pop ax
    dec ax                     ; A stream is its descriptor plus one.
.end:

cc_lseek32_code:
    db .end-.first
.first:
    pop cx
    pop dx
    pop bx
    sys SYS_LSEEK32
.end:

cc_ftruncate32_code:
    db .end-.first
.first:
    pop si
    pop bx
    mov dx, [si]
    mov cx, [si+2]
    sys SYS_FTRUNCATE32
.end:

cc_getopt_compile:
    cmp byte [U(cc_has_args)], 0
    je .bad
    call cc_fd_begin_number
    jc .bad
    call cc_comma
    jc .bad
    mov bx, U(token_argv)
    call cc_token
    jc .bad
    call cc_room
    jc .bad
    mov al, 0x68                ; push the argv vector address
    stosb
    mov ax, W(worker_argv)
    stosw
    call cc_fd_next_pointer
    jc .bad
    call cc_right_paren
    jc .bad
    call cc_getopt_storage
    jc .bad
    call cc_room
    jc .bad
    mov al, 0xbb                ; mov bx, option state address
    stosb
    mov ax, [U(cc_getopt_vars)]
    stosw
    cmp word [U(cc_getopt_entry)], 0
    jne .invoke
    call cc_room
    jc .bad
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
    jc .bad
.invoke:
    mov ax, [U(cc_getopt_entry)]
    jmp cc_call_native
.bad:
    stc
    ret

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
%include "worker-getopt.inc"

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
