%define DNS_ALIAS_MAX 4
%define DNS_WIRE_NAME_MAX 255

; The question already matched the active lookup. Walk answer records by
; owner name, restarting the scan for a CNAME so record order is irrelevant.
dns_answer_scan:
    mov [dns_answer_start], si
    mov [dns_answer_end], bx
    mov ax, [rx_packet+DNS_PACKET+6]
    xchg al, ah
    mov [dns_answer_count], ax
    mov byte [dns_answer_hops], 0
    mov cx, [dns_length]
    mov [dns_target_len], cx
    push es
    push ds
    pop es
    push ds
    push ss
    pop ds
    mov si, DNS_NAME_OFFSET
    mov di, dns_target
    rep movsb
    pop ds
    pop es
.rescan:
    mov ax, [dns_answer_count]
    mov [dns_answer_left], ax
    mov si, [dns_answer_start]
.record:
    cmp word [dns_answer_left], 0
    je .no_address
    dec word [dns_answer_left]
    mov bx, [dns_answer_end]
    call dns_unpack_name
    jc .done
    mov di, si
    add di, 10
    jc .done
    cmp di, bx
    ja .done
    mov cx, [si+8]
    xchg cl, ch
    mov [dns_rdata], di
    mov [dns_rdlen], cx
    add di, cx
    jc .done
    cmp di, bx
    ja .done
    mov [dns_answer_next], di
    cmp word [si+2], 0x0100     ; IN
    jne .next
    mov cx, [dns_decoded_len]
    cmp cx, [dns_target_len]
    jne .next
    push si
    push es
    push ds
    pop es
    mov si, dns_name_work
    mov di, dns_target
    repe cmpsb
    pop es
    pop si
    jne .next
    cmp word [si], 0x0500       ; CNAME
    je .alias
    cmp word [si], 0x0100       ; A
    jne .next
    cmp word [dns_rdlen], 4
    jne .done
    mov si, [dns_rdata]
    mov ax, [si]
    mov [dns_result], ax
    mov ax, [si+2]
    mov [dns_result+2], ax
    mov byte [dns_status], DNS_ANSWER
.done:
    ret
.next:
    mov si, [dns_answer_next]
    jmp .record
.alias:
    mov si, [dns_rdata]
    cmp si, [dns_answer_next]
    jae .done
    call dns_unpack_name
    jc .done
    cmp si, [dns_answer_next]
    jne .done
    mov cx, [dns_decoded_len]
    cmp cx, 1
    jbe .empty
    cmp cx, DNS_NAME_BYTES
    ja .empty
    inc byte [dns_answer_hops]
    mov al, [dns_hops]
    add al, [dns_answer_hops]
    cmp al, DNS_ALIAS_MAX
    ja .empty
    mov [dns_target_len], cx
    push es
    push ds
    pop es
    mov si, dns_name_work
    mov di, dns_target
    rep movsb
    pop es
    jmp .rescan
.no_address:
    cmp byte [dns_answer_hops], 0
    je .empty
    ; Query the last canonical name when the answer supplied aliases only.
    ; Keep the resolver, owner, and original lookup deadline.
    mov al, [dns_answer_hops]
    add [dns_hops], al
    mov cx, [dns_target_len]
    mov [dns_length], cx
    push es
    push ss
    pop es
    mov si, dns_target
    mov di, DNS_NAME_OFFSET
    rep movsb
    pop es
    inc word [dns_id]
    mov word [dns_retry_at], 0
    ret
.empty:
    mov byte [dns_status], DNS_EMPTY
    ret

; Decode a wire name starting at SI, bounded by BX. Output a lowercase
; wire name and the end of the original encoding, before any pointer hop.
dns_unpack_name:
    mov di, dns_name_work
    mov word [dns_encoded_end], 0
    mov byte [dns_pointer_budget], 16
.label:
    cmp si, bx
    jae .bad
    lodsb
    test al, al
    jz .finish
    cmp al, 63
    ja .pointer
    xor ah, ah
    mov cx, ax
    mov dx, si
    add dx, cx
    jc .bad
    cmp dx, bx
    ja .bad
    mov dx, di
    add dx, cx
    jc .bad
    cmp dx, dns_name_work+DNS_WIRE_NAME_MAX-2
    ja .bad
    mov [di], al
    inc di
.letter:
    lodsb
    cmp al, 'A'
    jb .store
    cmp al, 'Z'
    ja .store
    or al, 0x20
.store:
    mov [di], al
    inc di
    loop .letter
    jmp .label
.pointer:
    cmp al, 0xc0
    jb .bad
    cmp si, bx
    jae .bad
    dec byte [dns_pointer_budget]
    jz .bad
    and al, 0x3f
    mov ah, al
    mov al, [si]
    inc si
    cmp word [dns_encoded_end], 0
    jne .target
    mov [dns_encoded_end], si
.target:
    add ax, rx_packet+DNS_PACKET
    jc .bad
    cmp ax, rx_packet+DNS_PACKET+12
    jb .bad
    lea dx, [si-2]
    cmp ax, dx
    jae .bad
    mov si, ax
    jmp .label
.finish:
    mov [di], al
    lea ax, [di+1-dns_name_work]
    mov [dns_decoded_len], ax
    cmp word [dns_encoded_end], 0
    je .done
    mov si, [dns_encoded_end]
.done:
    clc
    ret
.bad:
    stc
    ret

%macro dns_answer_bss 0
dns_hops resb 1
dns_answer_hops resb 1
dns_pointer_budget resb 1
dns_answer_start resw 1
dns_answer_end resw 1
dns_answer_count resw 1
dns_answer_left resw 1
dns_answer_next resw 1
dns_rdata resw 1
dns_rdlen resw 1
dns_encoded_end resw 1
dns_decoded_len resw 1
dns_target_len resw 1
dns_name_work resb DNS_WIRE_NAME_MAX
dns_target resb DNS_NAME_BYTES
%endmacro
