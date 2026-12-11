; Single anonymous FTP service, using the same TCP machinery as
; Telnet. A passive data socket is accepted only from the control peer.
%ifdef NO_NIC
ftp_connected:
ftp_detach:
ftp_poll:
    ret

%macro ftp_bss 0
ftp_armed resb 1
%endmacro
%else
%define FTP_IDLE 0
%define FTP_WAIT 1
%define FTP_SEND 2
%define FTP_FINISH 3
%define FTP_UPLOAD_WAIT 4
%define FTP_RECEIVE 5
%define FTP_UPLOAD_FAIL 6
%define FTP_FILE_CF 3
%define FTP_LIST_CF 4
%define FTP_INCOMING 4
%if FTP_STORE_BYTES < FILE_CAPACITY || FTP_STORE_BYTES < INPUT_SIZE
    %error FTP buffer is too small for a file or one TCP input block
%endif

ftp_connected:
    cmp bp, ftp_control
    jne .data
    mov byte [ftp_login], 0
    mov byte [ftp_directory], 0
    mov byte [ftp_line_size], 0
    mov byte [ftp_overflow], 0
%ifdef CF_SPLIT_SHELL
    mov word [ftp_restart], 0
%endif
    mov si, ftp_greeting
    jmp ftp_reply
.data:
    cmp byte [ftp_stage], FTP_UPLOAD_WAIT
    jne .download
    mov byte [ftp_stage], FTP_RECEIVE
    ret
.download:
    cmp byte [ftp_stage], FTP_WAIT
    jne .done
    mov byte [ftp_stage], FTP_SEND
.done:
    ret

ftp_detach:
%ifdef CF_SPLIT_SHELL
    call ftp_cf_release
%endif
    cmp bp, ftp_control
    jne .data
    mov byte [ftp_armed], 0
    mov byte [ftp_stage], FTP_IDLE
    mov di, ftp_data
    jmp tcp_clear
.data:
    mov byte [ftp_armed], 0
    cmp byte [ftp_stage], FTP_FINISH
    je .finished
    cmp byte [ftp_stage], FTP_IDLE
    je .done
    cmp byte [ftp_stage], FTP_UPLOAD_FAIL
    je .upload_failed
    mov si, ftp_aborted
    jmp .reply
.upload_failed:
    mov si, [ftp_upload_reply]
    jmp .reply
.finished:
    mov si, ftp_complete
.reply:
    mov byte [ftp_stage], FTP_IDLE
    push bp
    mov bp, ftp_control
    cmp byte [bp+tcp_state], TCP_OPEN
    jne .restore
    call ftp_reply
.restore:
    pop bp
.done:
    ret

ftp_poll:
    mov bp, ftp_control
    cmp byte [bp+tcp_state], TCP_OPEN
    jne .done
    cmp byte [bp+tcp_close], 0
    jne .done
    cmp word [bp+output_count], OUTPUT_SIZE-160
    ja .transfer
    mov cx, 96
.next:
    cmp word [bp+input_count], 0
    je .transfer
    mov si, [bp+input_head]
    push si
    push es
    mov ax, NETBUF_SEG
    mov es, ax
    add si, [bp+tcp_buffer]
    mov al, [es:si+NETBUF_INPUT]
    pop es
    pop si
    inc si
    and si, INPUT_SIZE-1
    mov [bp+input_head], si
    dec word [bp+input_count]
    cmp word [bp+input_count], INPUT_SIZE-1
    jne .character
    mov byte [bp+ack_needed], 1
.character:
    cmp al, 13
    je .continue
    cmp al, 10
    je .execute
    cmp al, 32
    jb .invalid
    cmp al, 126
    ja .invalid
    xor bx, bx
    mov bl, [ftp_line_size]
    cmp bl, FTP_LINE
    jae .invalid
    mov [ss:FTP_LINE_OFFSET+bx], al
    inc byte [ftp_line_size]
    jmp .continue
.invalid:
    mov byte [ftp_overflow], 1
.continue:
    loop .next
    jmp .transfer
