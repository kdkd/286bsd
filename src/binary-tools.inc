%ifndef CF_COMMAND_OVERLAYS
cmd_strings:
    call open_file
    jc file_error
    xor di, di
    jcxz .end
.next:
    lodsb
    cmp al, 32
    jb .delimiter
    cmp al, 126
    ja .delimiter
    test di, di
    jnz .extend
    mov bp, si
    dec bp
.extend:
    inc di
    jmp .continue
.delimiter:
    call .emit
.continue:
    loop .next
    call .emit
.end:
    jmp ok
.emit:
    cmp di, 4
    jb .reset
    push si
    push cx
    mov cx, di
    mov dx, bp
    call write_span
    say newline
    pop cx
    pop si
.reset:
    xor di, di
    ret
%endif

cmd_size:
    call select_binary
    jc file_error
    say size_labels
    mov ax, [U(binary_text)]
    call print_number
    call print_space
    mov ax, [U(binary_data)]
    call print_number
%ifdef CF_COMMAND_OVERLAYS
    call print_space
    mov ax, [U(binary_bss)]
    call print_number
%endif
    say size_tail
    mov si, [U(binary_path)]
    call print
    say newline
    jmp ok

cmd_nm:
    call select_binary
    jc file_error
    mov ax, [U(binary_entry)]
    call print_hex_word
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(binary_entry)], EXEC_HEAP_ORIGIN
    jne .main
    say nm_start
    jmp .library
.main:
%endif
    say nm_main
.library:
    mov ax, W(lib_puts)
    call print_hex_word
    say nm_puts
    mov ax, W(lib_putchar)
    call print_hex_word
    say nm_putchar
    mov ax, W(lib_strlen)
    call print_hex_word
    say nm_strlen
    mov ax, W(lib_atoi)
    call print_hex_word
    say nm_atoi
    mov ax, W(lib_getchar)
    call print_hex_word
    say nm_getchar
    jmp ok
print_hex_word:
    push ax
    mov cx, 4
.digit:
    pop ax
    rol ax, 4
    push ax
    and al, 15
    call print_hex
    loop .digit
    pop ax
    ret

%include "objdump.inc"

select_binary:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(binary_buffer_end)], 0
    mov word [U(binary_bss)], 0
%endif
    cmp byte [si], 0
    jne .named
    mov si, U(binary_name)
.named:
    mov [U(binary_path)], si
    call native_open_file
    jc .error
    cmp si, U(executable)
    jne .saved
    mov ax, [U(executable_length)]
    mov dx, [U(literal_used)]
    jmp .ready
.saved:
    cmp cx, EXEC_HEADER
    jb .error
    cmp word [si], EXEC_MAGIC
    jne .error
    call native_abi_match
    jne .error
    mov ax, [si+2]
    mov dx, [si+4]
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si+6], EXEC_HEAP_TAG
    je .extended_candidate
%endif
    mov bx, ax
    add bx, dx
    jc .error
    add bx, EXEC_HEADER
    jc .error
    cmp bx, cx
    jne .error
    add si, EXEC_HEADER
.ready:
    test ax, ax
    jz .error
    mov [U(binary_text)], ax
    mov [U(binary_data)], dx
    mov bx, W(worker_text)
    cmp byte [si], 0xe9
    jne .entry
    cmp ax, 3
    jbe .error
    mov dx, [si+1]
    add dx, 3
    cmp dx, ax
    jae .error
    add bx, dx
.entry:
    mov [U(binary_entry)], bx
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.extended_candidate:
    ; Only compare the header with a buffer that holds the complete file.
    cmp si, U(cc_source)
    je .buffered_extended
    cmp si, U(files)
    jb .extended
    cmp si, U(files_end)
    jae .extended
.buffered_extended:
    test ax, ax
    jz .error
    mov bx, cx
    call native_heap_sizes
    jc .error
    jmp .extended_ready
