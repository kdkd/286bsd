; Native startup and puts ABI. The archive embeds the same machine code.
worker_image:
run_image:
    mov si, W(worker_args)
    mov di, W(worker_argv)
    xor cx, cx
.argument:
%ifdef CF_COMMAND_OVERLAYS
    cmp cx, [W(worker_argc)]
    jae .start
%else
    cmp byte [si], 0
    je .start
    cmp cx, EXEC_ARG_COUNT
    jae .start
%endif
    mov ax, si
    stosw
    inc cx
.word:
    lodsb
    test al, al
    jne .word
    cmp si, W(worker_args)+EXEC_ARG_BYTES
    jb .argument
.start:
    mov [W(worker_argc)], cx
    mov bx, W(worker_text)
    call bx
worker_exit:
    mov bx, ax
    sys SYS_EXIT
    jmp $
%ifdef CF_COMMAND_OVERLAYS
    times 4 db 0x90             ; Preserve the existing native entry offsets.
%endif
run_image_end:

%macro PUTS_BODY 0
%ifdef CF_COMMAND_OVERLAYS
%%start:
    push bp
    mov bp, sp
    push byte 10
    mov dx, si
    xor bx, bx
%%scan:
    lodsb
    test al, al
    jz %%newline
    inc bl
    jns %%scan                 ; Write each complete 128-byte span.
    call %%write
    jmp %%scan
%%newline:
    call %%write
    lea dx, [bp-2]
    inc bx
    call %%write
    xor ax, ax
%%done:
    leave
    ret
%%write:
    test bx, bx
    jz %%written
%%retry:
    mov ax, W(lib_putchar_write)
    call ax                    ; The common writer returns the sign of AX.
    js %%done
    add dx, ax
    sub bx, ax
    jnz %%retry
%%written:
    ret
    times 55-($-%%start) db 0x90 ; Retain the next native entry point.
%else
%%start:
    push bp
    mov bp, sp
    push word 0x0a0d
    mov dx, si
%%next:
    lodsb
    test al, al
    je %%newline
    call %%write_byte
    jmp %%next
%%newline:
    lea dx, [bp-2]
    call %%write_byte
    call %%write_byte
    xor ax, ax
%%done:
    leave
    ret
%%write_byte:
    mov bx, 1
%%retry:
    sys SYS_WRITE
    test ax, ax
    js %%done
    jnz %%written
    sys SYS_YIELD
    jmp %%retry
%%written:
    inc dx
    ret
    db 0x90
%endif
%endmacro

%macro PUTCHAR_BODY 0-1
%%start:
    xor ah, ah
    push bp
    mov bp, sp
    push ax
%ifndef CF_COMMAND_OVERLAYS
    cmp al, 10
    jne %%cursor
    mov byte [bp-1], 13
    lea dx, [bp-1]
    call %%write
%%cursor:
%endif
    lea dx, [bp-2]
    call %%write
    pop ax
    xor ah, ah
    pop bp
    ret
%%write:
    mov bx, 1
%if %0
%1:
%endif
%%retry:
    sys SYS_WRITE
    test ax, ax
    jnz %%done
    sys SYS_YIELD
    jmp %%retry
%%done:
    ret
%ifdef CF_COMMAND_OVERLAYS
    ; Keep the existing worker entry offsets by using the reserved tail.
%if %0
lib_kill:
%endif
    pop cx
    pop dx                      ; signal
    pop bx                      ; PID
    push cx
    sys SYS_JOBCTL
    ret
    times 51-($-%%start) db 0x90
%endif
%endmacro

; Pointer walk from FreeBSD 2.2.8 lib/libc/string/strlen.c.
%macro STRLEN_BODY 0
    mov ax, si
%%next:
    cmp byte [si], 0
    je %%done
    inc si
    jmp %%next
%%done:
    xchg ax, si
    sub ax, si
    ret
%endmacro

%macro ATOI_BODY 0
    xor cx, cx
%%space:
    mov al, [si]
    cmp al, ' '
    je %%advance
    cmp al, 9
    jb %%sign
    cmp al, 13
    ja %%sign
%%advance:
    inc si
    jmp %%space
%%sign:
    cmp al, '+'
    je %%skip_sign
    cmp al, '-'
    jne %%start
    inc cx
%%skip_sign:
    inc si
%%start:
    xor ax, ax
    xor bx, bx
%%digit:
    mov bl, [si]
    sub bl, '0'
    cmp bl, 9
    ja %%finish
    imul ax, ax, byte 10
    add ax, bx
    inc si
    jmp %%digit
%%finish:
    jcxz %%done
    neg ax
%%done:
    ret
%endmacro

%macro GETCHAR_BODY 0-1
%%start:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, WX(lib_getchar_dispatch)
    jmp ax
    times 2 db 0x90
