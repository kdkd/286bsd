%ifdef CF_COMMAND_OVERLAYS
%define DF_ROOT 1
%define DF_TMP 2
%define DF_HOME 4
%define DF_SPOOL 8
%define DF_DOS 16
%define DF_ALL (DF_ROOT | DF_TMP | DF_HOME | DF_SPOOL | DF_DOS)
%define DF_KILOBYTES 1
%define DF_INODES 2
%define DF_HUMAN 4
%define DF_SLOTS 1
%define DF_ROUND_USED 2

cmd_df:
    mov byte [U(df_options)], 0
    mov byte [U(df_selection)], DF_ALL
    mov byte [U(df_type_mask)], 255
    mov byte [U(df_header_pending)], 1
    mov byte [U(df_status)], 0
.options:
    call skip_spaces
    cmp byte [si], 0
    je .ready
    cmp byte [si], '-'
    jne .path
    cmp word [si], '--'
    je .end_options
    inc si
    cmp byte [si], ' '
    jbe .usage
.option:
    mov al, [si]
    cmp al, ' '
    jbe .options
    inc si
    cmp al, 'k'
    je .kilobytes
    cmp al, 'b'
    je .sectors
    cmp al, 'h'
    je .human
    cmp al, 't'
    je .types
    cmp al, 'i'
    jne .usage
    or byte [U(df_options)], DF_INODES
    jmp .option
.kilobytes:
    and byte [U(df_options)], ~DF_HUMAN
    or byte [U(df_options)], DF_KILOBYTES
    jmp .option
.sectors:
    and byte [U(df_options)], ~(DF_KILOBYTES | DF_HUMAN)
    jmp .option
.human:
    and byte [U(df_options)], ~DF_KILOBYTES
    or byte [U(df_options)], DF_HUMAN
    jmp .option
.types:
    cmp byte [U(df_type_mask)], 255
    jne .usage
    call skip_spaces
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call df_parse_types
    pop si
    jc .usage
    mov [U(df_type_mask)], al
    jmp .options
.end_options:
    add si, 2
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    cmp byte [si], 0
    je .ready
.path:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call .operand
    pop si
    or [U(df_status)], al
    cmp byte [si], 0
    jne .path
    xor ax, ax
    mov al, [U(df_status)]
    ret
.operand:
    call resolve_path
    jc file_error
    mov di, U(fat_root_path)
    call same
    mov al, DF_DOS
    je .select
    push si
    call file_kind
    pop si
    jc file_error
    mov di, U(fat_root_path)
    call df_contains_path
    mov al, DF_DOS
    jnc .select
    call spool_stat
    mov al, DF_SPOOL
    jnc .select
    mov di, U(tmp_dir)
    call df_contains_path
    mov al, DF_TMP
    jnc .select
    push si
    call identity
    mov di, [di+2]
    pop si
    call df_contains_path
    mov al, DF_HOME
    jnc .select
    mov al, DF_ROOT
.select:
    mov [U(df_selection)], al
.ready:
    mov al, [U(df_selection)]
    and al, [U(df_type_mask)]
    mov [U(df_visible)], al
    test al, DF_ROOT
    jz .tmp
    call df_root
    test ax, ax
    jnz .done
.tmp:
    test byte [U(df_visible)], DF_TMP
    jz .home
    mov di, U(tmp_files)
    mov cx, SHARED_COUNT
    call count_slots
    mov di, U(tmp_dir)
    call df_ram
.home:
    test byte [U(df_visible)], DF_HOME
    jz .spool
    call identity
    push word [di+2]
    mov di, U(files)
    mov cx, FILE_COUNT
    call count_slots
    pop di
    call df_ram
.spool:
    test byte [U(df_visible)], DF_SPOOL
    jz .dos
    call df_spool
    test ax, ax
    jnz .done
.dos:
    test byte [U(df_visible)], DF_DOS
    jnz df_dos
    jmp ok
.done:
    ret
.usage:
    say df_usage
    mov ax, 2
    ret

; Decode a comma-separated list. A leading "no" inverts the result.
df_parse_types:
    push bp
    xor dx, dx
    cmp word [si], 'no'
    jne .item
    mov dh, DF_ALL
    add si, 2
.item:
    cmp byte [si], 0
    je .invalid
    cmp byte [si], ','
    je .invalid
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz .last
    cmp al, ','
    je .split
    inc bx
    jmp .scan
.split:
    mov byte [bx], 0
    inc bx
    jmp short .match
.last:
    xor bx, bx
.match:
    mov bp, U(df_type_table)
.lookup:
    mov di, [ds:bp]
    test di, di
    jz .next
    call same
    je .select
    add bp, 3
    jmp .lookup
