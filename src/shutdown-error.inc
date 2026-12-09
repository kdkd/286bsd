shutdown_failure:
    say shutdown_error
    mov ax, 1
    ret

shutdown_error db "halt/reboot: check console, disk or keyboard",13,10,0
