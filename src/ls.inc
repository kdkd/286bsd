%define LS_ALL 1
%define LS_DOTS 2
%define LS_MARK 4
%define LS_LONG 8
%define LS_COLUMNS 16
%define LS_REVERSE 32
%define LS_MTIME 64
%define LS_SIZE 128
%define LS_FULL_TIME 1
%define LS_NO_SORT 2
%define LSE_LOW 2
%define LSE_HIGH 4
%define LSE_KIND 6
%define LSE_TIME 7
%define LSE_DATE 9
%define LSE_NAME 11

cmd_ls:
    xor bx, bx
    sys SYS_IDENTITY
    cmp ax, 1
    jne .output
    mov bl, LS_ALL
.output:
    cmp word [U(pipe_stage)], 0
    jne .flags
    cmp word [U(redirect_path)], 0
    jne .flags
    or bl, LS_COLUMNS
.flags:
    mov [U(ls_flags)], bl
    mov byte [U(ls_extended_flags)], 0
    mov byte [U(ls_directory_only)], 0
.operand:
    cmp byte [si], '-'
    jne .path
    cmp byte [si+1], ' '
    jbe .path
    inc si
    cmp byte [si], '-'
    jne .flag
    cmp byte [si+1], ' '
    ja .flag
    inc si
    jmp .path
.flag:
    lodsb
    cmp al, ' '
    jbe .next_operand
    cmp al, 'a'
    jne .almost_all
    or byte [U(ls_flags)], LS_ALL | LS_DOTS
    jmp .flag
.almost_all:
    cmp al, 'A'
    jne .directory
    and byte [U(ls_flags)], ~LS_DOTS
    or byte [U(ls_flags)], LS_ALL
    jmp .flag
.directory:
    cmp al, 'd'
    jne .classify
    mov byte [U(ls_directory_only)], 1
    jmp .flag
.classify:
    cmp al, 'F'
    jne .long
    or byte [U(ls_flags)], LS_MARK
    jmp .flag
.long:
    cmp al, 'l'
    jne .columns
    and byte [U(ls_flags)], ~LS_COLUMNS
    or byte [U(ls_flags)], LS_LONG
    jmp .flag
.columns:
    cmp al, 'C'
    jne .one
    and byte [U(ls_flags)], ~LS_LONG
    or byte [U(ls_flags)], LS_COLUMNS
    jmp .flag
.one:
    cmp al, '1'
    jne .reverse
    and byte [U(ls_flags)], ~(LS_LONG | LS_COLUMNS)
    jmp .flag
.reverse:
    cmp al, 'r'
    jne .time
    or byte [U(ls_flags)], LS_REVERSE
    jmp .flag
.time:
    cmp al, 't'
    jne .size
    and byte [U(ls_flags)], ~LS_SIZE
    or byte [U(ls_flags)], LS_MTIME
    jmp .flag
.size:
    cmp al, 'S'
    jne .full_time
    and byte [U(ls_flags)], ~LS_MTIME
    or byte [U(ls_flags)], LS_SIZE
    jmp .flag
.full_time:
    cmp al, 'T'
    jne .no_sort
    or byte [U(ls_extended_flags)], LS_FULL_TIME
    jmp .flag
.no_sort:
    cmp al, 'f'
    jne .usage
    or byte [U(ls_extended_flags)], LS_NO_SORT
    or byte [U(ls_flags)], LS_ALL | LS_DOTS
    jmp .flag
.next_operand:
    test al, al
    jnz .whitespace
    dec si
.whitespace:
    call skip_spaces
    jmp .operand
.path:
    call skip_spaces
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .collect
.quoted:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.collect:
    mov [U(ls_operand)], si
    mov word [U(ls_head)], 0
    mov word [U(ls_tail)], U(ls_head)
    mov word [U(ls_count)], 0
    mov word [U(ls_width)], 0
    mov word [U(ls_end)], U(cc_source)
    mov byte [U(ls_overflow)], 0
    mov word [U(listing_consumer)], U(ls_collect)
    call ls_list
    mov word [U(listing_consumer)], 0
    test ax, ax
    jnz .done
    mov bx, U(ls_collect)
    test byte [U(ls_extended_flags)], LS_NO_SORT
    jz .sorted_dots
    ; Prepend synthetic dot entries before the records from the directory.
    push word [U(ls_head)]
    mov word [U(ls_head)], 0
    mov word [U(ls_tail)], U(ls_head)
    call ls_dot_entries
    pop dx
    mov bx, [U(ls_tail)]
    mov [bx], dx
    jmp .collected
.sorted_dots:
    call ls_dot_entries
.collected:
    cmp byte [U(ls_overflow)], 0
    jne .stream
    jmp ls_emit
