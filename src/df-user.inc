%ifdef CF_COMMAND_OVERLAYS
%define DF_TMP 1
%define DF_HOME 2
%define DF_SPOOL 4
%endif

cmd_df:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(df_options)], 0
    mov byte [U(df_selection)], DF_TMP | DF_HOME | DF_SPOOL
.options:
    call skip_spaces
    cmp byte [si], 0
    je .ready
    cmp byte [si], '-'
    jne .path
    inc si
    cmp byte [si], ' '
    jbe .usage
.option:
    mov al, [si]
    cmp al, ' '
    jbe .options
    inc si
    cmp al, 'k'
    jne .inodes
    or byte [U(df_options)], DF_KILOBYTES
    jmp .option
.inodes:
    cmp al, 'i'
    jne .usage
    or byte [U(df_options)], DF_INODES
    jmp .option
.path:
    call shell_path_word
    jc .usage
    jnz .usage
    mov si, dx
    call resolve_path
    jc file_error
    mov di, U(fat_root_path)
    call same
    je .dos
    push si
    call file_kind
    pop si
    jc file_error
    mov di, U(fat_root_path)
    call df_contains_path
    jnc .dos
    mov di, U(spool_root_path)
    call df_contains_path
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
    jc .unavailable
.select:
    mov [U(df_selection)], al
    jmp df_blocks
.dos:
    mov cl, [U(df_options)]
    jmp df_dos
.unavailable:
    say df_no_statistics
    mov ax, 1
    ret
.usage:
    say df_usage
    mov ax, 2
    ret
.ready:
    cmp byte [U(df_options)], 0
    jne df_blocks
%endif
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

%ifdef CF_COMMAND_OVERLAYS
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

df_blocks:
    say df_filesystem_label
    test byte [U(df_options)], DF_KILOBYTES
    jnz .kilobytes
    say df_sector_label
    jmp .headings
.kilobytes:
    say df_kilobyte_label
.headings:
    say df_block_labels
    test byte [U(df_options)], DF_INODES
    jz .header_end
    say df_inode_labels
.header_end:
    say newline
    test byte [U(df_selection)], DF_TMP
    jz .home
    mov si, U(df_tmp)
    mov di, U(tmp_files)
    mov cx, SHARED_COUNT
    call .ram
.home:
    test byte [U(df_selection)], DF_HOME
    jz .spool
    mov si, U(df_home)
    mov di, U(files)
    mov cx, FILE_COUNT
    call .ram
.spool:
    test byte [U(df_selection)], DF_SPOOL
    jz ok
    mov bx, DISKCTL_SPOOL_COUNTS
    sys SYS_DISKCTL
    test ax, ax
    js ok
    mov [U(df_iused)], ax
    mov [U(df_ifree)], cx
    imul ax, ax, SPOOL_EXTENT_SECTORS
    imul dx, cx, SPOOL_EXTENT_SECTORS
    mov si, U(df_spool)
    jmp .units
.ram:
    call count_slots
    mov [U(df_iused)], ax
    mov [U(df_ifree)], dx
.units:
    test byte [U(df_options)], DF_KILOBYTES
    jz .row
    ; Each RAM slot has 512 bytes of payload space including its NUL.
    inc ax
    shr ax, 1
    shr dx, 1
.row:
    push ax
    push dx
    call print
    pop dx
    pop ax
    mov bx, ax
    add bx, dx
    push bx
    push ax
    push dx
    push ax
    mov ax, bx
    call df_block_number
    pop ax
    call df_block_number
    pop ax
    call df_block_number
    pop ax
    pop cx
    call df_print_capacity
    test byte [U(df_options)], DF_INODES
    jz .done
    mov ax, [U(df_iused)]
    call df_block_number
    mov ax, [U(df_ifree)]
    call df_block_number
    mov cx, [U(df_ifree)]
    mov ax, [U(df_iused)]
    add cx, ax
    call df_print_capacity
.done:
    say newline
    jmp ok

; AX is the used count, CX the total. Round the percentage up.
df_print_capacity:
    jcxz .print
    mov bx, 100
    mul bx
    dec cx
    add ax, cx
    adc dx, 0
    inc cx
    div cx
.print:
    call df_block_number
    mov al, '%'
    jmp print_char

df_block_number:
    mov cx, 8
    cmp ax, 10
    jb .padding
    dec cx
    cmp ax, 100
    jb .padding
    dec cx
    cmp ax, 1000
    jb .padding
    dec cx
    cmp ax, 10000
    jb .padding
    dec cx
.padding:
    push ax
    mov dx, U(df_separator)
    call write_span
    pop ax
    jmp print_number
%endif

%macro df_data 0
df_labels db "Filesystem            Used slots  Free slots",13,10,0
df_tmp db "/tmp                  ",0
df_home db "session home          ",0
df_separator db "           ",0
%ifdef CF_COMMAND_OVERLAYS
df_filesystem_label db "Filesystem            ",0
df_sector_label db "512-blocks",0
df_kilobyte_label db "1K-blocks",0
df_block_labels db "     Used    Avail Capacity",0
df_inode_labels db "    iused    ifree %iused",0
df_spool db "/spool                ",0
df_usage db "usage: df [-ik] [PATH]",13,10,0
df_no_statistics db "df: no allocation statistics for this path",13,10,0
df_options db 0
df_selection db 0
df_iused dw 0
df_ifree dw 0
%endif
%endmacro
