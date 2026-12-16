bits 16
cpu 286
org @origin@

%ifndef SUBC_STACK_BYTES
%define SUBC_STACK_BYTES 4096
%endif

@header@
subc_entry:
%if SUBC_STACK_BYTES
    push word SUBC_STACK_BYTES
    call @prefix@malloc
    pop dx
    test ax, ax
    jnz subc_stack_ready
    mov ax, 71
    ret
subc_stack_ready:
    mov dx, sp
    add ax, SUBC_STACK_BYTES
    mov sp, ax
    push dx
%endif
    push bp
    mov bp, sp
    sub sp, @argvBytes@
    mov di, sp
    mov si, @argv@
    mov cx, [@argc@]
    cld
    rep movsw
    xor ax, ax
    stosw
    mov ax, sp
    push ax
    push word [@argc@]
    call @prefix@main
    leave
%if SUBC_STACK_BYTES
    pop dx
    mov sp, dx
%endif
    ret

%ifndef SUBC_COMPILER_RUNTIME
@prefix@puts:
    mov ax, @puts@
    jmp subc_string_call
@prefix@getchar:
    push byte 1
    call @prefix@fgetc
    pop dx
    ret
@prefix@atoi:
    mov ax, @atoi@
    jmp subc_string_call
%endif
@prefix@strlen:
    mov ax, @strlen@
subc_string_call:
    push bp
    mov bp, sp
    push bx
    push si
    mov si, [bp+4]
    mov bx, ax
    call bx
    pop si
    pop bx
    pop bp
    ret

@prefix@strcmp:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    mov si, [bp+4]
    mov di, [bp+6]
    mov bx, @strcmp@
    call bx
    pop di
    pop si
    pop bx
    pop bp
    ret

%ifndef SUBC_COMPILER_RUNTIME
@prefix@strncmp:
    call subc_memory_setup
    push word [bp+4]
    push word [bp+6]
    push word [bp+8]
    mov ax, @strncmp@
    call ax
    jmp subc_memory_return
%endif

@memoryEntries@
subc_memory_setup:
    pop dx
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    push ds
    pop es
    jmp dx

subc_memory_return:
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret

%ifndef SUBC_COMPILER_RUNTIME
@prefix@putchar:
    push bp
    mov bp, sp
    push byte 2
    push word [bp+4]
    call @prefix@fputc
    leave
    ret
%endif

@prefix@abs:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    cwd
    xor ax, dx
    sub ax, dx
    pop bp
    ret

@prefix@exit:
    push bp
    mov bp, sp
    mov bx, [bp+4]
    mov ax, @exit@
    int @syscall@
    jmp $

%ifndef SUBC_COMPILER_RUNTIME
@descriptorEntries@

@prefix@getdirfsid:
    push bp
    mov bp, sp
    mov dx, [bp+4]
    mov ax, @dirfsid@
    int @syscall@
    pop bp
    ret

@prefix@getdirentries:
    push bp
    mov bp, sp
    push bx
    push si
    mov bx, [bp+4]
    mov dx, [bp+6]
    mov cx, [bp+8]
    mov si, [bp+10]
    mov ax, @getdirentries@
    int @syscall@
    pop si
    pop bx
    pop bp
    ret

@prefix@lseek32:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov dx, [bp+6]
    mov cx, [bp+8]
    mov ax, @seek32@
    int @syscall@
    pop bx
    pop bp
    ret

@prefix@fork:
    mov ax, @fork@
    int @syscall@
    ret

@prefix@waitpid:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov dx, [bp+6]
    mov cx, [bp+8]
    mov ax, @waitpid@
    int @syscall@
    pop bx
    pop bp
    ret
%endif

@prefix@isalnum:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    call subc_isdigit
    test ax, ax
    jnz subc_ctype_return
    mov ax, [bp+4]
    jmp subc_isalpha

@prefix@isalpha:
    push bp
    mov bp, sp
    mov ax, [bp+4]
subc_isalpha:
    or al, 32
    sub ax, 'a'
    cmp ax, 'z'-'a'+1
    jmp subc_ctype_test

@prefix@isdigit:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    call subc_isdigit
    jmp subc_ctype_return

@prefix@isprint:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    sub ax, ' '
    cmp ax, 127-' '
    jmp subc_ctype_test

@prefix@isspace:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    cmp ax, ' '
    je subc_ctype_true
    sub ax, 9
    cmp ax, 5
    jmp subc_ctype_test

@prefix@isxdigit:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    call subc_isdigit
    test ax, ax
    jnz subc_ctype_return
    mov ax, [bp+4]
    or al, 32
    sub ax, 'a'
    cmp ax, 'f'-'a'+1
subc_ctype_test:
    sbb ax, ax
    neg ax
subc_ctype_return:
    pop bp
    ret
subc_ctype_true:
    mov ax, 1
    jmp subc_ctype_return

subc_isdigit:
    sub ax, '0'
    cmp ax, 10
    sbb ax, ax
    neg ax
    ret

@prefix@tolower:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    cmp ax, 'A'
    jb subc_ctype_return
    cmp ax, 'Z'
    ja subc_ctype_return
    add ax, 'a'-'A'
    jmp subc_ctype_return

@libraryEntries@
subc_library_call:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    mov bx, cx
    sub bx, ax
    js subc_library_bad_count
    shl bx, 1
    push word @librarySelector@
    push dx
    lea si, [bp+4]
subc_library_arg:
    push word [si]
    add si, 2
    loop subc_library_arg
    call far [bp-12]
    jmp subc_library_return
subc_library_bad_count:
    mov ax, -1
subc_library_return:
    lea sp, [bp-8]
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret

switch:
    mov cx, [cs:si]
    add si, 2
    jcxz subc_default
subc_next_case:
    mov dx, [cs:si]
    mov bx, [cs:si+2]
    add si, 4
    cmp ax, dx
    je subc_jump_case
    loop subc_next_case
subc_default:
    mov bx, [cs:si]
subc_jump_case:
    jmp bx
