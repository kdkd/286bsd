%macro help_code 0
cmd_help:
    say help_text
    jmp ok
help_text:
%ifdef CF_COMMAND_OVERLAYS
    db "Start with less README.",13,10
    db "Browse with ls and cd. Edit with vi or ed.",13,10
    db "Check dmesg, df, and top.",13,10
    db "Build with cc, as, and make.",13,10
%ifdef CF_NATIVE_SOCKETS
    db "Try ping, host, or tftp for networking.",13,10
%endif
    db "Try fortune or reversi. Use man or apropos.",13,10,0
%elifdef CF_ROOT
    db "ls cd cat more man",13,10,0
%else
    db "Files: ls, cd, cat, more, edit. Manual: man command.",13,10,0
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
