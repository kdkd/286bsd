; Read the first FAT one sector at a time so the scheduler can run while
; counting free clusters on a large disk.
df_dos:
    mov bx, DISKCTL_FAT_GEOMETRY
    sys SYS_DISKCTL
    cmp ax, -1
    je .unmounted
    push ax
    push cx
    inc ax                      ; The highest data cluster is count + 1.
    mov di, ax
    shr di, 8
    xor si, si
    xor dx, dx
.sector:
    mov bx, DISKCTL_FAT_FREE
    mov cx, si
    sys SYS_DISKCTL
    cmp ax, -1
    je .unavailable
    add dx, ax
    inc si
    cmp si, di
    jbe .sector
    pop cx
    pop ax
    sub ax, dx
    mov si, U(df_msdosfs)
    mov di, U(fat_root_path)
    jmp df_row
.unmounted:
    mov si, U(df_dos_unmounted)
    jmp df_missing
.unavailable:
    pop cx
    pop ax
    say df_dos_unavailable
    mov ax, 1
    ret

df_msdosfs db "msdosfs    ",0
df_dos_unmounted db "df: /mnt/dos is not mounted",13,10,0
df_dos_unavailable db "df: could not read DOS allocation table",13,10,0
