cmd_file:
    push si
    call file_kind
    pop si
    jc file_error
    push dx
    call print
    say file_separator
    pop dx
    mov si, U(file_text)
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
.print:
    call print
    jmp ok

file_separator db ": ",0
file_text db "text",13,10,0
file_dir db "directory",13,10,0
file_utility db "286BSD system utility",13,10,0
file_native db "286BSD native i286 executable",13,10,0
file_com db "DOS COM executable, 286BSD kernel",13,10,0
file_device db "character device",13,10,0
file_binary db "binary data",13,10,0
