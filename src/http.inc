; One read-only HTTP connection on port 80. Spool files are shared only
; from the explicitly created /spool/www directory.
%define HTTP_REQUEST 0
%define HTTP_HEADERS 1
%define HTTP_BODY 2
%define HTTP_DONE 3

http_connected:
    mov ax, [ticks]
    mov [http_started], ax
    xor ax, ax
    mov [http_stage], al
    mov [http_cr], al
    mov [http_fin], al
    mov [http_head], al
    mov [http_used], ax
    mov [http_total], ax
    ret

http_peer_fin:
    mov byte [http_fin], 1
    ret

http_release:
    xor bx, bx
    xchg bx, [http_record]
    test bx, bx
    jz .done
    shr bx, 6
    dec byte [ss:SPOOL_REFS+bx-1]
.done:
    ret

http_poll:
    mov bp, http_socket
    cmp byte [bp+tcp_state], TCP_OPEN
    jne .done
    mov ax, [ticks]
    sub ax, [http_started]
    cmp ax, 3000
    jae tcp_reset
    mov al, [http_stage]
    cmp al, HTTP_BODY
    je http_pump
    ja .done
    mov cx, HTTP_LINE_SIZE
.next:
    call http_input_byte
    jc .empty
    inc word [http_total]
    cmp word [http_total], 2048
    ja http_bad_request
    cmp byte [http_cr], 0
    jne .newline
    cmp al, 13
    je .mark_cr
    cmp al, 9
    je .header_tab
    cmp al, 32
    jb http_bad_request
    cmp al, 126
    ja http_bad_request
    cmp byte [http_stage], HTTP_REQUEST
    jne .count
    mov bx, [http_used]
    cmp bx, HTTP_LINE_SIZE
    jae http_bad_request
    mov [ss:HTTP_LINE_OFFSET+bx], al
.count:
    inc word [http_used]
.again:
    loop .next
.done:
    ret
.header_tab:
    cmp byte [http_stage], HTTP_HEADERS
    je .count
    jmp http_bad_request
.mark_cr:
    mov byte [http_cr], 1
    jmp .again
.newline:
    cmp al, 10
    jne http_bad_request
    mov byte [http_cr], 0
    xor bx, bx
    xchg bx, [http_used]
    cmp byte [http_stage], HTTP_REQUEST
    jne .header
    mov byte [ss:HTTP_LINE_OFFSET+bx], 0
    mov byte [http_stage], HTTP_HEADERS
    jmp .again
.header:
    test bx, bx
    jnz .again
    jmp http_request
.empty:
    cmp byte [http_fin], 0
    je .done
    jmp http_bad_request

http_input_byte:
    cmp word [bp+input_count], 0
    je .empty
    push es
    mov ax, NETBUF_SEG
    mov es, ax
    mov bx, [bp+input_head]
    mov si, bx
    add si, [bp+tcp_buffer]
    mov al, [es:si+NETBUF_INPUT]
    pop es
    inc bx
    and bx, INPUT_SIZE-1
    mov [bp+input_head], bx
    dec word [bp+input_count]
    mov byte [bp+ack_needed], 1
    clc
    ret
.empty:
    stc
    ret

http_request:
    ; The stored line spans receive polls. Parse a copy in the transmit
    ; buffer, which the directory lookup leaves alone until the reply.
    push es
    push ds
    pop es
    mov si, HTTP_LINE_OFFSET
    mov di, http_request_line
    mov cx, HTTP_LINE_BYTES
    ss rep movsb
    pop es
    mov si, http_request_line
    cmp word [si], 'GE'
    jne .head
    cmp word [si+2], 'T '
    jne http_unsupported
    add si, 4
    jmp .path
.head:
    cmp word [si], 'HE'
    jne http_unsupported
    cmp word [si+2], 'AD'
    jne http_unsupported
    cmp byte [si+4], ' '
    jne http_unsupported
    add si, 5
    mov byte [http_head], 1
.path:
    cmp byte [si], '/'
    jne http_bad_request
    inc si
    mov bx, si
    cmp byte [si], '.'
    je http_missing
.name:
    lodsb
    cmp al, ' '
    je .version
    cmp al, '.'
    je .name
    cmp al, '-'
    je .name
    cmp al, '_'
    je .name
    cmp al, '0'
    jb .bad_name
    cmp al, '9'
    jbe .name
    or al, 0x20
    cmp al, 'a'
    jb .bad_name
    cmp al, 'z'
    jbe .name
.bad_name:
    jmp http_missing
