%define DF_KILOBYTES 1
%define DF_INODES 2

; Read the FAT in bounded pieces, then print allocation in data blocks.
overlay_df_dos:
    mov [U(df_dos_options)], cl
    mov bx, DISKCTL_FAT_GEOMETRY
    sys SYS_DISKCTL
    cmp ax, -1
    je .unmounted
    mov [U(df_dos_clusters)], ax
    mov [U(df_dos_units)], cx
    mov word [U(df_dos_available)], 0
    inc ax                      ; The highest data cluster is count + 1.
    mov di, ax
    shr di, 8
    xor si, si
.sector:
    mov bx, DISKCTL_FAT_FREE
    mov cx, si
    sys SYS_DISKCTL
    test ax, ax
    js .unavailable
    add [U(df_dos_available)], ax
    inc si
    cmp si, di
    jbe .sector

    mov ax, [U(df_dos_clusters)]
    sub ax, [U(df_dos_available)]
    mov [U(df_dos_used)], ax
    say df_dos_heading
    test byte [U(df_dos_options)], DF_KILOBYTES
    jnz .kilobytes
    say df_dos_sector_label
    jmp .headings
.kilobytes:
    say df_dos_kilobyte_label
.headings:
    say df_dos_block_labels
    test byte [U(df_dos_options)], DF_INODES
    jz .header_end
    say df_dos_inode_labels
.header_end:
    say newline
    say fat_root_path
    mov ax, [U(df_dos_clusters)]
    call df_dos_blocks
    mov ax, [U(df_dos_used)]
    call df_dos_blocks
    mov ax, [U(df_dos_available)]
    call df_dos_blocks
    call print_space
    mov ax, [U(df_dos_used)]
    mov bx, 100
    mul bx
    div word [U(df_dos_clusters)]
    test dx, dx
    jz .percentage
    inc ax
.percentage:
    call print_number
    mov al, '%'
    call print_char
    test byte [U(df_dos_options)], DF_INODES
    jz .done
    say df_dos_no_inodes
.done:
    say newline
    jmp ok
.unmounted:
    say df_dos_unmounted
    jmp .error
.unavailable:
    say df_dos_unavailable
.error:
    mov ax, 1
    ret

df_dos_blocks:
    push ax
    call print_space
    pop ax
    mul word [U(df_dos_units)]
    test byte [U(df_dos_options)], DF_KILOBYTES
    jz .print
    shr dx, 1
    rcr ax, 1
.print:
    jmp print_dword_six

df_dos_heading db "Filesystem ",0
df_dos_sector_label db "512-blocks",0
df_dos_kilobyte_label db "1K-blocks",0
df_dos_block_labels db " Used Avail Capacity",0
df_dos_inode_labels db " iused ifree %iused",0
df_dos_no_inodes db " - - -",0
df_dos_unmounted db "df: /dos is not mounted",13,10,0
df_dos_unavailable db "df: could not read DOS allocation table",13,10,0
df_dos_options db 0
df_dos_units dw 0
df_dos_clusters dw 0
df_dos_used dw 0
df_dos_available dw 0
