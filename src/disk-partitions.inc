%define MBR_TABLE 446
%define MBR_ENTRY 16
%define MBR_SIGNATURE 510

; The disk syscall reads sector zero into the caller's buffer.
overlay_disk_partitions:
    mov bx, DISKCTL_PARTITIONS
    mov dx, U(root_buffer_a)
    sys SYS_DISKCTL
    test ax, ax
    jnz .missing
    cmp word [U(root_buffer_a)+MBR_SIGNATURE], 0xaa55
    jne .missing
    say partition_heading
    mov bp, U(root_buffer_a)+MBR_TABLE
.partition:
    mov ax, bp
    sub ax, U(root_buffer_a)+MBR_TABLE-MBR_ENTRY
    shr ax, 4
    call print_number
    call print_space
    mov al, '-'
    cmp byte [bp], 0x80
    jne .flag
    mov al, '*'
.flag:
    call print_char
    say partition_type
    mov al, [bp+4]
    shr al, 4
    call print_hex
    mov al, [bp+4]
    and al, 15
    call print_hex
    call print_space
    mov ax, [bp+8]
    mov dx, [bp+10]
    call print_dword
    call print_space
    mov ax, [bp+12]
    mov dx, [bp+14]
    call print_dword
    say newline
    add bp, MBR_ENTRY
    cmp bp, U(root_buffer_a)+MBR_SIGNATURE
    jb .partition
    jmp ok
.missing:
    mov si, U(partition_missing)
    call print_stderr
    mov ax, 1
    ret

partition_heading db "Part Boot Type Start Sectors",13,10,0
partition_type db " 0x",0
partition_missing db "diskctl: cannot read primary MBR",13,10,0