.execute:
    xor bx, bx
    mov bl, [ftp_line_size]
    mov byte [ss:FTP_LINE_OFFSET+bx], 0
    mov byte [ftp_line_size], 0
    cmp byte [ftp_overflow], 0
    jne .reject
    ; TCP input has already been copied out of receive scratch.
    push ds
    push ss
    pop ds
    mov si, FTP_LINE_OFFSET
    mov di, rx_packet
    mov cx, bx
    inc cx
    rep movsb
    pop ds
    call ftp_command
    jmp .transfer
.reject:
    mov byte [ftp_overflow], 0
%ifdef CF_SPLIT_SHELL
    mov word [ftp_restart], 0
%endif
    mov si, ftp_syntax
    call ftp_reply
.transfer:
    cmp byte [ftp_armed], 0
    je .done
    mov ax, [ticks]
    sub ax, [ftp_started]
    cmp ax, 3000
    jae .timeout
    cmp byte [ftp_stage], FTP_SEND
    je ftp_pump
    cmp byte [ftp_stage], FTP_RECEIVE
    je ftp_receive
.done:
    ret
.timeout:
    mov bp, ftp_data
    jmp tcp_reset

ftp_pump:
    mov bp, ftp_data
    cmp byte [bp+tcp_state], TCP_OPEN
    jne .done
    cmp byte [bp+tcp_close], 0
    jne .done
    mov cx, OUTPUT_SIZE
    sub cx, [bp+output_count]
    cmp cx, TCP_MSS
    jbe .space
    mov cx, TCP_MSS
.space:
%ifdef CF_SPLIT_SHELL
    cmp byte [ftp_binary], FTP_FILE_CF
    je ftp_cf_pump_file
    cmp byte [ftp_binary], FTP_LIST_CF
    je ftp_cf_pump_list
%endif
    cmp cx, [ftp_remaining]
    jbe .count
    mov cx, [ftp_remaining]
.count:
    jcxz .complete
    sub [ftp_remaining], cx
    mov si, [ftp_position]
    push es
    mov ax, STORE_SEG
    mov es, ax
.byte:
    cmp byte [ftp_binary], 1
    jne .text
    call kernel_image_byte
    inc si
    jmp .queue
.text:
    cmp byte [ftp_binary], 2
    je .store_text
    lodsb
    jmp .queue
.store_text:
    es lodsb
.queue:
    call net_put_byte
    loop .byte
    pop es
    mov [ftp_position], si
.complete:
    cmp word [ftp_remaining], 0
    jne .done
    mov byte [ftp_stage], FTP_FINISH
    mov byte [bp+tcp_close], 1
.done:
    ret

tcp_put_string:
ftp_reply:
    lodsb
    test al, al
    jz .done
    call net_put_byte
    jnc ftp_reply
.done:
    ret

ftp_command:
    mov si, rx_packet
.upper:
    mov al, [si]
    test al, al
    jz .args
    cmp al, ' '
    je .split
    cmp al, 'a'
    jb .advance
    cmp al, 'z'
    ja .advance
    and byte [si], 0xdf
.advance:
    inc si
    jmp .upper
.split:
    mov byte [si], 0
    inc si
    cmp byte [si], ' '
    je .split
.args:
    mov [ftp_arg], si
%ifdef CF_SPLIT_SHELL
    xor ax, ax
    xchg ax, [ftp_restart]
    mov [ftp_transfer_restart], ax
%endif
    mov bx, ftp_commands
.match:
    mov di, [bx]
    test di, di
    jz ftp_unknown
    mov si, rx_packet
    call ftp_same
    je .invoke
    add bx, 4
    jmp .match
.invoke:
    mov si, [ftp_arg]
    jmp [bx+2]

; ZF for an exact comparison of two NUL-terminated strings.
ftp_same:
    push si
    push di
.compare:
    lodsb
    scasb
    jne .done
    test al, al
    jnz .compare
.done:
    pop di
    pop si
    ret

