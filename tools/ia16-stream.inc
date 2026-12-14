section .text.fileno progbits alloc exec nowrite align=1
global fileno
fileno:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    pop bp
    dec ax
    cmp ax, IA16_STREAM_DESCRIPTORS
    jb .done
    mov word [errno], 9          ; EBADF
    mov ax, -1
.done:
    ret

section .text.fflush progbits alloc exec nowrite align=1
global fflush
fflush:
    push bp
    mov bp, sp
    push bx
    xor ax, ax
    mov bx, [bp+4]
    test bx, bx
    jz .return                 ; Output is already unbuffered.
    dec bx
    sub sp, IA16_STREAM_STAT_BYTES
    mov dx, sp
    push dx
    push bx
    call fstat
    test ax, ax
    js .return
    test byte [bx+IA16_STREAM_FLAGS], IA16_STREAM_PUSHED
    jz .return
    ; On a seekable input, reconcile the descriptor with the stream.
    push byte IA16_STREAM_SEEK_CUR
    push byte 0
    push byte 0
    push word [bp+4]
    call fseek
.return:
    lea sp, [bp-2]
    pop bx
    pop bp
    ret

section .text.freopen progbits alloc exec nowrite align=1
global __stdio_freopen, freopen:weak
freopen equ __stdio_freopen
__stdio_freopen:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    mov si, [bp+8]
    push si
    call fileno
    pop dx
    test ax, ax
    js .failed
    mov bx, ax
    cmp word [bp+4], 0
    jne .reopen
    mov word [errno], 22         ; EINVAL
    jmp .failed
.reopen:
    push si
    call __stdio_fclose
    pop dx
    push word [bp+6]
    push word [bp+4]
    call fopen
    add sp, 4
    test ax, ax
    jz .io_error
    cmp ax, si
    je .done
    ; Preserve the original stream number, including stdin and stdout.
    mov di, ax
    dec ax
    push bx
    push ax
    call dup2
    add sp, 4
    mov bx, ax
    push di
    call __stdio_fclose
    pop dx
    mov ax, si
    test bx, bx
    jns .done
.io_error:
    mov word [errno], 5          ; EIO
.failed:
    xor ax, ax
.done:
    pop di
    pop si
    pop bx
    pop bp
    ret