%if %0
lib_getchar_buffer:
%endif
%else
    cmp word [W(worker_input_size)], -1
    je %%terminal
%endif
    mov si, [W(worker_input_next)]
    cmp si, [W(worker_input_size)]
    jae %%end
    xor ax, ax
    mov al, [si+W(worker_input)]
    inc si
    cmp al, 13
    jne %%store
    cmp si, [W(worker_input_size)]
    jae %%store
    cmp byte [si+W(worker_input)], 10
    jne %%store
    inc si
    mov al, 10
%%store:
    mov [W(worker_input_next)], si
    ret
%ifdef CF_COMMAND_OVERLAYS
%%end:
    mov al, STDIO_EOF
%if %0
lib_getchar_status:
%endif
    or [WORKER_STDIO_FLAGS], al
%%no_data:
    mov ax, -1
    ret
%if %0
lib_getchar_saved:
%endif
    test byte [WORKER_STDIO_FLAGS], STDIO_PUSHED
    jz %%no_data
    and byte [WORKER_STDIO_FLAGS], ~STDIO_PUSHED & 255
    xor ax, ax
    mov al, [WORKER_STDIO_PUSHBACK]
    ret
%else
%%terminal:
    sys SYS_READ
    cmp ax, -1
    jne %%character
    sys SYS_YIELD
    jmp %%terminal
%%character:
    cmp al, 4
    jne %%done
%%end:
    mov ax, -1
%%done:
    ret
%endif
    times 77-($-%%start) db 0x90
%endmacro

%macro SLEEP_BODY 0
    mov bx, ax
    sys SYS_SLEEP_BLOCK
    ret
%endmacro

lib_puts:
    PUTS_BODY
lib_puts_end:
lib_putchar:
    PUTCHAR_BODY lib_putchar_write
lib_putchar_end:
lib_strlen:
    STRLEN_BODY
lib_strlen_end:
lib_atoi:
    ATOI_BODY
lib_atoi_end:
%ifdef CF_COMMAND_OVERLAYS
    times WORKER_GETCHAR-($-worker_image) db 0x90
%endif
lib_getchar:
    GETCHAR_BODY 1
lib_getchar_end:
lib_sleep:
    SLEEP_BODY
lib_sleep_end:

spin_image:
    jmp spin_image

sleep_image:
    sys SYS_SLEEP_POLL
    xor bx, bx
    sys SYS_EXIT
    jmp $

worker_argc dw 0
worker_argv times EXEC_ARG_COUNT dw W(worker_empty)
worker_empty db 0
worker_input_size dw -1
worker_input_next dw 0
worker_image_end:
worker_args equ worker_image_end
worker_text equ worker_args+EXEC_ARG_BYTES
%ifdef CF_EXTENDED_IO
worker_literals equ worker_image+WORKER_EXT+512
%else
worker_literals equ worker_text+EXEC_TEXT_BYTES
%endif
worker_input equ worker_literals+FILE_CAPACITY+1
worker_end equ worker_input+WORKER_PIPE_BYTES
%ifdef CF_COMMAND_OVERLAYS
worker_environment equ worker_end
%endif

; ASCII bytes are compared as unsigned values, as in FreeBSD 2.2.8 strcmp.
%macro STRCMP_BODY 0
%%next:
    mov al, [si]
    mov ah, [di]
    cmp al, ah
    jne %%different
    test al, al
    jz %%equal
    inc si
    inc di
    jmp %%next
%%different:
    mov dl, ah
    xor dh, dh
    xor ah, ah
    sub ax, dx
    ret
%%equal:
    xor ax, ax
    ret
%endmacro

%macro FPUTS_BODY 0
%%next:
    lodsb
    test al, al
    jz %%end
    mov bx, W(lib_putchar)
    call bx
    jmp %%next
%%end:
    xor ax, ax
    ret
%endmacro

%macro GETID_BODY 1
    mov bx, %1
    sys SYS_GETID
    ret
%endmacro

%macro IDENTITY_BODY 0
    GETID_BODY 0
    GETID_BODY 1
    GETID_BODY 2
    GETID_BODY 3
%endmacro

; Keep new routines at reserved offsets so earlier executables retain
; all their original entry points and data addresses.
worker_extensions:
lib_strcmp:
    STRCMP_BODY
lib_strcmp_end:
lib_fputs:
    FPUTS_BODY
lib_fputs_end:
lib_getpid:
    GETID_BODY 0
lib_getppid:
    GETID_BODY 1
lib_getuid:
    GETID_BODY 2
lib_getgid:
    GETID_BODY 3
lib_identity_end:

%macro SYNC_BODY 0
    sys SYS_SYNC
    ret
%endmacro

lib_sync:
    SYNC_BODY
lib_sync_end:

