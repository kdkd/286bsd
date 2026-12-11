; Replay one selected span to recover a replacement group. The search
; for the whole match stays leftmost-longest. Within that span, visit
; alternatives in source order and try repetition before its exit.
; Each queued state holds a pointer and the requested group's two ends.
; Group numbering is independent of the order of replacement references.
rx_capture:
    sub al, '0'
    mov [U(rx_capture_group_id)], al
    mov word [U(rx_capture_start)], 0
    mov word [U(rx_capture_end)], 0
    mov ax, [U(sed_match_start)]
    mov [U(rx_pos)], ax
    mov word [U(rx_queue)], U(rx_list_a)
    mov word [U(rx_tail)], U(rx_list_a)
    mov word [U(rx_other)], U(rx_capture_queue)
    call rx_advance_generation
    xor dx, dx
    xor cx, cx
    mov bx, [U(rx_entry)]
    call rx_capture_closure
.consume:
    mov bx, [U(rx_pos)]
    cmp bx, [U(rx_skip_empty)]
    je .done
    mov al, [bx]
    mov [U(rx_input)], al
    mov [U(rx_folded)], al
    inc word [U(rx_pos)]
    call rx_swap_queues
.transition:
    cmp si, [U(rx_scan_end)]
    je .consume
    lodsw
    mov bx, ax
    call rx_byte_match
    jne .next
    mov dx, [si]
    mov cx, [si+2]
    mov bx, [bx+RX_NEXT]
    call rx_capture_closure
.next:
    add si, 4
    jmp .transition
.done:
    mov dx, [U(rx_capture_start)]
    mov cx, [U(rx_capture_end)]
    sub cx, dx
    ret

; BX is the next state. DX and CX are the capture ends on this path.
; Finish each preferred path before visiting its deferred alternative.
; Pending alternatives grow backward from the end of the output queue.
; Each queued byte transition and each pending split has a distinct
; visited state, so the two sets fit in RX_MAX entries together.
rx_capture_closure:
    push bp
    mov bp, [U(rx_queue)]
    add bp, RX_MAX*6
.state:
    mov ax, [U(rx_generation)]
    cmp [bx+RX_VISIT], ax
    je .done
    mov [bx+RX_VISIT], ax
    mov al, [bx+RX_KIND]
    cmp al, RX_SPLIT
    je .split
    cmp al, RX_JUMP
    je .follow
    cmp al, RX_BOL
    je .start_anchor
    cmp al, RX_EOL
    je .end_anchor
    cmp al, RX_ACCEPT
    je .accept
    ja .capture
    mov di, [U(rx_tail)]
    mov [di], bx
    mov [di+2], dx
    mov [di+4], cx
    add word [U(rx_tail)], 6
.done:
    mov di, [U(rx_queue)]
    add di, RX_MAX*6
    cmp bp, di
    je .return
    mov bx, [ds:bp]
    mov dx, [ds:bp+2]
    mov cx, [ds:bp+4]
    add bp, 6
    jmp .state
.return:
    pop bp
    ret
.split:
    sub bp, 6
    mov ax, [bx+RX_NEXT]
    mov [ds:bp], ax
    mov [ds:bp+2], dx
    mov [ds:bp+4], cx
    mov bx, [bx+RX_ALT]
    jmp .state
.start_anchor:
    mov ax, [U(rx_first)]
    jmp .anchor
.end_anchor:
    mov ax, [U(rx_last)]
.anchor:
    cmp ax, [U(rx_pos)]
    jne .done
.follow:
    mov bx, [bx+RX_NEXT]
    jmp .state
.accept:
    mov ax, [U(rx_pos)]
    cmp ax, [U(rx_skip_empty)]
    jne .done
    mov [U(rx_capture_start)], dx
    mov [U(rx_capture_end)], cx
    jmp .done
.capture:
    mov ah, [U(rx_capture_group_id)]
    cmp al, RX_CAPTURE_OPEN
    jne .close
    cmp ah, [bx+RX_BYTE]
    je .open
    jb .follow
    cmp ah, [bx+RX_ALT]
    ja .follow
    xor dx, dx
    xor cx, cx
    jmp .follow
.open:
    mov dx, [U(rx_pos)]
    jmp .follow
.close:
    cmp ah, [bx+RX_BYTE]
    jne .follow
    mov cx, [U(rx_pos)]
    jmp .follow

rx_capture_group_id db 0
rx_capture_start dw 0
rx_capture_end dw 0
; The other capture queue spans the two ordinary regex queues.
rx_capture_queue times RX_MAX*6 db 0
