; Search from SI within rx_first..rx_last. Return the leftmost longest
; span as DX=start, BX=end. Each queue entry has a state and a start tag.
rx_find:
    mov [U(rx_pos)], si
    mov word [U(rx_best_start)], 0
    mov word [U(rx_queue)], U(rx_list_a)
    mov word [U(rx_tail)], U(rx_list_a)
    mov word [U(rx_other)], U(rx_list_b)
    call rx_advance_generation
.seed:
    mov ax, [U(rx_pos)]
    mov [U(rx_tag)], ax
    mov ax, [U(rx_entry)]
    call rx_span_closure
.consume:
    mov bx, [U(rx_pos)]
    cmp bx, [U(rx_last)]
    je .result
    mov al, [bx]
    mov [U(rx_input)], al
    mov [U(rx_folded)], al
    inc word [U(rx_pos)]
    call rx_swap_queues
.transition:
    cmp si, [U(rx_scan_end)]
    je .advance
    lodsw
    mov bx, ax
    lodsw
    mov [U(rx_tag)], ax
    cmp word [U(rx_best_start)], 0
    je .step
    cmp ax, [U(rx_best_start)]
    ja .advance
.step:
    call rx_byte_match
    jne .transition
    mov ax, [bx+RX_NEXT]
    call rx_span_closure
    jmp .transition
.advance:
    cmp word [U(rx_best_start)], 0
    je .seed
    mov ax, [U(rx_queue)]
    cmp ax, [U(rx_tail)]
    jne .consume
.result:
    mov bx, [U(rx_best_end)]
    mov dx, [U(rx_best_start)]
    cmp dx, 1                   ; Carry if no candidate was accepted.
    ret

; Finish one start's closure before admitting states from a later start.
; A generation stamp then ensures the first visit to each state has its
; earliest possible start. A later path at that state cannot win.
rx_span_closure:
    push si
    mov si, [U(rx_tail)]
    call rx_span_queue
.state:
    cmp si, [U(rx_tail)]
    je .done
    lodsw
    mov bx, ax
    add si, 2
    mov al, [bx+RX_KIND]
    cmp al, RX_SPLIT
    je .split
    cmp al, RX_JUMP
    je .follow
    cmp al, RX_ACCEPT
    je .accept
    ja .follow
    mov dx, [U(rx_pos)]
    cmp al, RX_BOL
    je .start
    cmp al, RX_EOL
    jne .state
    cmp dx, [U(rx_last)]
    je .follow
    jmp .state
.start:
    cmp dx, [U(rx_first)]
    jne .state
    jmp .follow
.split:
    mov ax, [bx+RX_ALT]
    call rx_span_queue
.follow:
    mov ax, [bx+RX_NEXT]
    call rx_span_queue
    jmp .state
.accept:
    mov ax, [U(rx_tag)]
    mov dx, [U(rx_pos)]
    cmp ax, dx
    jne .prefer
    cmp dx, [U(rx_skip_empty)]
    je .state
.prefer:
    cmp word [U(rx_best_start)], 0
    je .keep
    cmp ax, [U(rx_best_start)]
    ja .state
.keep:
    mov [U(rx_best_start)], ax
    mov [U(rx_best_end)], dx
    jmp .state
.done:
    pop si
    ret

rx_span_queue:
    push bx
    mov bx, ax
    mov dx, [U(rx_generation)]
    cmp [bx+RX_VISIT], dx
    je .done
    mov [bx+RX_VISIT], dx
    mov bx, [U(rx_tail)]
    mov [bx], ax
    mov dx, [U(rx_tag)]
    mov [bx+2], dx
    add word [U(rx_tail)], 4
.done:
    pop bx
    ret

rx_tag dw 0
rx_best_start dw 0
rx_best_end dw 0
rx_skip_empty dw 0

%include "regexp-capture.inc"
