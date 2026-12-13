%macro help_code 0
cmd_help:
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(help_path)
    jmp cmd_cat
help_path db "/usr/share/man/man1/intro.1",0
%else
    say help_text
    jmp ok
help_text:
%ifdef CF_ROOT
    db "ls cd cat more man",13,10,0
%else
    db "Files: ls, cd, cat, more, edit. Manual: man command.",13,10,0
%endif
%endif
%endmacro

%macro spin_command_code 0
cmd_spin:
    sys SYS_SPIN
    cmp ax, -1
    je worker_error
    mov bx, ax
    jmp announce_job
%endmacro
