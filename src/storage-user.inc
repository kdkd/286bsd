%macro swapctl_user_code 0
cmd_swapctl:
    xor dx, dx
    cmp byte [si], 0
    je .run
    mov di, U(swap_on_arg)
    call same
    jne .off
    mov dx, 1
    jmp .run
.off:
    mov di, U(swap_off_arg)
    call same
    jne .out
    mov dx, 2
    jmp .run
.out:
    mov bx, U(swap_out_arg)
    call asm_prefix
    jc .usage
    call job_pid
    jc .usage
    mov dx, 3
.run:
    sys SYS_SWAPCTL
    test ax, ax
    jz .done
    say swapctl_error
    mov ax, 1
.done:
    ret
.usage:
    say swapctl_usage
    mov ax, 1
    ret

swap_on_arg db "on",0
swap_off_arg db "off",0
swap_out_arg db "out ",0
swapctl_usage db "usage: swapctl [on | off | out PID]",13,10,0
swapctl_error db "swapctl: check console privileges, device label or job state",13,10,0
%endmacro
%ifndef CF_COMMAND_OVERLAYS
swapctl_user_code
diskctl_user_code
%endif