ftp_cmd_user:
    mov byte [ftp_login], 0
    mov di, ftp_anonymous
    call ftp_same
    je .valid
    mov di, ftp_alias
    call ftp_same
    jne ftp_denied
.valid:
    mov byte [ftp_login], 1
    mov si, ftp_password
    jmp ftp_reply

ftp_cmd_pass:
    cmp byte [ftp_login], 1
    jb ftp_denied
    mov byte [ftp_login], 2
    mov si, ftp_welcome
    jmp ftp_reply

ftp_cmd_pwd:
    call ftp_require
    jc ftp_denied
    xor bx, bx
    mov bl, [ftp_directory]
    shl bx, 1
    mov si, [ftp_dirs+bx]
    jmp ftp_reply

ftp_cmd_cwd:
    call ftp_require
    jc ftp_denied
    mov di, ftp_root_path
    call ftp_same
    je ftp_cmd_cdup
    mov di, ftp_parent
    call ftp_same
    je ftp_cmd_cdup
    cmp byte [si], '/'
    jne .relative
    inc si
.relative:
    mov di, ftp_pub_name
    call ftp_same
    jne .shared
    mov byte [ftp_directory], 1
    jmp .ok
.shared:
    mov di, ftp_tmp_name
    call ftp_same
%ifdef CF_SPLIT_SHELL
    jne .cf
%else
    jne ftp_missing
%endif
    mov byte [ftp_directory], 2
    jmp .ok
%ifdef CF_SPLIT_SHELL
.cf:
    mov di, ftp_cf_name
    call ftp_same
    jne .incoming
    call ftp_cf_available
    jc ftp_missing
    mov byte [ftp_directory], 3
    jmp .ok
.incoming:
    mov di, ftp_incoming_name
    call ftp_same
    jne ftp_missing
    call ftp_incoming_available
    jc ftp_missing
    mov byte [ftp_directory], FTP_INCOMING
%endif
.ok:
    mov si, ftp_changed
    jmp ftp_reply

ftp_cmd_cdup:
    call ftp_require
    jc ftp_denied
    mov byte [ftp_directory], 0
    mov si, ftp_changed
    jmp ftp_reply

ftp_cmd_pasv:
    call ftp_arm
    jc ftp_busy
    mov si, ftp_passive_start
    call ftp_reply
    mov si, local_ip
    mov cx, 4
.octet:
    lodsb
    xor ah, ah
    push cx
    call ftp_decimal
    pop cx
    mov al, ','
    call net_put_byte
    loop .octet
    mov si, ftp_passive_end
    jmp ftp_reply

ftp_cmd_epsv:
    call ftp_arm
    jc ftp_busy
    mov si, ftp_extended
    jmp ftp_reply

ftp_arm:
    cmp byte [ftp_login], 2
    jne .fail
    cmp byte [ftp_stage], FTP_IDLE
    jne .fail
    cmp byte [ss:ftp_data+tcp_state], TCP_LISTEN
    jne .fail
    mov byte [ftp_armed], 1
    mov ax, [ticks]
    mov [ftp_started], ax
    clc
    ret
.fail:
    stc
    ret

ftp_cmd_list:
    call ftp_ready
    jc ftp_busy
    mov byte [ftp_binary], 0
    mov si, ftp_root_list
    mov cx, ftp_root_list_end-ftp_root_list
    cmp byte [ftp_directory], 0
    je .root
    mov si, ftp_pub_list
    mov cx, ftp_pub_list_end-ftp_pub_list
    cmp byte [ftp_directory], 1
    je ftp_transfer
%ifdef CF_SPLIT_SHELL
    cmp byte [ftp_directory], 3
    je ftp_cf_list
    cmp byte [ftp_directory], FTP_INCOMING
    je ftp_incoming_list
%endif
    call ftp_tmp_list
    jmp ftp_transfer
.root:
%ifdef CF_SPLIT_SHELL
    jmp ftp_disk_root_list
%endif
    jmp ftp_transfer

ftp_cmd_retr:
    call ftp_ready
    jc ftp_busy
    call ftp_find_file
    jc ftp_missing
