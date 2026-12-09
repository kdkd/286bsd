%macro help_code 0
cmd_help:
    say help_text
    jmp ok
help_text db "See man sh.",13,10,0
%endmacro

%macro spin_command_code 0
cmd_spin:
    sys SYS_SPIN
    cmp ax, -1
    je worker_error
    mov bx, ax
    jmp announce_job
%endmacro