%macro OPEN_BODY 0
    push bp
    mov bp, sp
    mov dx, [bp+6]
    mov cx, [bp+4]
    sys SYS_FD_OPEN
    pop bp
    ret 4
%endmacro

%macro FD_IO_BODY 1
    push bp
    mov bp, sp
    mov bx, [bp+8]
    mov dx, [bp+6]
    mov cx, [bp+4]
%%retry:
    sys %1
%if %1 = SYS_FD_READ
    cmp ax, -2
    jne %%done
%else
    test cx, cx
    jz %%done
    test ax, ax
    jnz %%done
%endif
    sys SYS_YIELD
    jmp %%retry
%%done:
    pop bp
    ret 6
%endmacro

%macro READ_BODY 0
    FD_IO_BODY SYS_FD_READ
%endmacro
%macro WRITE_BODY 0
    FD_IO_BODY SYS_FD_WRITE
%endmacro
%macro CLOSE_BODY 0
    mov bx, ax
    sys SYS_FD_CLOSE
    ret
%endmacro
%macro ISATTY_BODY 0
    mov bx, ax
    sys SYS_ISATTY
    ret
%endmacro
%macro IOCTL_BODY 0
    push bp
    mov bp, sp
    mov bx, [bp+8]
    mov cx, [bp+6]
    mov dx, [bp+4]
    sys SYS_IOCTL
    pop bp
    ret 6
%endmacro
%macro LSEEK_BODY 0
    push bp
    mov bp, sp
    mov bx, [bp+8]
    mov dx, [bp+6]
    mov cx, [bp+4]
    sys SYS_LSEEK
    pop bp
    ret 6
%endmacro
%macro FTRUNCATE_BODY 0
    push bp
    mov bp, sp
    mov bx, [bp+6]
    mov dx, [bp+4]
    sys SYS_FTRUNCATE
    pop bp
    ret 4
%endmacro

lib_open:
    OPEN_BODY
lib_open_end:
lib_read:
    READ_BODY
lib_read_end:
lib_write:
    WRITE_BODY
lib_write_end:
lib_close:
    CLOSE_BODY
lib_close_end:
lib_isatty:
    ISATTY_BODY
lib_isatty_end:
lib_ioctl:
    IOCTL_BODY
lib_ioctl_end:
lib_lseek:
    LSEEK_BODY
lib_lseek_end:
lib_ftruncate:
    FTRUNCATE_BODY
lib_ftruncate_end:
%ifdef CF_EXTENDED_IO
%macro PATH_BODY 1
    push bp
    mov bp, sp
    mov dx, [bp+4]
    sys %1
    pop bp
    ret 2
%endmacro
%macro PATH_VALUE_BODY 1
    push bp
    mov bp, sp
    mov dx, [bp+6]
    mov cx, [bp+4]
    sys %1
    pop bp
    ret 4
%endmacro
lib_chdir:
    PATH_BODY SYS_CHDIR
lib_getcwd:
    PATH_VALUE_BODY SYS_GETCWD

%macro STAT_BODY 0
    push bp
    mov bp, sp
    push di
    mov di, [bp+6]
    mov dx, [bp+4]
    sys SYS_STAT
    pop di
    pop bp
    ret 4
%endmacro
%macro FSTAT_BODY 0
    push bp
    mov bp, sp
    mov bx, [bp+6]
    mov dx, [bp+4]
    sys SYS_FSTAT
    pop bp
    ret 4
%endmacro
%macro FILE_METADATA_BODY 0
    PATH_BODY SYS_CHDIR
    PATH_VALUE_BODY SYS_GETCWD
    STAT_BODY
    FSTAT_BODY
    PATH_BODY SYS_UNLINK
    PATH_VALUE_BODY SYS_MKDIR
    PATH_BODY SYS_RMDIR
%endmacro
lib_stat:
    STAT_BODY
lib_fstat:
    FSTAT_BODY
lib_unlink:
    PATH_BODY SYS_UNLINK
lib_mkdir:
    PATH_VALUE_BODY SYS_MKDIR
lib_rmdir:
    PATH_BODY SYS_RMDIR
lib_file_status_end:

%macro STRNCMP_BODY 0
    push bp
    mov bp, sp
    mov si, [bp+8]
    mov di, [bp+6]
    mov cx, [bp+4]
    jcxz %%equal
%%next:
    lodsb
    mov ah, [di]
    inc di
    cmp al, ah
    jne %%different
    test al, al
%ifdef CF_COMMAND_OVERLAYS
    loopnz %%next
%else
    jz %%equal
    loop %%next
%endif
%%equal:
    xor ax, ax
    jmp %%return
%%different:
%ifdef CF_COMMAND_OVERLAYS
    sbb ax, ax
    or al, 1
%else
    mov dl, ah
    xor dh, dh
    xor ah, ah
    sub ax, dx