.select:
    or dl, [ds:bp+2]
.next:
    mov si, bx
    test bx, bx
    jnz .item
    mov al, dl
    xor al, dh
    pop bp
    ret
.invalid:
    pop bp
    stc
    ret

; Test the directory itself and then its children, leaving SI intact.
df_contains_path:
    call same
    je .exact
    push si
    call match_child
    pop si
    ret
.exact:
    clc
    ret

df_root:
    mov bx, DISKCTL_ROOT_BLOCKS
    sys SYS_DISKCTL
    cmp ax, -1
    je .absent
    xor dx, dx
    mov cx, 1
    mov si, U(df_cfroot)
    mov di, U(df_root_path)
    jmp df_row
.absent:
    mov si, U(df_root_missing)
    jmp df_missing

df_ram:
    mov cx, ((DF_SLOTS | DF_ROUND_USED) << 8) | 1
    mov si, U(df_ramfs)
    jmp df_row

df_spool:
    mov bx, DISKCTL_SPOOL_COUNTS
    sys SYS_DISKCTL
    cmp ax, -1
    je .absent
    mov dx, cx
    mov cx, (DF_SLOTS << 8) | SPOOL_EXTENT_SECTORS
    mov si, U(df_usrfs)
    mov di, U(df_usr_path)
    jmp df_row
.absent:
    mov si, U(df_spool_missing)
    jmp df_missing

df_missing:
    cmp byte [U(df_selection)], DF_ALL
    je ok
    call print
    mov ax, 1
    ret

df_header:
    say df_filesystem_label
    mov si, U(df_human_label)
    test byte [U(df_options)], DF_HUMAN
    jnz .blocks
    mov si, U(df_sector_label)
    test byte [U(df_options)], DF_KILOBYTES
    jz .blocks
    mov si, U(df_kilobyte_label)
.blocks:
    call print
    say df_block_labels
    test byte [U(df_options)], DF_INODES
    jz .mount
    say df_inode_labels
.mount:
    say df_mount_label
    ret

; AX and DX count used and available allocation units. CL is sectors per
; unit, CH the row flags, SI the padded source and DI the mount path.
df_row:
    mov [U(df_used)], ax
    mov [U(df_free)], dx
    mov [U(df_row_flags)], ch
    xor ch, ch
    mov [U(df_units)], cx
    push di
    cmp byte [U(df_header_pending)], 0
    je .source
    mov byte [U(df_header_pending)], 0
    push si
    call df_header
    pop si
.source:
    call print
    mov ax, [U(df_used)]
    add ax, [U(df_free)]
    xor cx, cx
    call df_blocks
    mov ax, [U(df_used)]
    xor cx, cx
    test byte [U(df_row_flags)], DF_ROUND_USED
    jz .used
    inc cx
.used:
    call df_blocks
    mov ax, [U(df_free)]
    xor cx, cx
    call df_blocks

    mov ax, [U(df_used)]
    mov cx, ax
    add cx, [U(df_free)]
    jcxz .capacity
    mov bx, 100
    mul bx
    div cx
    test dx, dx
    jz .capacity
    inc ax
.capacity:
    push ax
    mov cx, 8
    call df_percent
    pop ax
    test byte [U(df_options)], DF_INODES
    jz .mount
    test byte [U(df_row_flags)], DF_SLOTS
    jz .no_inodes
    push ax
    mov ax, [U(df_used)]
    call df_inode_count
    mov ax, [U(df_free)]
    call df_inode_count
    pop ax
    mov cx, 6
    call df_percent
    jmp .mount
.no_inodes:
    say df_no_inodes
.mount:
    say df_mount_space
    pop si
    call print
    say newline
    jmp ok

; CX is one for the used RAM count and zero for all other columns.
df_blocks:
    mul word [U(df_units)]
    test byte [U(df_options)], DF_HUMAN
    jnz df_human_blocks
    test byte [U(df_options)], DF_KILOBYTES
    jz .print
    add ax, cx
    adc dx, 0
    shr dx, 1
    rcr ax, 1
.print:
    mov cx, 10
    jmp pager_dword_field

; Format DX:AX 512-byte sectors in a ten-column field. BX carries the
; high fraction bits for integer rounding.
df_human_blocks:
    mov [U(df_human_raw)], ax
    mov [U(df_human_raw)+2], dx
    mov di, U(df_suffixes)
    test dx, dx
    jnz .kib
    cmp ax, 2
    jae .kib
    shl ax, 9
    jmp .whole
.kib:
    inc di
    mov byte [U(df_human_shift)], 1
    xor bx, bx
    shr dx, 1
    rcr ax, 1
    rcr bx, 1
    shr bx, 6
