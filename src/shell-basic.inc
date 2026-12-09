%macro help_code 0
cmd_help:
    say help_text
    jmp ok
help_text:
%ifdef CF_COMMAND_OVERLAYS
    db "Files: ls, cd, pwd, cat, less, cp, mv, rm",13,10
    db "Editors: vi, edit, ed",13,10
    db "System: uname, dmesg, df, ps, top, w",13,10
    db "Build: cc, as, make, srcmount",13,10
%ifdef CF_NATIVE_SOCKETS
    db "Network: ifconfig, ping, netstat, tftp",13,10
%endif
    db "Manuals: man command, apropos topic",13,10,0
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
