cmd_file:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(file_brief)], 0
    mov byte [U(file_status)], 0
.option:
    cmp word [si], '-b'
    jne .end_options
    cmp byte [si+2], ' '
    ja .usage
    mov byte [U(file_brief)], 1
    add si, 2
    call skip_spaces
    jmp .option
.end_options:
    cmp byte [si], '-'
    jne .operands
    cmp word [si], '--'
    jne .usage
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
.operands:
    cmp byte [si], 0
    je .usage
.operand:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call .describe
    pop si
    or [U(file_status)], al
    cmp byte [si], 0
    jne .operand
    xor ax, ax
    mov al, [U(file_status)]
    ret
.usage:
    say file_usage
    mov ax, 2
    ret
.describe:
    cmp byte [U(file_brief)], 0
    jne .lookup
    push si
    call print
    say file_separator
    pop si
.lookup:
    call file_kind
    jc file_error
%else
    push si
    call file_kind
    pop si
    jc file_error
    push dx
    call print
    say file_separator
    pop dx
%endif
    mov si, U(file_text)
%ifdef CF_COMMAND_OVERLAYS
    mov bx, dx
    shl bx, 1
    cmp bx, strict byte file_kinds_end-file_kinds
    jae .print
    mov si, [U(file_kinds)+bx]
%else
    cmp dx, FS_DIR
    jne .ordinary
    mov si, U(file_dir)
    jmp .print
.ordinary:
    cmp dx, FS_COMMAND
    jne .binary
    mov si, U(file_utility)
    jmp .print
.binary:
    cmp dx, FS_EXECUTABLE
    jne .kernel
    mov si, U(file_native)
    jmp .print
.kernel:
    cmp dx, FS_KERNEL
    je .com
    cmp dx, FS_BOOTSTRAP
    jne .device
.com:
    mov si, U(file_com)
    jmp .print
.device:
    cmp dx, FS_DEVICE
    jne .data
    mov si, U(file_device)
    jmp .print
.data:
    cmp dx, FS_BINARY
    jne .print
    mov si, U(file_binary)
%endif
.print:
    call print
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
file_brief db 0
file_status db 0
file_usage db "usage: file [-b] PATH ...",13,10,0
file_kinds dw U(file_text), U(file_dir), U(file_text), U(file_utility)
           dw U(file_device), U(file_text), U(file_binary), U(file_native)
           dw U(file_com), U(file_com)
file_kinds_end:
%endif

file_separator db ": ",0
file_text db "text",13,10,0
file_dir db "directory",13,10,0
file_utility db "286BSD system utility",13,10,0
file_native db "286BSD native i286 executable",13,10,0
file_com db "DOS COM executable, 286BSD kernel",13,10,0
file_device db "character device",13,10,0
file_binary db "binary data",13,10,0