%ifdef CF_SPLIT_SHELL
    mov ax, [ftp_transfer_restart]
    cmp ax, cx
    ja ftp_restart_past_end
    sub cx, ax
    add si, ax
    cmp byte [ftp_binary], FTP_FILE_CF
    jne .start
    call ftp_cf_pin
.start:
%endif
    jmp ftp_transfer

ftp_cmd_stor:
    call ftp_ready
    jc ftp_busy
%ifdef CF_SPLIT_SHELL
    cmp word [ftp_transfer_restart], 0
    jne ftp_restart_upload
%endif
    call ftp_file_path
    jc ftp_missing
%ifdef CF_SPLIT_SHELL
    mov byte [ftp_upload_cf], 0
    cmp al, FTP_INCOMING
    je .incoming
%endif
    cmp al, 2
    jne ftp_missing
%ifdef CF_SPLIT_SHELL
    mov di, FTP_UPLOAD_PATH
    mov word [ss:di], '/t'
    mov word [ss:di+2], 'mp'
    mov byte [ss:di+4], '/'
    add di, 5
    mov dx, FTP_UPLOAD_PATH+FILE_NAME-1
%endif
    call ftp_upload_name
    jc ftp_missing
    mov ax, [shared_revision]
    mov [ftp_upload_revision], ax
%ifdef CF_SPLIT_SHELL
    jmp .start
.incoming:
    call ftp_incoming_reserve
    jc ftp_missing
.start:
%endif
    mov word [ftp_upload_size], 0
    mov ax, [ticks]
    mov [ftp_started], ax
    mov byte [ftp_stage], FTP_UPLOAD_WAIT
    cmp byte [ss:ftp_data+tcp_state], TCP_OPEN
    jne .opening
    mov byte [ftp_stage], FTP_RECEIVE
.opening:
    mov si, ftp_opening
    jmp ftp_reply

%ifdef CF_SPLIT_SHELL
ftp_cmd_rest:
    call ftp_require
    jc ftp_denied
    cmp byte [ftp_stage], FTP_IDLE
    jne ftp_busy
    cmp byte [si], 0
    je .invalid
    xor dx, dx
.digit:
    lodsb
    test al, al
    jz .accept
    sub al, '0'
    cmp al, 9
    ja .invalid
    cmp dx, 6553
    ja .overflow
    jb .add
    cmp al, 5
    ja .overflow
.add:
    xor ah, ah
    imul dx, dx, 10
    add dx, ax
    jmp .digit
.overflow:
    mov dx, -1                  ; Beyond every published file's length.
    jmp .digit
.accept:
    mov [ftp_restart], dx
    mov si, ftp_restart_saved
    jmp ftp_reply
.invalid:
    mov si, ftp_restart_invalid
    jmp ftp_reply

ftp_restart_past_end:
    mov si, ftp_restart_range
    jmp ftp_reply
ftp_restart_upload:
    mov si, ftp_restart_readonly
    jmp ftp_reply
%endif

ftp_cmd_size:
    call ftp_require
    jc ftp_denied
    cmp byte [ftp_stage], FTP_IDLE
    jne ftp_busy
    call ftp_find_file
    jc ftp_missing
    push cx
    mov si, ftp_size_prefix
    call ftp_reply
    pop ax
    call ftp_decimal
    mov si, kernel_newline
    jmp ftp_reply

ftp_require:
    cmp byte [ftp_login], 2
    ret

ftp_ready:
    cmp byte [ftp_login], 2
    jne .fail
    cmp byte [ftp_armed], 1
    jne .fail
    cmp byte [ftp_stage], FTP_IDLE
    jne .fail
    clc
    ret
.fail:
    stc
    ret

ftp_transfer:
    mov [ftp_position], si
    mov [ftp_remaining], cx
    mov ax, [ticks]
    mov [ftp_started], ax
    mov byte [ftp_stage], FTP_WAIT
    cmp byte [ss:ftp_data+tcp_state], TCP_OPEN
    jne .opening
    mov byte [ftp_stage], FTP_SEND
