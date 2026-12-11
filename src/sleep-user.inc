cmd_sleep:
    mov byte [U(sleep_bg)], 0
    call split_argument
    jc .seconds
    push si
    mov si, bx
    call skip_spaces
    mov di, U(flag_background)
    call same
    pop si
    jne .usage
    cmp word [U(pipe_stage)], 0
    jne pipeline_syntax
    cmp word [U(redirect_path)], 0
    jne pipeline_syntax
    mov byte [U(sleep_bg)], 1
.seconds:
%ifdef CF_COMMAND_OVERLAYS
    call sleep_duration
    jc .usage
%else
    call decimal_argument
    jc .usage
    cmp ax, SLEEP_MAX_SECONDS
    ja .usage
%endif
    mov bx, ax
    sys SYS_SLEEP_SPAWN
    cmp ax, -1
    je worker_error
    mov bx, ax
    cmp byte [U(sleep_bg)], 0
    jne announce_job
    jmp foreground
.usage:
    say sleep_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
; Convert seconds to PIT ticks. Round a partial hundredth upward, then
; allow for the partial tick when the wait begins.
sleep_duration:
    xor ax, ax
    cmp byte [si], '.'
    je .fraction
    call parse_decimal_count
    jc .bad
    test dx, dx
    jnz .bad
    cmp ax, SLEEP_MAX_SECONDS
    ja .bad
    imul ax, ax, byte 100
    cmp byte [si], '.'
    jne .end
.fraction:
    inc si
    xor dx, dx
    mov ch, 10
.digit:
    mov bl, [si]
    test bl, bl
    jz .rounded
    sub bl, '0'
    cmp bl, 9
    ja .bad
    inc si
    test ch, ch
    jz .tail
    xor bh, bh
    cmp ch, 1
    je .hundredth
    imul bx, bx, byte 10
    mov ch, 1
    jmp .add
.hundredth:
    xor ch, ch
.add:
    add ax, bx
    jmp .digit
.tail:
    or dl, bl
    jmp .digit
.rounded:
    cmp ch, 10
    je .bad
    test dl, dl
    jz .end
    inc ax
.end:
    cmp byte [si], 0
    jne .bad
    cmp ax, SLEEP_MAX_SECONDS*100
    ja .bad
    test ax, ax
    jz .done
    inc ax
.done:
    clc
    ret
.bad:
    stc
    ret
%endif

%macro sleep_data 0
%ifdef CF_COMMAND_OVERLAYS
sleep_usage db "usage: sleep SECONDS [ & ] (0-300 seconds, fractions accepted)",13,10,0
%else
sleep_usage db "usage: sleep SECONDS [ & ] (0-300 seconds)",13,10,0
%endif
sleep_bg db 0
%endmacro
