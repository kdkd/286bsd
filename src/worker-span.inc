; AX is an address and CX a byte length in the current worker.
worker_span:
    mov bx, [current]
    mov dx, ax
    add dx, cx
    jc .invalid
    cmp dx, [user_sizes+bx]
    ja .invalid
    mov es, [user_alias+bx]
    clc
    ret
.invalid:
    stc
    ret
