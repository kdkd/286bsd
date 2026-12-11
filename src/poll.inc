%define POLL_RECORD_BYTES 6
%define POLL_MAX 32

%ifndef CF_NATIVE_SOCKETS
%include "worker-read-args.inc"
%include "worker-span.inc"
%endif

; The native call supplies the original tick, timeout, count and array.
; Test the complete caller span before updating any revents fields.
proc_poll:
    mov cx, 8
    call worker_read_args
    jc syscall.invalid
    cmp word [worker_call_words+2], -1
    je .count
    test word [worker_call_words+2], 0x8000
    jnz syscall.invalid
.count:
    mov cx, [worker_call_words+4]
    cmp cx, POLL_MAX
    ja syscall.invalid
    mov [poll_left], cx
    mov word [poll_ready], 0
    jcxz .result
    imul cx, cx, POLL_RECORD_BYTES
    mov ax, [worker_call_words+6]
    test ax, ax
    jz syscall.invalid
    call worker_span
    jc syscall.invalid
    mov [poll_slot], ax
.next:
    mov di, [poll_slot]
    mov si, [es:di]
    mov dx, [es:di+2]
    and dx, POLLIN|POLLOUT
    mov [poll_events], dx
    call poll_descriptor
    mov di, [poll_slot]
    mov [es:di+4], ax
    test ax, ax
    jz .advance
    inc word [poll_ready]
.advance:
    add word [poll_slot], POLL_RECORD_BYTES
    dec word [poll_left]
    jnz .next
.result:
    mov ax, [poll_ready]
    test ax, ax
    jnz sys_return
    mov ax, [worker_call_words+2]
    test ax, ax
    jz sys_return
    cmp ax, -1
    je syscall.retry
    add ax, 9
    xor dx, dx
    mov cx, 10
    div cx
    mov cx, [ticks]
    sub cx, [worker_call_words]
    cmp cx, ax
    jb syscall.retry
    jmp vfs_empty

; SI is one descriptor and ES addresses the worker's arena.
poll_descriptor:
    test si, si
    js .idle
    cmp si, 2
    ja .file
    call vfs_stdio_handle
    cmp word [ss:di], 0
    jne .file
    test si, si
    jz .stdin
    jmp .stdout
.file:
    call vfs_descriptor_number
    jc .invalid
%ifdef CF_NATIVE_SOCKETS
    cmp byte [ss:di], VFS_TCP
    je .tcp
    cmp byte [ss:di], VFS_TCP_LISTENER
    je .listener
    cmp byte [ss:di], VFS_UDP
    je .udp
%endif
    cmp byte [ss:di], VFS_PIPE
    je pipe_poll
    cmp byte [ss:di], VFS_TTY
    je .tty
    mov al, [ss:di+VFS_MODE]
    and al, O_ACCMODE
    cmp al, O_RDONLY
    je .readable
    cmp al, O_WRONLY
    je .writable
    mov ax, [poll_events]
    ret
.stdin:
    cmp word [es:worker_input_size], WORKER_INPUT_STREAM
    je .file
    cmp word [es:worker_input_size], -1
    jne .readable
    mov ax, [tty_feed_state+bx]
    cmp al, ah
    jne .readable
.idle:
    xor ax, ax
    ret
.stdout:
    tty_slot_from di, bx
    cmp si, 1
    je .capture
    cmp byte [capture_stderr+di], 0
    jne .capture
    cmp byte [capture_group_stderr+di], 0
    jne .writable
    jmp .terminal
.capture:
    cmp word [capture_on+di], CAPTURE_PIPE_CLOSED
    je .error
    cmp word [capture_on+di], 0
    jne .writable
    cmp word [capture_group_base+di], 0
    jne .writable
.terminal:
%ifdef CF_NATIVE_SOCKETS
    call get_tty
    test dx, dx
    jz .writable
    push bp
    call net_session
    cmp word [bp+output_count], OUTPUT_SIZE
    pop bp
    jae .idle
%endif
.writable:
    mov ax, [poll_events]
    and ax, POLLOUT
    ret
.readable:
    mov ax, [poll_events]
    and ax, POLLIN
    ret
.tty:
    mov cl, [ss:di+VFS_MODE]
    and cl, O_ACCMODE
    mov si, [poll_events]
    cmp cl, O_WRONLY
    je .tty_no_input
    mov ax, [tty_feed_state+bx]
    cmp al, ah
    jne .tty_output
.tty_no_input:
    and si, ~POLLIN
.tty_output:
    cmp cl, O_RDONLY
    je .tty_no_output
    call .terminal
    test ax, ax
    jnz .tty_done
.tty_no_output:
    and si, ~POLLOUT
.tty_done:
    mov ax, si
    ret
%ifdef CF_NATIVE_SOCKETS
.udp:
    mov si, [ss:di+2]
    cmp word [ss:si+UDP_PENDING], -1
    je .writable
    mov ax, [poll_events]
    ret
.listener:
    cmp word [ss:di+LISTENER_PORT], 0
    je .hangup
    mov si, [ss:di+LISTENER_PENDING]
    test si, si
    jz .idle
    cmp byte [ss:si+tcp_state], TCP_OPEN
    jne .idle
    jmp .readable
.tcp:
    mov si, [ss:di+2]
    test byte [ss:si+tcp_user_flags], TCP_FAULT
    jnz .hangup
    cmp byte [ss:si+tcp_state], TCP_OPEN
    je .tcp_connected
    cmp byte [ss:si+tcp_state], TCP_CLOSING
    jne .idle
.tcp_connected:
    mov ax, [poll_events]
    cmp word [ss:si+input_count], 0
    jne .tcp_output
    test byte [ss:si+tcp_user_flags], TCP_EOF|TCP_READ_CLOSED
    jne .tcp_output
    and ax, ~POLLIN
.tcp_output:
    cmp byte [ss:si+tcp_close], 0
    jne .no_output
    cmp word [ss:si+output_count], OUTPUT_SIZE
    jb .return
.no_output:
    and ax, ~POLLOUT
.return:
    ret
%endif
.invalid:
    mov ax, POLLNVAL
    ret
%ifdef CF_NATIVE_SOCKETS
.hangup:
    mov ax, POLLERR|POLLHUP
    ret
%endif
.error:
    mov ax, POLLERR
    ret

%macro poll_bss 0
%ifndef CF_NATIVE_SOCKETS
worker_call_words resw 4
%endif
poll_slot resw 1
poll_left resw 1
poll_ready resw 1
poll_events resw 1
%endmacro
