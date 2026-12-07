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
    push dx
    call print_number
    say df_separator
    pop ax
    call print_number
    say newline
    ret

%macro df_data 0
df_labels db "Filesystem            Used slots  Free slots",13,10,0
df_tmp db "/tmp                  ",0
df_home db "session home          ",0
df_separator db "           ",0
%endmacro
