cmd_cksum:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], 0
    je cksum_input
    call shell_path_quoted
    jc .words
    ; The shell historically accepts an unquoted pathname with spaces.
    ; Prefer the whole operand when it names an existing file.
    push si
.space:
    lodsb
    test al, al
    jz .one
    cmp al, ' '
    ja .space
    pop si
    push si
    call file_kind
    pop si
    jnc cksum_input
.words:
    mov byte [U(crc_failed)], 0
.next:
    call shell_path_word
    jc file_error
    push si
    mov si, dx
    call cksum_input
    pop si
    or [U(crc_failed)], al
    cmp byte [si], 0
    jne .next
    xor ax, ax
    mov al, [U(crc_failed)]
    ret
.one:
    pop si
cksum_input:
    call disk_input_operand
%endif
    push si
    mov word [U(crc_size)+2], 0
    mov di, U(kernel_output)
    call same
    jne .bootstrap
    sys SYS_KERNEL_SIZE
    mov byte [U(crc_boot)], 0
    jmp .size
.bootstrap:
    mov di, U(bootstrap_output)
    call same
    jne .file
    sys SYS_BOOT_SIZE
    mov byte [U(crc_boot)], 1
.size:
    cmp ax, -1
    je .missing
    mov [U(crc_size)], ax
    mov word [U(crc_offset)], 0
    mov word [U(crc_low)], 0
    mov word [U(crc_high)], 0
.kernel_chunk:
    mov cx, [U(crc_size)]
    sub cx, [U(crc_offset)]
    jz .kernel_done
    cmp cx, KERNEL_COPY_LIMIT
    jbe .read
    mov cx, KERNEL_COPY_LIMIT
.read:
    mov bx, [U(crc_offset)]
    mov dx, U(crc_chunk)
    cmp byte [U(crc_boot)], 0
    jne .bootstrap_read
    sys SYS_KERNEL_READ
    jmp .read_done
.bootstrap_read:
    sys SYS_BOOT_READ
.read_done:
    cmp ax, cx
    jne .missing
    add [U(crc_offset)], cx
    mov si, U(crc_chunk)
    mov bx, [U(crc_low)]
    mov dx, [U(crc_high)]
    call crc_bytes
    mov [U(crc_low)], bx
    mov [U(crc_high)], dx
    jmp .kernel_chunk
.kernel_done:
    mov bx, [U(crc_low)]
    mov dx, [U(crc_high)]
    jmp .count
.file:
    push si
    call resolve_path
    jc .memory
    call stream_open
    jc .memory
    add sp, 2
    mov word [U(crc_size)], 0
    mov word [U(crc_low)], 0
    mov word [U(crc_high)], 0
.stream_chunk:
    call [U(stream_read)]
    jc .missing
    jcxz .kernel_done
    add [U(crc_size)], cx
    adc word [U(crc_size)+2], 0
    mov bx, [U(crc_low)]
    mov dx, [U(crc_high)]
    call crc_bytes
    mov [U(crc_low)], bx
    mov [U(crc_high)], dx
    jmp .stream_chunk
.memory:
    pop si
    call open_file
    jc .missing
    mov [U(crc_size)], cx
    xor bx, bx
    xor dx, dx
    call crc_bytes
.count:
    mov si, [U(crc_size)]
    mov di, [U(crc_size)+2]
.size_byte:
    mov ax, si
    or ax, di
    jz .print
    mov ax, si
    call crc_byte
    mov cx, 8
.shift_size:
    shr di, 1
    rcr si, 1
    loop .shift_size
    jmp .size_byte
.print:
    not bx
    not dx
    mov ax, bx
    call print_dword
    call print_space
    mov ax, [U(crc_size)]
    mov dx, [U(crc_size)+2]
    call print_dword
%ifdef CF_COMMAND_OVERLAYS
    pop si
    cmp si, [U(input_disk_path)]
    je .newline
    cmp byte [si], 0
    je .newline
    push si
%endif
    call print_space
    pop si
    call print
.newline:
    say newline
    jmp ok
.missing:
    pop si
    jmp file_error

crc_bytes:
    jcxz .done
.next:
    lodsb
    call crc_byte
    loop .next
.done:
    ret

; Advance four bits at a time using the first 16 FreeBSD CRC values.
; The 286 represents the 32-bit accumulator as DX:BX.
crc_byte:
    push si
    xor dh, al
    call .nibble
    call .nibble
    pop si
    ret
.nibble:
    mov al, dh
    shr al, 4
    xor ah, ah
    mov si, ax
    shl si, 2
    mov al, bh
    shr al, 4
    shl bx, 4
    shl dx, 4
    or dl, al
    xor bx, [U(freebsd_crctab)+si]
    xor dx, [U(freebsd_crctab)+si+2]
    ret

%include "freebsd-crc.inc"

crc_boot db 0
crc_offset dw 0
crc_size dd 0
crc_low dw 0
crc_high dw 0
%ifdef CF_COMMAND_OVERLAYS
crc_failed db 0
%endif