.opening:
    mov si, ftp_opening
    jmp ftp_reply

ftp_find_file:
    mov byte [ftp_binary], 0
    call ftp_file_path
    jc .missing
    cmp al, 2
    je ftp_tmp_file
%ifdef CF_SPLIT_SHELL
    cmp al, 3
    je ftp_cf_find
    cmp al, FTP_INCOMING
    je .missing
%endif
    mov di, ftp_readme_name
    call ftp_same
    je .readme
    mov di, ftp_kernel_name
    call ftp_same
    je .image
    mov di, ftp_clock_name
    call ftp_same
    jne .missing
    mov byte [ftp_binary], 2
    mov si, VFS_CLOCK_IMAGE
    mov cx, root_clock_source_bytes
    clc
    ret
.readme:
    mov si, ftp_readme_text
    mov cx, ftp_readme_end-ftp_readme_text
    clc
    ret
.image:
    mov byte [ftp_binary], 1
    xor si, si
    mov cx, IMAGE_BYTES
    clc
    ret
.missing:
    stc
    ret

; Return the FTP directory number in AL and leave SI at the basename.
ftp_file_path:
    cmp byte [si], '/'
    jne .relative
    cmp word [si+1], 'pu'
    jne .shared
    cmp word [si+3], 'b/'
    jne .missing
    add si, 5
    mov al, 1
    clc
    ret
.shared:
    cmp word [si+1], 'tm'
    jne .other
    cmp word [si+3], 'p/'
    jne .missing
    add si, 5
    mov al, 2
    clc
    ret
.other:
%ifdef CF_SPLIT_SHELL
    cmp word [si+1], 'cf'
    jne .incoming
    cmp byte [si+3], '/'
    jne .missing
    add si, 4
    mov al, 3
    clc
    ret
.incoming:
    cmp word [si+1], 'in'
    jne .missing
    cmp word [si+3], 'co'
    jne .missing
    cmp word [si+5], 'mi'
    jne .missing
    cmp word [si+7], 'ng'
    jne .missing
    cmp byte [si+9], '/'
    jne .missing
    add si, 10
    mov al, FTP_INCOMING
    clc
    ret
%else
    jmp .missing
%endif
.relative:
    mov al, [ftp_directory]
    test al, al
    jnz .ok
    mov al, 1
.ok:
    clc
    ret
.missing:
    stc
    ret

ftp_tmp_file:
    push es
    mov ax, STORE_SEG
    mov es, ax
    xor bx, bx
.record:
    cmp word [es:bx], '/t'
    jne .next
    cmp word [es:bx+2], 'mp'
    jne .next
    cmp byte [es:bx+4], '/'
    jne .next
    cmp word [es:bx+FILE_KIND], FS_DIR
    je .next
    lea di, [bx+FTP_TMP_PREFIX_BYTES]
    call ftp_same
    je .found
.next:
    add bx, FILE_SIZE
    cmp bx, SHARED_SIZE
    jb .record
    pop es
    stc
    ret
.found:
    push ds
    push es
    pop ds
    mov cx, [bx+FILE_LENGTH]
    push cx
    lea si, [bx+FILE_DATA]
    mov di, FTP_STORE_OFFSET
    rep movsb
    pop cx
    pop ds
    pop es
    mov si, FTP_STORE_OFFSET
    mov byte [ftp_binary], 2
    clc
    ret

ftp_tmp_list:
    push es
    mov ax, STORE_SEG
    mov es, ax
    xor bx, bx
    mov di, FTP_STORE_OFFSET
.record:
    cmp word [es:bx], '/t'
    jne .next
    cmp word [es:bx+2], 'mp'
    jne .next
    cmp byte [es:bx+4], '/'
    jne .next
    lea si, [bx+FTP_TMP_PREFIX_BYTES]
    mov dx, di
.name:
    es lodsb
    test al, al
    jz .newline
    cmp al, '/'
    jne .put
    mov di, dx
    jmp .next
.put:
    mov [es:di], al
    inc di
    jmp .name
.newline:
    mov word [es:di], 0x0a0d
    add di, 2