.stream:
    mov bx, U(ls_stream)
    call ls_dot_entries
    mov word [U(listing_consumer)], U(ls_stream)
    mov si, [U(ls_operand)]
    call ls_list
    mov word [U(listing_consumer)], 0
.done:
    ret
.usage:
    say ls_usage
    mov ax, 2
    ret

ls_dot_entries:
    cmp byte [U(ls_is_directory)], 0
    je .done
    cmp byte [U(ls_directory_only)], 0
    jne .done
    test byte [U(ls_flags)], LS_DOTS
    jz .done
    mov word [U(ls_date)], 0
    xor ax, ax
    xor cx, cx
    mov dx, FS_DIR
    mov si, U(ls_dots)+1
    call bx
    mov si, U(ls_dots)
    call bx
.done:
    ret

ls_visible:
    cmp byte [si], '.'
    jne .show
    test byte [U(ls_flags)], LS_ALL
    jnz .show
    cmp byte [U(ls_is_directory)], 0
    je .show
    cmp byte [U(ls_directory_only)], 0
    jne .show
    stc
    ret
.show:
    clc
    ret

; Collect variable-length records in the idle compiler source buffer.
; Link each record in the selected order during the directory scan.
ls_collect:
    pusha
    call ls_visible
    jc .done
    mov bp, [U(ls_end)]
    cmp bp, U(cc_source)+CC_SOURCE_MAX-LSE_NAME
    ja .overflow
    mov [bp+LSE_LOW], cx
    mov [bp+LSE_HIGH], ax
    mov [bp+LSE_KIND], dl
    mov ax, [U(ls_time)]
    mov [bp+LSE_TIME], ax
    mov ax, [U(ls_date)]
    mov [bp+LSE_DATE], ax
    call ls_name_length
    lea dx, [bp+LSE_NAME+1]
    add dx, ax
    cmp dx, U(cc_source)+CC_SOURCE_MAX+1
    ja .overflow
    mov [U(ls_end)], dx
    cmp ax, [U(ls_width)]
    jbe .store
    mov [U(ls_width)], ax
.store:
    lea di, [bp+LSE_NAME]
    call copy_string
    inc word [U(ls_count)]
    mov bx, U(ls_head)
    test byte [U(ls_extended_flags)], LS_NO_SORT
    jz .find
    mov bx, [U(ls_tail)]
    mov [U(ls_tail)], bp
    jmp .insert
.find:
    mov di, [bx]
    test di, di
    jz .insert
    test byte [U(ls_flags)], LS_MTIME
    jz .by_size
    mov ax, [bp+LSE_DATE]
    cmp ax, [di+LSE_DATE]
    ja .less
    jb .greater
    test ax, ax
    jz .by_name
    mov ax, [bp+LSE_TIME]
    cmp ax, [di+LSE_TIME]
    ja .less
    jb .greater
    jmp .by_name
.by_size:
    test byte [U(ls_flags)], LS_SIZE
    jz .by_name
    mov ax, [bp+LSE_HIGH]
    cmp ax, [di+LSE_HIGH]
    ja .less
    jb .greater
    mov ax, [bp+LSE_LOW]
    cmp ax, [di+LSE_LOW]
    ja .less
    jb .greater
.by_name:
    lea si, [bp+LSE_NAME]
    add di, LSE_NAME
.compare:
    lodsb
    cmp al, [di]
    jb .less
    ja .greater
    inc di
    test al, al
    jnz .compare
.advance:
    mov bx, [bx]
    jmp .find
.less:
    test byte [U(ls_flags)], LS_REVERSE
    jnz .advance
    jmp .insert
.greater:
    test byte [U(ls_flags)], LS_REVERSE
    jz .advance
.insert:
    mov ax, [bx]
    mov [bp], ax
    mov [bx], bp
    jmp .done
.overflow:
    mov byte [U(ls_overflow)], 1
.done:
    popa
    xor ax, ax
    ret

ls_emit:
    cmp word [U(ls_head)], 0
    je ok
    test byte [U(ls_flags)], LS_COLUMNS
    jz .single
    add word [U(ls_width)], 2
    test byte [U(ls_flags)], LS_MARK
    jz .measure
    inc word [U(ls_width)]
.measure:
    sys SYS_TERMSIZE
    xor dx, dx
    div word [U(ls_width)]
    cmp ax, 2
    jb .single
    mov bx, ax
    mov ax, [U(ls_count)]
    add ax, bx
    dec ax
    xor dx, dx
    div bx
    mov [U(ls_rows)], ax
    mov dx, ax
    mov si, [U(ls_head)]
.row:
    push dx
    push si
    mov bx, si