.extended:
    ; Open the stream at the beginning and validate its complete length.
    mov si, [U(binary_path)]
    call resolve_path
    jc .error
    call stream_open
    jc .error
    test dx, dx
    jnz .error
    cmp cx, SPLIT_EXEC_IMAGE_MAX
    ja .error
    push cx
    call [U(stream_read)]
    pop bp
    jc .error
    cmp cx, EXEC_HEADER
    jb .error
    cmp word [si], EXEC_MAGIC
    jne .error
    cmp word [si+6], EXEC_HEAP_TAG
    jne .error
    mov ax, [si+2]
    test ax, ax
    jz .error
    mov bx, bp
    call native_heap_sizes
    jc .error
    add cx, si
    mov [U(binary_buffer_end)], cx
.extended_ready:
    add si, EXEC_HEADER
    mov [U(binary_text)], ax
    mov [U(binary_data)], dx
    mov [U(binary_bss)], di
    mov bx, EXEC_HEAP_ORIGIN
    jmp .entry
%endif
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; AX is text length, BX is total file length and SI points to the header.
; Return initialized data in DX and the zero-filled tail in DI.
native_heap_sizes:
    sub bx, EXEC_HEADER
    jb .bad
    sub bx, ax
    jb .bad
    xor di, di
    mov dx, [si+4]
    test dh, SPLIT_EXEC_DATA_FLAG >> 8
    jnz .split
    cmp dx, bx
    jne .bad
    cmp dx, FILE_CAPACITY+1
    ja .bad
    clc
    ret
.split:
    and dh, (SPLIT_EXEC_DATA_FLAG >> 8)-1
    sub dx, bx
    jb .bad
    mov di, dx
    mov dx, bx
    clc
    ret
.bad:
    stc
    ret
%endif

%ifndef CF_COMMAND_OVERLAYS
cmd_ar:
    cmp byte [si], 't'
    jne .usage
    cmp byte [si+1], ' '
    jne .usage
    inc si
    call skip_spaces
    call open_file
    jc file_error
    cmp cx, 68
    jb .usage
    mov di, U(ar_magic)
    push si
    push cx
    mov cx, 8
    repe cmpsb
    pop cx
    pop si
    jne .usage
    add si, 8
    sub cx, 8
.member:
    cmp cx, 60
    jb .end
    mov di, si
    mov bx, 16
.name:
    mov al, [di]
    cmp al, ' '
    je .name_done
    cmp al, '/'
    je .name_done
    call print_char
    inc di
    mov bx, di
    sub bx, si
    cmp bx, 16
    jb .name
.name_done:
    push si
    say newline
    pop si
    mov di, si
    add di, 48
    xor dx, dx
    mov bp, 10
.length:
    mov al, [di]
    cmp al, ' '
    je .advance
    sub al, '0'
    cmp al, 9
    ja .usage
    imul dx, dx, 10
    xor ah, ah
    add dx, ax
    cmp dx, 32700
    ja .usage
    inc di
    dec bp
    jnz .length
.advance:
    inc dx
    and dx, ~1
    add dx, 60
    sub cx, dx
    jc .usage
    add si, dx
    jmp .member
.end:
    jcxz .ok
.usage:
    say ar_usage
    mov ax, 1
    ret
.ok:
    jmp ok
%endif

%macro binary_tool_data 0
size_labels db "text data bss file",13,10,0
%ifdef CF_COMMAND_OVERLAYS
size_tail db "  ",0
binary_bss dw 0
%else
size_tail db " 0  ",0
%endif
binary_text dw 0
binary_data dw 0
binary_path dw 0
binary_entry dw 0
nm_main db " T main",13,10,0
%ifdef CF_COMMAND_OVERLAYS
binary_buffer_end dw 0
nm_start db " T _start",13,10,0
%endif
nm_puts db " T puts",13,10,0
nm_putchar db " T putchar",13,10,0
nm_strlen db " T strlen",13,10,0
nm_atoi db " T atoi",13,10,0
nm_getchar db " T getchar",13,10,0
%ifndef CF_COMMAND_OVERLAYS
ar_usage db "usage: ar t ARCHIVE",13,10,0
ar_magic db "!<arch>",10
%endif
%endmacro
