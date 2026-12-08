cmd_df:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '-k'
    jne .slots
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    je df_blocks
    say df_usage
    mov ax, 2
    ret
.slots:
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
df_blocks:
    say df_block_labels
    mov si, U(df_tmp)
    mov di, U(tmp_files)
    mov cx, SHARED_COUNT
    call .ram
    mov si, U(df_home)
    mov di, U(files)
    mov cx, FILE_COUNT
    call .ram
    mov bx, DISKCTL_SPOOL_COUNTS
    sys SYS_DISKCTL
    test ax, ax
    js ok
    imul ax, ax, (SPOOL_MAX+1)/1024
    imul dx, cx, (SPOOL_MAX+1)/1024
    mov si, U(df_spool)
    jmp .row
.ram:
    call count_slots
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
    mov bx, 100
    mul bx
    dec cx
    add ax, cx
    adc dx, 0
    inc cx
    div cx
    call df_block_number
    say df_percent
    jmp ok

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
df_block_labels db "Filesystem            1K-blocks     Used    Avail Capacity",13,10,0
df_spool db "/spool                ",0
df_percent db "%",13,10,0
df_usage db "usage: df [-k]",13,10,0
%endif
%endmacro