.column:
    call ls_record
    mov si, bx
    mov cx, [U(ls_rows)]
.skip:
    mov si, [si]
    test si, si
    jz .end_row
    loop .skip
    push si
    call ls_padding
    pop bx
    jmp .column
.end_row:
    say newline
    pop si
    mov si, [si]
    pop dx
    dec dx
    jnz .row
    jmp ok
.single:
    mov bx, [U(ls_head)]
.line:
    call ls_record
    push bx
    say newline
    pop bx
    mov bx, [bx]
    test bx, bx
    jnz .line
    jmp ok

ls_padding:
    lea si, [bx+LSE_NAME]
    call ls_name_length
    mov cx, [U(ls_width)]
    sub cx, ax
    xor dx, dx
    mov dl, [bx+LSE_KIND]
    call ls_suffix
    test al, al
    jz .space
    dec cx
.space:
    push cx
    call print_space
    pop cx
    loop .space
    ret

ls_name_length:
    mov di, si
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    mov ax, di
    sub ax, si
    dec ax
    ret

ls_record:
    push bx
    mov cx, [bx+LSE_LOW]
    mov ax, [bx+LSE_HIGH]
    xor dx, dx
    mov dl, [bx+LSE_KIND]
    mov si, [bx+LSE_TIME]
    mov [U(ls_time)], si
    mov si, [bx+LSE_DATE]
    mov [U(ls_date)], si
    lea si, [bx+LSE_NAME]
    call ls_print_item
    pop bx
    ret

ls_stream:
    pusha
    call ls_visible
    jc .done
    call ls_print_item
    say newline
.done:
    popa
    xor ax, ax
    ret

ls_print_item:
    push si
    push dx
    test byte [U(ls_flags)], LS_LONG
    jz .name
    push ax
    push cx
    mov si, U(mode_dir)
    cmp dx, FS_DIR
    je .mode
    mov si, U(mode_command)
    cmp dx, FS_COMMAND
    je .mode
    cmp dx, FS_EXECUTABLE
    je .mode
    mov si, U(mode_readonly)
    cmp dx, FS_SOURCE
    je .mode
    cmp dx, FS_FAT
    je .mode
    cmp dx, FS_ROOT_TEXT
    je .mode
    mov si, U(mode_text)
.mode:
    call print
    pop ax
    pop dx
    call print_dword
    call print_space
    call ls_print_mtime
.name:
    pop dx
    pop si
    push dx
    call print
    pop dx
    call ls_suffix
    test al, al
    jnz print_char
    ret

ls_suffix:
    xor al, al
    test byte [U(ls_flags)], LS_MARK
    jz .done
    cmp dx, FS_DIR
    je .slash
    cmp dx, FS_COMMAND
    je .star
    cmp dx, FS_EXECUTABLE
    jne .done
.star:
    mov al, '*'
    ret
.slash:
    mov al, '/'
.done:
    ret

ls_print_mtime:
    mov ax, [U(ls_date)]
    shr ax, 5
    and ax, 15
    dec ax
    cmp ax, 11
    ja .done
    imul si, ax, 5
    add si, U(ls_months)
    call print
    mov ax, [U(ls_date)]
    and ax, 31
    cmp ax, 10
    jae .day
    push ax
    call print_space
    pop ax
.day:
    call print_number
    call print_space
    mov ax, [U(ls_time)]
    shr ax, 11
    call ls_two_digits
    mov al, ':'
    call print_char
    mov ax, [U(ls_time)]
    shr ax, 5
    and ax, 63
    call ls_two_digits
    test byte [U(ls_extended_flags)], LS_FULL_TIME
    jz .spaced
    mov al, ':'
    call print_char
    mov ax, [U(ls_time)]
    and ax, 31
    shl ax, 1
    call ls_two_digits
    call print_space
    mov ax, [U(ls_date)]
    shr ax, 9
    add ax, 1980
    call print_number
.spaced:
    jmp print_space
.done:
    ret

ls_two_digits:
    aam
    add ax, 0x3030
    xchg al, ah
    push ax
    call print_char
    pop ax
    mov al, ah
    jmp print_char

ls_months db "Jan ",0,"Feb ",0,"Mar ",0,"Apr ",0,"May ",0,"Jun ",0
          db "Jul ",0,"Aug ",0,"Sep ",0,"Oct ",0,"Nov ",0,"Dec ",0

ls_flags db 0
ls_extended_flags db 0
ls_overflow db 0
ls_operand dw 0
ls_head dw 0
ls_tail dw 0
ls_end dw 0
ls_count dw 0
ls_width dw 0
ls_rows dw 0
ls_dots db "..",0
ls_usage db "usage: ls [-1ACFSTadflrt] [PATH]",13,10,0