.scale:
    test dx, dx
    jnz .shift
    cmp ax, 1024
    jb .round
.shift:
    inc di
    add byte [U(df_human_shift)], 10
    mov bx, ax
    and bx, 1023
    shr ax, 10
    mov cx, dx
    shl cx, 6
    or ax, cx
    shr dx, 10
    jmp .scale
.round:
    cmp ax, 10
    jae .round_whole
    ; Multiply the original sector count by ten into DX:SI:AX. Shift to
    ; the chosen unit and use the last discarded bit to round the tenth.
    mov bx, 10
    mov ax, [U(df_human_raw)]
    mul bx
    mov cx, dx
    mov si, ax
    mov ax, [U(df_human_raw)+2]
    mul bx
    add ax, cx
    adc dx, 0
    xchg ax, si
    xor cx, cx
    mov cl, [U(df_human_shift)]
.tenths:
    shr dx, 1
    rcr si, 1
    rcr ax, 1
    loop .tenths
    adc ax, 0
    xor dx, dx
    div bx
    mov bx, dx
    cmp ax, 10
    jb .decimal
    jmp .whole
.round_whole:
    cmp bx, 512
    jb .whole
    inc ax
    cmp ax, 1024
    jb .whole
    inc di
    mov ax, 1
    xor bx, bx
.decimal:
    push word [di]
    push bx
    mov cx, 7
    xor dx, dx
    call pager_dword_field
    mov al, '.'
    call print_char
    pop ax
    add al, '0'
    call print_char
    jmp .suffix
.whole:
    push word [di]
    mov cx, 9
    xor dx, dx
    call pager_dword_field
.suffix:
    pop ax
    jmp print_char

df_inode_count:
    mov cx, 6
    xor dx, dx
    jmp pager_dword_field

df_percent:
    xor dx, dx
    call pager_dword_field
    mov al, '%'
    jmp print_char

%include "df-dos.inc"
%else
cmd_df:
    say df_labels
    say df_tmp
    mov di, U(tmp_files)
    mov cx, SHARED_COUNT
    call slots_used
    say df_home
    mov di, U(files)
    mov cx, FILE_COUNT
    call slots_used
%ifdef CF_ROOT
    mov bx, 5
    sys SYS_DISKCTL
    ret
%else
    jmp ok
%endif

slots_used:
    call count_slots
    push dx
    call print_number
    say df_separator
    pop ax
    call print_number
    say newline
    ret
%endif

count_slots:
    mov dx, cx
    xor ax, ax
.next:
    cmp byte [di], 0
    je .skip
    inc ax
.skip:
    add di, FILE_SIZE
    loop .next
    sub dx, ax
    ret

%macro df_data 0
%ifdef CF_COMMAND_OVERLAYS
df_filesystem_label db "Filesystem ",0
df_sector_label db "512-blocks",0
df_kilobyte_label db " 1K-blocks",0
df_human_label db "      Size",0
df_suffixes db "BKMGT",0
df_block_labels db "      Used     Avail Capacity",0
df_inode_labels db " iused ifree %iused",0
df_mount_label db "  Mounted on",13,10,0
df_mount_space db "  ",0
df_no_inodes db "     -     -      -",0
df_cfroot db "cfroot     ",0
df_ramfs db "ramfs      ",0
df_usrfs db "usrfs      ",0
df_usr_path db "/usr",0
df_root_path db "/",0
df_type_cfroot db "cfroot",0
df_type_ramfs db "ramfs",0
df_type_usrfs db "usrfs",0
df_type_msdosfs db "msdosfs",0
df_type_table:
    dw U(df_type_cfroot)
    db DF_ROOT
    dw U(df_type_ramfs)
    db DF_TMP | DF_HOME
    dw U(df_type_usrfs)
    db DF_SPOOL
    dw U(df_type_msdosfs)
    db DF_DOS
    dw 0
df_usage db "usage: df [-bhik] [-t TYPE[,TYPE...]] [PATH ...]",13,10,0
df_root_missing db "df: / has no mounted CF file data",13,10,0
df_spool_missing db "df: /usr is not mounted",13,10,0
df_options db 0
df_selection db 0
df_type_mask db 0
df_visible db 0
df_header_pending db 0
df_status db 0
df_used dw 0
df_free dw 0
df_units dw 0
df_row_flags db 0
df_human_raw dd 0
df_human_shift db 0
%else
df_labels db "Filesystem            Used slots  Free slots",13,10,0
df_tmp db "/tmp                  ",0
df_home db "session home          ",0
df_separator db "           ",0
%endif
%endmacro