.next:
    add bx, FILE_SIZE
    cmp bx, SHARED_SIZE
    jb .record
    pop es
    mov cx, di
    sub cx, FTP_STORE_OFFSET
    mov si, FTP_STORE_OFFSET
    mov byte [ftp_binary], 2
    ret

tcp_put_decimal:
ftp_decimal:
    xor cx, cx
    mov bx, 10
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    call net_put_byte
    loop .digit
    ret

ftp_cmd_type:
    mov si, ftp_type_ok
    jmp ftp_reply
ftp_cmd_syst:
    mov si, ftp_system
    jmp ftp_reply
ftp_cmd_feat:
    mov si, ftp_features
    jmp ftp_reply
ftp_cmd_noop:
    mov si, ftp_ok
    jmp ftp_reply
ftp_cmd_quit:
    mov byte [bp+tcp_close], 1
    mov si, ftp_goodbye
    jmp ftp_reply
ftp_unknown:
    mov si, ftp_unimplemented
    jmp ftp_reply
ftp_busy:
    mov si, ftp_use_passive
    jmp ftp_reply
ftp_denied:
    mov si, ftp_login_required
    jmp ftp_reply
ftp_missing:
    mov si, ftp_no_file
    jmp ftp_reply

ftp_commands:
    dw ftp_user_word, ftp_cmd_user
    dw ftp_pass_word, ftp_cmd_pass
    dw ftp_pwd_word, ftp_cmd_pwd
    dw ftp_cwd_word, ftp_cmd_cwd
    dw ftp_cdup_word, ftp_cmd_cdup
    dw ftp_pasv_word, ftp_cmd_pasv
    dw ftp_epsv_word, ftp_cmd_epsv
    dw ftp_list_word, ftp_cmd_list
    dw ftp_nlst_word, ftp_cmd_list
    dw ftp_retr_word, ftp_cmd_retr
    dw ftp_stor_word, ftp_cmd_stor
%ifdef CF_SPLIT_SHELL
    dw ftp_rest_word, ftp_cmd_rest
%endif
    dw ftp_size_word, ftp_cmd_size
    dw ftp_type_word, ftp_cmd_type
    dw ftp_syst_word, ftp_cmd_syst
    dw ftp_feat_word, ftp_cmd_feat
    dw ftp_noop_word, ftp_cmd_noop
    dw ftp_quit_word, ftp_cmd_quit
    dw 0
ftp_user_word db "USER",0
ftp_pass_word db "PASS",0
ftp_pwd_word db "PWD",0
ftp_cwd_word db "CWD",0
ftp_cdup_word db "CDUP",0
ftp_pasv_word db "PASV",0
ftp_epsv_word db "EPSV",0
ftp_list_word db "LIST",0
ftp_nlst_word db "NLST",0
ftp_retr_word db "RETR",0
ftp_stor_word db "STOR",0
%ifdef CF_SPLIT_SHELL
ftp_rest_word db "REST",0
ftp_restart_saved db "350 Restart position saved",13,10,0
ftp_restart_invalid db "501 Invalid restart position",13,10,0
ftp_restart_range db "551 Restart position exceeds file length",13,10,0
ftp_restart_readonly db "504 Restart is for downloads",13,10,0
%endif
ftp_size_word db "SIZE",0
ftp_type_word db "TYPE",0
ftp_syst_word db "SYST",0
ftp_feat_word db "FEAT",0
ftp_noop_word db "NOOP",0
ftp_quit_word db "QUIT",0
ftp_greeting db "220 at286 FTP ready",13,10,0
ftp_password db "331 Send email address as password",13,10,0
ftp_welcome db "230 Anonymous login OK",13,10,0
ftp_changed db "250 Directory changed",13,10,0
ftp_passive_start db "227 Entering Passive Mode (",0
ftp_passive_end db "8,72)",13,10,0
ftp_extended db "229 Entering Extended Passive Mode (|||2120|)",13,10,0
ftp_opening db "150 Opening data connection",13,10,0
ftp_complete db "226 Transfer complete",13,10,0
ftp_aborted db "426 Data connection closed",13,10,0
ftp_use_passive db "425 Send PASV or EPSV first",13,10,0
ftp_login_required db "530 Log in as anonymous",13,10,0
ftp_no_file db "550 File or directory unavailable",13,10,0
ftp_unimplemented db "502 Command not implemented",13,10,0
ftp_syntax db "500 Invalid command",13,10,0
ftp_type_ok db "200 Binary mode",13,10,0
ftp_system db "215 UNIX Type: L8",13,10,0
ftp_features db "211-Features",13,10," EPSV",13,10," SIZE",13,10
%ifdef CF_SPLIT_SHELL
             db " REST STREAM",13,10
