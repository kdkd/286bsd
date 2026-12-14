; Redirect one terminal's output through its existing capture buffer.
; Pin the directory record as an open file while the command runs.
spool_capture_begin:
    mov bx, [current]
    cmp word [capture_on+bx], 0
    jne syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_SI], REDIRECT_APPEND | REDIRECT_STDERR
%else
    cmp word [bp+F_SI], 1
%endif
    ja syscall.invalid
    call spool_find
    jnc .existing
    call spool_create
    jc syscall.invalid
    jmp .attach
.existing:
    call spool_is_directory
    jne syscall.invalid
    call spool_exec_busy
    jc syscall.invalid
    test word [bp+F_SI], REDIRECT_APPEND
    jne .attach
    xor cx, cx
    call spool_size_commit
    jc syscall.invalid
.attach:
    mov di, [current]
    mov word [capture_on+di], CAPTURE_SPOOL
    mov word [capture_size+di], 0
    mov ax, [bp+F_SI]
%ifdef CF_COMMAND_OVERLAYS
    mov cx, ax
    and ax, REDIRECT_APPEND
    and cl, REDIRECT_STDERR
    mov [capture_stderr+di], cl
%endif
    mov [capture_lines+di], ax
    mov [ss:SPOOL_CAPTURE_RECORD+di], bx
    mov word [ss:SPOOL_CAPTURE_POS+di], 0
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    jmp vfs_empty

spool_capture_byte:
    push di
    push es
    mov di, [capture_size+bx]
    cmp di, 512
    jae .done
    mov es, [user_alias+bx]
    mov [es:di+capture_output], al
    inc di
    mov [capture_size+bx], di
%ifdef CF_COMMAND_OVERLAYS
    cmp word [capture_on+bx], CAPTURE_PIPE_SPOOL
    jne .buffered
    call capture_limit_reached
    jnc .buffered
    mov word [capture_on+bx], CAPTURE_PIPE_CLOSED
.buffered:
%endif
    cmp di, 512
    jne .done
    call spool_capture_flush
.done:
    pop es
    pop di
    pop bx                    ; saved by tty_putchar
    clc
    ret

; BX is twice the terminal index. Other file handles may have changed
; its length. Append uses the current EOF, while overwrite keeps its offset.
spool_capture_flush:
    pusha
    push es
    mov bp, bx
    mov cx, [ds:capture_size+bp]
    cmp cx, 512
    ja .failed
    jcxz .success
    mov bx, [ss:SPOOL_CAPTURE_RECORD+bp]
    mov ax, STORE_SEG
    mov es, ax
    mov ax, [es:bx+SPOOL_STORE+SPOOL_LENGTH]
    mov si, ax
%ifdef CF_COMMAND_OVERLAYS
    cmp word [ds:capture_on+bp], CAPTURE_SPOOL
    jne .overwrite
%endif
    cmp word [ds:capture_lines+bp], 0
    jne .position
.overwrite:
    mov si, [ss:SPOOL_CAPTURE_POS+bp]
.position:
    mov dx, SPOOL_MAX
    sub dx, si
    jz .failed
    cmp cx, dx
    jbe .fill
    mov cx, dx
.fill:
    call spool_fill
    jc .failed
    push ax
    push cx
    mov ax, si
    mov es, [ds:user_alias+bp]
    mov si, capture_output
    call spool_write_span
    pop dx
    pop cx
    jc .failed
    mov [ss:SPOOL_CAPTURE_POS+bp], ax
    cmp ax, cx
%ifdef CF_COMMAND_OVERLAYS
    jbe .updated_length
    mov cx, ax
.updated_length:
%else
    jbe .count
    mov cx, ax
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [ds:capture_on+bp], CAPTURE_SPOOL
    jne .pipe_length
%endif
    call spool_size_commit
    jc .failed
%ifdef CF_COMMAND_OVERLAYS
    jmp .count
.pipe_length:
    mov ax, STORE_SEG
    mov es, ax
    mov [es:bx+SPOOL_STORE+SPOOL_LENGTH], cx
%endif
.count:
    cmp dx, [ds:capture_size+bp]
    jne .failed
    mov word [ds:capture_size+bp], 0
.success:
    pop es
    popa
    clc
    ret
.failed:
    mov word [ds:capture_size+bp], PIPE_CAPACITY+1
    pop es
    popa
    stc
    ret

spool_capture_end:
    call spool_capture_flush
    pushf
    call spool_capture_release
    popf
    jc syscall.invalid
    jmp vfs_empty

spool_capture_release:
    push di
    mov di, [ss:SPOOL_CAPTURE_RECORD+bx]
    test di, di
    jz .done
    mov word [ss:SPOOL_CAPTURE_RECORD+bx], 0
    mov word [capture_on+bx], 0
    shr di, 6
    dec byte [ss:SPOOL_REFS+di-1]
.done:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [capture_stderr+bx], 0
%endif
    pop di
    ret

%ifdef CF_COMMAND_OVERLAYS
; Copy ES:SI and CX bytes into a new nameless spool record. Return its
; pinned record in BX and length in AX with CX zero after a successful write.
spool_write_anonymous:
    cmp byte [spool_ready], 0
    je .unavailable
    push es
    push word STORE_SEG
    pop es
    call spool_free_slot
    pop es
    jc .done
    xor ax, ax
    call spool_write_span
    jc .done
    push word STORE_SEG
    pop es
    mov [es:di+SPOOL_LENGTH], ax
    mov di, bx
    shr di, 6
    inc byte [ss:SPOOL_REFS+di-1]
    clc
.done:
    ret
.unavailable:
    stc
    ret

; Spill a full RAM capture into a nameless spool record.
spool_pipe_promote:
    pusha
    push es
    mov bp, bx
    mov es, [ds:user_alias+bp]
    mov si, capture_output
    mov cx, PIPE_CAPACITY
    call spool_write_anonymous
    jc .done
    mov [ss:SPOOL_CAPTURE_RECORD+bp], bx
    mov [ss:SPOOL_CAPTURE_POS+bp], ax
    mov word [ds:capture_size+bp], 0
    mov word [ds:capture_on+bp], CAPTURE_PIPE_SPOOL
    clc
.done:
    pop es
    popa
    ret

; Transfer the output pin to the reader without publishing a pathname.
spool_pipe_end:
    call spool_capture_flush
    jc .failed
    xor ax, ax
    xchg ax, [ss:SPOOL_CAPTURE_RECORD+bx]
    mov [pipe_record+bx], ax
    mov word [capture_on+bx], 0
    mov word [bp+F_CX], 1       ; A spill can use every value in the length word.
    mov ax, [ss:SPOOL_CAPTURE_POS+bx]
    jmp sys_return
.failed:
    call spool_capture_release
    jmp syscall.invalid

spool_pipe_drop_input:
    push di
    xor di, di
    xchg di, [pipe_record+bx]
    test di, di
    jz .done
    shr di, 6
    dec byte [ss:SPOOL_REFS+di-1]
.done:
    pop di
    ret
%endif
