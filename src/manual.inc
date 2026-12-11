%ifdef CF_COMMAND_OVERLAYS
overlay_man:
%else
cmd_man:
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '-k'
    je .keyword
    cmp word [si], '-f'
    je .name
    mov byte [U(man_where)], 0
    cmp word [si], '-w'
    jne .section
    cmp byte [si+2], ' '
    jne .usage
    inc byte [U(man_where)]
    add si, 2
    call skip_spaces
.section:
    mov byte [U(man_section)], '1'
    mov byte [U(man_explicit)], 0
    mov al, [si]
    cmp al, '1'
    jb .topic
    cmp al, '9'
    ja .topic
    cmp byte [si+1], ' '
    jne .topic
    mov [U(man_section)], al
    inc byte [U(man_explicit)]
    add si, 2
    call skip_spaces
%else
    cmp word [si], '1 '
    jne .topic
    add si, 2
    call skip_spaces
%endif
.topic:
%ifndef CF_ROOT
    mov di, U(man_topic_cc)
    call same
    jne .shell
    say man_cc
    jmp ok
.shell:
    mov di, U(man_topic_sh)
    call same
    jne .intro
    say man_sh
    jmp ok
.intro:
    mov di, U(man_topic_intro)
    call same
    jne .reference
    say man_intro
    jmp ok
.reference:
%endif
    cmp byte [si], 0
    je .missing
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(man_section)], '1'
    jne .dup_section
    mov bx, U(man_command_aliases)
    call man_find_alias
    jnc .build_path
.dup_section:
    cmp byte [U(man_explicit)], 0
    je .alias
    cmp byte [U(man_section)], '2'
    jne .library_section
.alias:
    mov di, U(man_topic_dup2)
    call same
    jne .library_section
    mov si, U(man_topic_dup)
    mov byte [U(man_section)], '2'
    jmp .build_path
.library_section:
    cmp byte [U(man_explicit)], 0
    je .library_alias
    cmp byte [U(man_section)], '3'
    jne .build_path
.library_alias:
    mov bx, U(man_lib_aliases)
    call man_find_alias
    jc .build_path
    mov byte [U(man_section)], '3'
.build_path:
%endif
    push si
    mov si, U(man_directory)
    mov di, U(man_path)
    call copy_string
    dec di
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(man_section)]
    mov [di-2], al
%endif
    pop si
.topic_byte:
    lodsb
    test al, al
    jz .suffix
    cmp al, '/'
    je .missing
    cmp al, ' '
    je .missing
    cmp di, U(man_path)+FILE_NAME-3
    jae .missing
    stosb
    jmp .topic_byte
.suffix:
    mov ax, '.1'
%ifdef CF_COMMAND_OVERLAYS
    mov ah, [U(man_section)]
    mov [U(man_suffix)], di
%endif
    stosw
    mov byte [di], 0
.search:
    mov si, U(man_path)
%ifdef CF_ROOT
    call lookup_system
%ifdef CF_COMMAND_OVERLAYS
    jnc .show_page
%else
    jnc cmd_more
%endif
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(man_package_prefix)
    mov di, U(root_buffer_a)
    call copy_string
    dec di
    mov si, U(man_path)+man_base_size
    call copy_string
    mov si, U(root_buffer_a)
    call spool_stat
    jc .reference_page
    test ax, ax
    jnz .show_page
.reference_page:
    mov si, U(man_path)
%endif
    call source_find
%ifdef CF_COMMAND_OVERLAYS
    jc .next_section
    mov si, U(man_path)
    cmp byte [U(man_where)], 0
    jne .print_path
%else
    jc .missing
%endif
    say man_reference
    mov si, U(man_path)
%ifndef CF_COMMAND_OVERLAYS
    jmp cmd_more
%else
    jmp .page_text
.show_page:
    cmp byte [U(man_where)], 0
    je .page_text
.print_path:
    call print
    say newline
    jmp ok
.page_text:
    ; Pipes and file redirections read the page without the pager.
    mov ax, [U(pipe_stage)]
    or ax, [U(redirect_path)]
    jnz cmd_cat_raw
    cmp byte [U(pipe_input_active)], 0
    jne cmd_cat_raw
    jmp cmd_more
.next_section:
    cmp byte [U(man_explicit)], 0
    jne .missing
    inc byte [U(man_section)]
    mov al, [U(man_section)]
    cmp al, '9'
    ja .missing
    mov [U(man_path)+man_section_offset], al
    mov di, [U(man_suffix)]
    mov [di+1], al
    jmp .search
.keyword:
    mov al, GREP_INSENSITIVE
    jmp .index
.name:
    mov al, GREP_INSENSITIVE | GREP_NAME
.index:
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
.query:
    push ax
    call shell_path_word
    pop ax
    jc .usage
    cmp byte [si], 0
    jne .usage
    or al, GREP_MANUAL
    mov [U(grep_flags)], al
    mov [U(search_term)], dx
    mov si, U(man_index)
    jmp overlay_grep.file
.usage:
    say man_query_usage
    mov ax, 2
    ret
%endif
.missing:
    say man_missing
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
; Resolve a topic through a table of name and page pairs.
man_find_alias:
    mov di, [bx]
    test di, di
    jz .missing
    call same
    je .found
    add bx, 4
    jmp man_find_alias
.found:
    mov si, [bx+2]
    clc
    ret
.missing:
    stc
    ret

overlay_apropos:
    mov al, GREP_INSENSITIVE
    jmp overlay_man.query