%endif
             db "211 End",13,10,0
ftp_ok db "200 OK",13,10,0
ftp_goodbye db "221 Goodbye",13,10,0
ftp_size_prefix db "213 ",0
ftp_anonymous db "anonymous",0
ftp_alias db "ftp",0
ftp_root_path db "/",0
ftp_parent db "..",0
ftp_pub_name db "pub",0
ftp_tmp_name db "tmp",0
ftp_readme_name db "README",0
ftp_kernel_name db "286BSD.COM",0
ftp_clock_name db "clock.s",0
ftp_dirs dw ftp_root_pwd,ftp_pub_pwd,ftp_tmp_pwd
%ifdef CF_SPLIT_SHELL
         dw ftp_cf_pwd,ftp_incoming_pwd
%endif
ftp_root_pwd db '257 "/"',13,10,0
ftp_pub_pwd db '257 "/pub"',13,10,0
ftp_tmp_pwd db '257 "/tmp"',13,10,0
ftp_root_list:
%ifdef CF_SPLIT_SHELL
ftp_cf_root_list:
ftp_all_root_list:
%endif
    db "pub",13,10,"tmp",13,10
ftp_root_list_end:
%ifdef CF_SPLIT_SHELL
    db "cf",13,10
ftp_cf_root_list_end:
    db "incoming",13,10
ftp_all_root_list_end:
%endif
ftp_pub_list db "286BSD.COM",13,10,"README",13,10,"clock.s",13,10
ftp_pub_list_end:
ftp_readme_text db "286BSD FTP",13,10
                 db "Transfer small files in /tmp.",13,10
ftp_readme_end:
%macro ftp_bss 0
ftp_armed resb 1
ftp_stage resb 1
ftp_login resb 1
ftp_directory resb 1
ftp_line_size resb 1
ftp_overflow resb 1
ftp_binary resb 1
ftp_started resw 1
ftp_position resw 1
ftp_remaining resw 1
ftp_arg resw 1
ftp_upload_size resw 1
ftp_upload_revision resw 1
ftp_upload_reply resw 1
%ifdef CF_SPLIT_SHELL
ftp_restart resw 1
ftp_transfer_restart resw 1
ftp_cf_record resw 1
ftp_cf_pinned resw 1
ftp_cf_list_slot resb 1
ftp_cf_list_id resw 1
ftp_upload_cf resb 1
ftp_upload_slot resb 1
ftp_upload_id resw 1
%endif
%endmacro

; Copy one safe path component from DS:SI to SS:DI. DX is the last
; available byte, reserved for the terminator.
ftp_upload_name:
    push es
    push ss
    pop es
%ifndef CF_SPLIT_SHELL
    mov di, FTP_UPLOAD_PATH
    mov word [es:di], '/t'
    mov word [es:di+2], 'mp'
    mov byte [es:di+4], '/'
    add di, 5
%endif
    cmp byte [si], '.'
    je .invalid
    cmp byte [si], 0
    je .invalid
.next:
    lodsb
    test al, al
    jz .done
%ifdef CF_SPLIT_SHELL
    cmp di, dx
%else
    cmp di, FTP_UPLOAD_PATH+FILE_NAME-1
