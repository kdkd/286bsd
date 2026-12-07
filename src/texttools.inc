; Return the next text line as DI/BX (without its ending), advancing SI/CX.
next_text_line:
    test cx, cx
    jz .eof
    mov di, si
    xor bx, bx
.next:
    lodsb
    dec cx
    cmp al, 10
    je .line
    inc bx
    test cx, cx
    jnz .next
.line:
    test bx, bx
    jz .done
    cmp byte [di+bx-1], 13
    jne .done
    dec bx
.done:
    clc
    ret
.eof:
    stc
    ret

emit_text_line:
    push si
    push cx
    mov dx, di
    mov cx, bx
    call write_span
    say newline
    pop cx
    pop si
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "filters.inc"
%endif

cmd_touch:
    cmp byte [si], 0
    je .usage
    call resolve_path
    jc file_error
%ifdef CF_ROOT
    call spool_stat
    jnc ok
    push si
    call spool_child_path
    pop si
    jc .ram
    xor bx, bx
    xor si, si
    mov cx, SPOOL_APPEND
    call spool_write_buffer
    jmp spool_path_result
.ram:
%endif
    call lookup_ram
    jnc ok
    call new_record
    jc write_error
    jmp ok
.usage:
    say touch_usage
    mov ax, 1
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "tee.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
cmd_test:
    cmp byte [si], 0
    je cmd_false
    cmp byte [si], '-'
    jne .string
    cmp byte [si+2], ' '
    jne .string
    mov al, [si+1]
    add si, 3
    call skip_spaces
    cmp al, 'n'
    je .string
    cmp al, 'z'
    je .empty
    cmp al, 'd'
    je .directory
    cmp al, 'e'
    je .exists
    cmp al, 'f'
    jne cmd_false
    call file_kind
    jc cmd_false
    cmp dx, FS_DIR
    je cmd_false
    cmp dx, FS_DEVICE
    je cmd_false
    jmp ok
.directory:
    call resolve_path
    jc cmd_false
    call lookup_directory
    jc cmd_false
    jmp ok
.exists:
    call file_kind
    jc cmd_false
    jmp ok
.empty:
    cmp byte [si], 0
    jne cmd_false
    jmp ok
.string:
    cmp byte [si], 0
    je cmd_false
    call split_argument
    jc ok
    mov di, bx
    cmp word [di], 0x203d
    je .equal
    cmp word [di], 0x3d21
    jne cmd_false
    cmp byte [di+2], ' '
    jne cmd_false
    add di, 3
    call same
    je cmd_false
    jmp ok
.equal:
    add di, 2
    call same
    jne cmd_false
    jmp ok

cmd_bracket:
    mov bx, si
.end:
    cmp byte [bx], 0
    je .check
    inc bx
    jmp .end
.check:
    cmp bx, si
    je cmd_false
    dec bx
    cmp byte [bx], ']'
    jne cmd_false
    cmp bx, si
    je cmd_false
    dec bx
    cmp byte [bx], ' '
    jne cmd_false
    mov byte [bx], 0
    jmp cmd_test
%endif

cmd_sum:
    push si
    call open_file
    jc .missing
    push cx
    xor di, di
    jcxz .print
.byte:
    lodsb
    xor ah, ah
    ror di, 1
    add di, ax
    loop .byte
.print:
    mov ax, di
    call print_number
    call print_space
    pop ax
    add ax, 1023
    shr ax, 10
    call print_number
    call print_space
    pop si
    call print
    say newline
    jmp ok
.missing:
    pop si
    jmp file_error

touch_usage db "usage: touch PATH",13,10,0

%ifndef CF_COMMAND_OVERLAYS
%include "cksum.inc"
%endif

%ifdef CF_COMMAND_OVERLAYS
print_dword_six:
    push bp
    mov bp, 6
    jmp print_dword_width
%endif
print_dword:
%ifdef CF_COMMAND_OVERLAYS
    push bp
    xor bp, bp
print_dword_width:
%endif
    xor cx, cx
    mov bx, 10
.divide:
    mov si, ax
    mov ax, dx
    xor dx, dx
    div bx
    mov di, ax
    mov ax, si
    div bx
    push dx
    inc cx
    mov dx, di
    or di, ax
    jnz .divide
%ifdef CF_COMMAND_OVERLAYS
    sub bp, cx
    jbe .digit
    mov bx, bp
    mov dx, U(dword_padding)
    call write_bytes
%endif
.digit:
    pop ax
    add al, '0'
    call print_char
    loop .digit
%ifdef CF_COMMAND_OVERLAYS
    pop bp
%endif
    ret
%ifdef CF_COMMAND_OVERLAYS
dword_padding times 5 db ' '
%endif

file_kind:
    call resolve_path
    jc .missing
    call lookup_system
    jc .ram
    system_kind di
    jmp kernel_entry_size
.ram:
    call lookup_ram
    jc .program
    xor dx, dx
    mov dl, [di+FILE_KIND]
    clc
    ret
.program:
%ifdef CF_ROOT
    call spool_stat
    jc .fat
    mov dx, FS_DIR
    test ax, ax
    jz .disk_kind
    jmp .disk_file
.fat:
    call fat_stat
    jc .ordinary
    mov dx, ax
    cmp ax, FS_DIR
    je .disk_kind
.disk_file:
    mov dx, FS_BINARY
.disk_kind:
    clc
    ret
.ordinary:
%endif
    call open_resolved
    jc .missing
    mov dx, FS_EXECUTABLE
    clc
    ret
.missing:
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "file-type.inc"
%endif