.version:
    mov byte [si-1], 0
    cmp word [si], 'HT'
    jne http_bad_request
    cmp word [si+2], 'TP'
    jne http_bad_request
    cmp word [si+4], '/1'
    jne http_bad_request
    cmp byte [si+6], '.'
    jne http_bad_request
    mov al, [si+7]
    cmp al, '0'
    je .end
    cmp al, '1'
    jne http_bad_request
.end:
    cmp byte [si+8], 0
    jne http_bad_request
    cmp byte [bx], 0
    jne .lookup
    mov bx, http_index
.lookup:
    push es
    push bx
    mov si, http_directory
    call spool_select_directory
    pop si
    jc .absent
    call spool_find
    jc .absent
    call spool_is_directory
    jnz .absent
    mov ax, [es:di+SPOOL_LENGTH]
    pop es
    mov [http_length], ax
    mov word [http_offset], 0
    mov [http_record], bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    call http_type
    push si
    mov si, http_ok
    call tcp_put_string
    mov si, http_type_header
    call tcp_put_string
    pop si
    call tcp_put_string
    mov si, http_length_header
    call tcp_put_string
    mov ax, [http_length]
    call tcp_put_decimal
    mov si, http_end_header
    call tcp_put_string
    cmp byte [http_head], 0
    jne http_finish
    mov byte [http_stage], HTTP_BODY
    ret
.absent:
    pop es
    jmp http_missing

; Return a media type for common static files or a binary default.
http_type:
    xor bx, bx
.scan:
    lodsb
    cmp al, '.'
    jne .end
    mov bx, si
    jmp .scan
.end:
    test al, al
    jnz .scan
    test bx, bx
    jz .default
    push es
    push ds
    pop es
    mov si, bx
    mov bx, http_types
.next:
    mov di, [bx]
    test di, di
    jz .binary
    call vfs_name_equal
    je .found
    add bx, 4
    jmp .next
.found:
    mov si, [bx+2]
    pop es
    ret
.binary:
    pop es
.default:
    mov si, http_binary
    ret

http_pump:
    mov si, [http_offset]
    mov ax, [http_length]
    cmp si, ax
    jae http_finish
    mov cx, OUTPUT_SIZE
    sub cx, [bp+output_count]
    jcxz .done
    mov bx, [http_record]
    call spool_queue_tcp
    jc http_finish
    add [http_offset], ax
    mov ax, [ticks]
    mov [http_started], ax
.done:
    ret

http_unsupported:
    mov si, http_501
    jmp http_error
http_bad_request:
    mov si, http_400
    jmp http_error
http_missing:
    mov si, http_404
http_error:
    call tcp_put_string
    mov si, http_empty_header
    call tcp_put_string
http_finish:
    call http_release
    mov byte [http_stage], HTTP_DONE
    mov byte [bp+tcp_close], 1
    ret

http_directory db "www",0
http_index db "index.html",0
http_ok db "HTTP/1.0 200 OK",0
http_400 db "HTTP/1.0 400 Bad Request",0
http_404 db "HTTP/1.0 404 Not Found",0
http_501 db "HTTP/1.0 501 Not Implemented",0
http_type_header db 13,10,"Content-Type: ",0
http_length_header db 13,10,"Content-Length: ",0
http_empty_header db 13,10,"Content-Length: 0"
http_end_header db 13,10,"Connection: close",13,10,13,10,0
http_types dw http_html_ext,http_html,http_txt_ext,http_txt,http_css_ext,http_css
           dw http_gif_ext,http_gif,http_png_ext,http_png,0
http_html_ext db "html",0
http_txt_ext db "txt",0
http_css_ext db "css",0
http_gif_ext db "gif",0
http_png_ext db "png",0
http_html db "text/html",0
http_txt db "text/plain",0
http_css db "text/css",0
http_gif db "image/gif",0
http_png db "image/png",0
http_binary db "application/octet-stream",0

%macro http_bss 0
%ifdef CF_NATIVE_SOCKETS
; Leave the VFS and FAT names at the beginning of the transmit buffer.
http_request_line equ tx_packet+3*FILE_NAME
%if 3*FILE_NAME+HTTP_LINE_BYTES > TX_FRAME_BYTES
    %error Request line and filesystem names exceed transmit scratch
%endif
%else
http_request_line equ tx_packet
%endif
http_stage resb 1
http_cr resb 1
http_fin resb 1
http_head resb 1
http_used resw 1
http_total resw 1
http_started resw 1
http_record resw 1
http_length resw 1
http_offset resw 1
%endmacro