overlay_whatis:
    mov al, GREP_INSENSITIVE | GREP_NAME
    jmp overlay_man.query
%endif

%macro manual_data 0
%ifndef CF_ROOT
man_topic_cc db "cc",0
man_topic_sh db "sh",0
man_topic_intro db "intro",0
man_cc db "CC(1)  286BSD General Commands",13,10
       db "cc [-o PATH] FILE.c builds native i286 code. It supports int locals,",13,10
       db "argc and argv, if, while, for (;;), and return. Library calls include",13,10
       db "puts, putchar, getchar, atoi, and strlen. Headers live in /usr/include.",13,10,0
man_sh db "SH(1)  286BSD General Commands",13,10
       db "File commands include cd pwd ls cat mkdir write append rm cp mv.",13,10
       db "jobs lists children. Use fg, bg, stop, kill, and wait with a PID.",13,10
       db "Pipes and redirection: ls /bin | grep sh; echo hello > /tmp/file.",13,10,0
man_intro db "INTRO(1)  286BSD General Commands",13,10
          db "Browse /bin, /sbin, /usr/bin and /etc. See also man sh and man cc.",13,10,0
%endif
man_missing db "No manual entry",13,10,0
man_reference db "FreeBSD 2.2.8 reference page",13,10,13,10,0
man_directory db "/usr/share"
man_base_size equ $-man_directory
              db "/man/man"
man_section_offset equ $-man_directory
              db "1/",0
%ifdef CF_COMMAND_OVERLAYS
man_package_prefix db "/spool",0
man_index db "/usr/share/man/whatis",0
man_topic_man db "man",0
man_topic_apropos db "apropos",0
man_topic_whatis db "whatis",0
man_topic_hexdump db "hexdump",0
man_topic_hd db "hd",0
man_topic_vis db "vis",0
man_topic_unvis db "unvis",0
man_topic_sum db "sum",0
man_topic_cksum db "cksum",0
man_topic_help db "help",0
man_topic_intro db "intro",0
man_topic_uname db "uname",0
man_topic_hostname db "hostname",0
man_topic_du db "du",0
man_topic_df db "df",0
man_topic_stty db "stty",0
man_topic_tty db "tty",0
man_topic_dup db "dup",0
man_topic_dup2 db "dup2",0
man_topic_malloc db "malloc",0
man_topic_free db "free",0
man_topic_calloc db "calloc",0
man_topic_realloc db "realloc",0
man_topic_fopen db "fopen",0
man_topic_feof db "feof",0
man_topic_ferror db "ferror",0
man_topic_clearerr db "clearerr",0
man_topic_fclose db "fclose",0
man_topic_fgetc db "fgetc",0
man_topic_fgets db "fgets",0
man_topic_getc db "getc",0
man_topic_ungetc db "ungetc",0
man_topic_fputc db "fputc",0
man_topic_putc db "putc",0
man_topic_fputs db "fputs",0
man_topic_fread db "fread",0
man_topic_fwrite db "fwrite",0
man_topic_fseek db "fseek",0
man_topic_ftell db "ftell",0
man_topic_rewind db "rewind",0
man_topic_printf db "printf",0
man_topic_fprintf db "fprintf",0
man_topic_snprintf db "snprintf",0
man_command_aliases:
    dw U(man_topic_apropos), U(man_topic_man)
    dw U(man_topic_whatis), U(man_topic_man)
    dw U(man_topic_hexdump), U(man_topic_hd)
    dw U(man_topic_unvis), U(man_topic_vis)
    dw U(man_topic_sum), U(man_topic_cksum)
    dw U(man_topic_help), U(man_topic_intro)
    dw U(man_topic_uname), U(man_topic_hostname)
    dw U(man_topic_du), U(man_topic_df)
    dw U(man_topic_stty), U(man_topic_tty)
    dw 0
man_lib_aliases:
    dw U(man_topic_free), U(man_topic_malloc)
    dw U(man_topic_calloc), U(man_topic_malloc)
    dw U(man_topic_realloc), U(man_topic_malloc)
    dw U(man_topic_fclose), U(man_topic_fopen)
    dw U(man_topic_feof), U(man_topic_fopen)
    dw U(man_topic_ferror), U(man_topic_fopen)
    dw U(man_topic_clearerr), U(man_topic_fopen)
    dw U(man_topic_fgetc), U(man_topic_fopen)
    dw U(man_topic_fgets), U(man_topic_fopen)
    dw U(man_topic_getc), U(man_topic_fopen)
    dw U(man_topic_ungetc), U(man_topic_fopen)
    dw U(man_topic_fputc), U(man_topic_fopen)
    dw U(man_topic_putc), U(man_topic_fopen)
    dw U(man_topic_fputs), U(man_topic_fopen)
    dw U(man_topic_fread), U(man_topic_fopen)
    dw U(man_topic_fwrite), U(man_topic_fopen)
    dw U(man_topic_fseek), U(man_topic_fopen)
    dw U(man_topic_ftell), U(man_topic_fopen)
    dw U(man_topic_rewind), U(man_topic_fopen)
    dw U(man_topic_printf), U(man_topic_snprintf)
    dw U(man_topic_fprintf), U(man_topic_snprintf)
    dw 0
man_no_match db "No matching manual entries",13,10,0
man_query_usage db "usage: man [-f NAME | -k KEYWORD | [-w] [SECTION] PAGE]",13,10
                db "       apropos KEYWORD | whatis NAME",13,10,0
man_section db '1'
man_explicit db 0
man_where db 0
man_suffix dw 0
%endif
%endmacro
