%ifndef CF_COMMAND_OVERLAYS
%include "stty.inc"
%endif

print_term:
    mov dx, U(terminal_name)
    sys SYS_TERMNAME
    say terminal_name
    ret

%ifdef CF_COMMAND_OVERLAYS
cmd_less:
    mov al, 1
    jmp pager_start
%endif

cmd_more:
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
pager_start:
    mov [U(page_less)], al
    jmp cmd_more_interactive
%else
    cmp byte [U(pipe_input_active)], 0
    jne cmd_cat
    cmp word [U(pipe_stage)], 0
    jne cmd_cat
    cmp word [U(redirect_path)], 0
    jne cmd_cat
%include "pager.inc"
%endif

%ifdef CF_COMMAND_OVERLAYS
page_less db 0
%endif
%ifndef CF_COMMAND_OVERLAYS
pager_data
%endif