%endif
    jae .invalid
    cmp al, '-'
    je .put
    cmp al, '_'
    je .put
    cmp al, '.'
    je .put
    cmp al, '0'
    jb .invalid
    cmp al, '9'
    jbe .put
    mov ah, al
    or ah, 0x20
    cmp ah, 'a'
    jb .invalid
    cmp ah, 'z'
    ja .invalid
.put:
    stosb
    jmp .next
.done:
    stosb
    pop es
    clc
    ret
.invalid:
    pop es
    stc
    ret

ftp_receive:
    mov bp, ftp_data
    mov cx, [bp+input_count]
%ifdef CF_SPLIT_SHELL
    cmp byte [ftp_upload_cf], 0
    jne ftp_incoming_receive
%endif
    jcxz .end
    mov di, [ftp_upload_size]
    add di, cx
    cmp di, FILE_CAPACITY
    ja .oversize
    mov di, [ftp_upload_size]
    add di, FTP_STORE_OFFSET
    add [ftp_upload_size], cx
%ifdef CF_SPLIT_SHELL
    call ..@ftp_read_data
    jmp .end

; Drain the TCP data ring to STORE_SEG:DI.
..@ftp_read_data:
%endif
    mov ax, [ticks]
    mov [ftp_started], ax
    mov word [bp+input_count], 0
    mov byte [bp+ack_needed], 1
    mov bx, [bp+input_head]
    mov dx, [bp+tcp_buffer]
    push ds
    push es
    mov ax, STORE_SEG
    mov es, ax
    mov ax, NETBUF_SEG
    mov ds, ax
.next:
    mov si, bx
    add si, dx
    lodsb
    stosb
    inc bx
    and bx, INPUT_SIZE-1
    loop .next
    pop es
    pop ds
    mov [bp+input_head], bx
%ifdef CF_SPLIT_SHELL
    ret
%endif
.end:
    cmp byte [bp+tcp_close], 0
    je .done
    call ftp_store_upload
    jc .conflict
    mov byte [ftp_stage], FTP_FINISH
.done:
    ret
.oversize:
    mov ax, ftp_upload_full
    jmp .fail
.conflict:
    mov ax, ftp_upload_conflict
.fail:
    mov [ftp_upload_reply], ax
    mov byte [ftp_stage], FTP_UPLOAD_FAIL
    mov byte [bp+tcp_close], 1
    ret

; Commit after FIN. A concurrent /tmp writer wins over the upload.
ftp_store_upload:
    mov ax, [ftp_upload_revision]
    cmp ax, [shared_revision]
    jne .failure
    push es
    mov ax, STORE_SEG
    mov es, ax
    mov bx, -1
    xor di, di
    push ds
    push ss
    pop ds
    mov si, FTP_UPLOAD_PATH
.record:
    cmp byte [es:di], 0
    jne .named
    cmp bx, -1
    jne .next
    mov bx, di
    jmp .next
.named:
    call ftp_same
    je .existing
.next:
    add di, FILE_SIZE
    cmp di, SHARED_SIZE
    jb .record
    cmp bx, -1
    je .restore_failure
    mov di, bx
    jmp .commit
.existing:
    cmp word [es:di+FILE_KIND], FS_DIR
    je .restore_failure
.commit:
    mov bx, di
    mov cx, FILE_NAME
    rep movsb
    pop ds
    mov word [es:bx+FILE_KIND], FS_TEXT
    mov cx, [ftp_upload_size]
    mov [es:bx+FILE_LENGTH], cx
    lea di, [bx+FILE_DATA]
    mov si, FTP_STORE_OFFSET
    push ds
    push es
    pop ds
    rep movsb
    pop ds
    xor al, al
    stosb
    inc word [shared_revision]
%ifdef CF_ROOT
    mov byte [disk_dirty], 1
%endif
    pop es
    clc
    ret
.restore_failure:
    pop ds
    pop es
.failure:
    stc
    ret

ftp_upload_full db "552 Upload exceeds 511 bytes",13,10,0
ftp_upload_conflict db "450 Shared directory full or changed",13,10,0
%ifdef CF_SPLIT_SHELL
%include "ftp-cf.inc"
%endif
%endif