%endif
%%return:
    pop bp
    ret 6
%endmacro
lib_strncmp:
    STRNCMP_BODY
lib_strncmp_end:
%endif
%ifdef CF_COMMAND_OVERLAYS
lib_getchar_dispatch:
    mov dx, W(lib_getchar_saved)
    test byte [WORKER_STDIO_FLAGS], STDIO_EOF | STDIO_PUSHED
    jnz .dispatch
    mov dx, W(lib_getchar_buffer)
    cmp byte [W(worker_input_size)+1], 0
    js .stream
.dispatch:
    jmp dx
.stream:
    push byte 0
    push word WORKER_STDIO_PUSHBACK
    push byte 1
    call lib_read
    test ax, ax
    jg .byte
    mov dx, W(lib_getchar_status)
    mov al, STDIO_EOF
    jz .dispatch
    inc ax                      ; STDIO_ERROR
    jmp short .dispatch
.byte:
    mov al, [WORKER_STDIO_PUSHBACK]
    ret
    times 456-($-worker_extensions) db 0x90  ; Keep the gettimeofday entry.

%macro GETTIMEOFDAY_BODY 0
    push bp
    mov bp, sp
    mov dx, [bp+6]
    mov bx, [bp+4]
    rtc_read_retry SYS_GETTIMEOFDAY
    pop bp
    ret 4
%endmacro
lib_gettimeofday:
    GETTIMEOFDAY_BODY
lib_gettimeofday_end:

%macro GETDIRENTRIES_BODY 0
    push bp
    mov bp, sp
    mov si, [bp+4]
    mov cx, [bp+6]
    mov dx, [bp+8]
    mov bx, [bp+10]
    sys SYS_GETDIRENTRIES
    pop bp
    ret 8
%endmacro
%endif
worker_extensions_end:

%macro LIB_MEMBER 3
    %%name db %1
    times 16-($-%%name) db ' '
    db "0           0     0     100644  "
    db 48+((%2)/100), 48+(((%2)/10) % 10)
    db 48+((%2) % 10), "       ", 96, 10
    %3
%if (%2) & 1
    db 10
%endif
%endmacro

%macro lib_archive_data 0
lib_archive:
    db "!<arch>",10
    LIB_MEMBER "puts.o/", lib_puts_end-lib_puts, PUTS_BODY
    LIB_MEMBER "putchar.o/", lib_putchar_end-lib_putchar, PUTCHAR_BODY
    LIB_MEMBER "strlen.o/", lib_strlen_end-lib_strlen, STRLEN_BODY
    LIB_MEMBER "atoi.o/", lib_atoi_end-lib_atoi, ATOI_BODY
    LIB_MEMBER "getchar.o/", lib_getchar_end-lib_getchar, GETCHAR_BODY
    LIB_MEMBER "sleep.o/", lib_sleep_end-lib_sleep, SLEEP_BODY
    LIB_MEMBER "strcmp.o/", lib_strcmp_end-lib_strcmp, STRCMP_BODY
    LIB_MEMBER "fputs.o/", lib_fputs_end-lib_fputs, FPUTS_BODY
    LIB_MEMBER "identity.o/", lib_identity_end-lib_getpid, IDENTITY_BODY
    LIB_MEMBER "sync.o/", lib_sync_end-lib_sync, SYNC_BODY
    LIB_MEMBER "open.o/", lib_open_end-lib_open, OPEN_BODY
    LIB_MEMBER "read.o/", lib_read_end-lib_read, READ_BODY
    LIB_MEMBER "write.o/", lib_write_end-lib_write, WRITE_BODY
    LIB_MEMBER "close.o/", lib_close_end-lib_close, CLOSE_BODY
    LIB_MEMBER "isatty.o/", lib_isatty_end-lib_isatty, ISATTY_BODY
    LIB_MEMBER "ioctl.o/", lib_ioctl_end-lib_ioctl, IOCTL_BODY
    LIB_MEMBER "lseek.o/", lib_lseek_end-lib_lseek, LSEEK_BODY
    LIB_MEMBER "ftruncate.o/", lib_ftruncate_end-lib_ftruncate, FTRUNCATE_BODY
%ifdef CF_EXTENDED_IO
    LIB_MEMBER "fsmeta.o/", lib_file_status_end-lib_chdir, FILE_METADATA_BODY
    LIB_MEMBER "strncmp.o/", lib_strncmp_end-lib_strncmp, STRNCMP_BODY
%endif
%ifdef CF_COMMAND_OVERLAYS
    LIB_MEMBER "gettimeofday.o/", lib_gettimeofday_end-lib_gettimeofday, GETTIMEOFDAY_BODY
    LIB_MEMBER "getdirentries.o/", 24, GETDIRENTRIES_BODY
%endif
lib_archive_end:
%endmacro
