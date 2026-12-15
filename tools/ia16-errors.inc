section .text.strerror progbits alloc exec nowrite align=1
global strerror
strerror:
    push bp
    mov bp, sp
    push si
    mov dx, [bp+4]
    mov si, ia16_error_table
.find:
    lodsw
    cmp ax, dx
    je .found
    add si, 2
    cmp si, ia16_error_table_end
    jb .find
    mov ax, ia16_unknown_error
    jmp .return
.found:
    lodsw
.return:
    pop si
    pop bp
    ret

section .text.perror progbits alloc exec nowrite align=1
global perror
perror:
    push bp
    mov bp, sp
    push word [errno]
    mov ax, [bp+4]
    test ax, ax
    jz .error
    push bx
    mov bx, ax
    cmp byte [bx], 0
    pop bx
    je .error
    call ia16_puts_error
    mov ax, ia16_error_separator
    call ia16_puts_error
.error:
    push word [bp-2]
    call ia16_emit_error
    add sp, 2
    call ia16_error_newline
    pop word [errno]
    pop bp
    ret

section .text.getprogname progbits alloc exec nowrite align=1
global getprogname
getprogname:
    mov ax, [ia16_progname_override]
    test ax, ax
    jnz .saved
    mov ax, [IA16_ARGV]
    jmp ia16_progname_base
.saved:
    ret

section .text.setprogname progbits alloc exec nowrite align=1
global setprogname
setprogname:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    test ax, ax
    jz .save
    call ia16_progname_base
.save:
    mov [ia16_progname_override], ax
    pop bp
    ret

section .text.ia16_progname_base progbits alloc exec nowrite align=1
ia16_progname_base:
    push si
    mov si, ax
    mov ax, ia16_empty_name
    test si, si
    jz .return
    mov ax, si
.next:
    mov dl, [si]
    inc si
    test dl, dl
    jz .return
    cmp dl, '/'
    jne .next
    mov ax, si
    jmp .next
.return:
    pop si
    ret

section .bss.ia16_progname nobits alloc noexec write align=2
ia16_progname_override resw 1

%macro ia16_diagnostic_entry 4
section .text.%1 progbits alloc exec nowrite align=1
global %1
%1:
    push bp
    mov bp, sp
    %assign format_offset 4
    %ifidni %2, terminate
        %assign format_offset format_offset+2
    %endif
    %ifidni %3, error_code
        mov ax, [bp+format_offset]
        %assign format_offset format_offset+2
        stc
    %elifidni %3, errno
        mov ax, [errno]
        stc
    %else
        xor ax, ax
    %endif
    mov dx, [bp+format_offset]
    %ifidni %4, argument_list
        mov cx, [bp+format_offset+2]
    %else
        lea cx, [bp+format_offset+2]
    %endif
    call ia16_diagnostic
    pop bp
    %ifidni %2, terminate
        jmp exit
    %else
        ret
    %endif
%endmacro

ia16_diagnostic_entry warn, return, errno, variadic
ia16_diagnostic_entry warnx, return, plain, variadic
ia16_diagnostic_entry warnc, return, error_code, variadic
ia16_diagnostic_entry vwarn, return, errno, argument_list
ia16_diagnostic_entry vwarnx, return, plain, argument_list
ia16_diagnostic_entry vwarnc, return, error_code, argument_list
ia16_diagnostic_entry err, terminate, errno, variadic
ia16_diagnostic_entry errx, terminate, plain, variadic
ia16_diagnostic_entry errc, terminate, error_code, variadic
ia16_diagnostic_entry verr, terminate, errno, argument_list
ia16_diagnostic_entry verrx, terminate, plain, argument_list
ia16_diagnostic_entry verrc, terminate, error_code, argument_list

section .text.ia16_diagnostic progbits alloc exec nowrite align=1
; Carry selects an error suffix with code AX. DX is the format and CX is
; its va_list. Preserve the caller's errno even if output fails.
ia16_diagnostic:
    push bp
    mov bp, sp
    push word [errno]
    pushf
    push ax
    push si
    push di
    mov si, dx
    mov di, cx
    call getprogname
    call ia16_puts_error
    mov ax, ia16_error_separator
    call ia16_puts_error
    test si, si
    jz .suffix
    push di
    push si
    push word [stderr]
    call vfprintf
    add sp, 6
.suffix:
    test word [bp-4], 1
    je .newline
    test si, si
    jz .emit
    mov ax, ia16_error_separator
    call ia16_puts_error
.emit:
    push word [bp-6]
    call ia16_emit_error
    add sp, 2
.newline:
    call ia16_error_newline
    mov ax, [bp-2]
    mov [errno], ax
    pop di
    pop si
    leave
    ret

section .text.ia16_error_output progbits alloc exec nowrite align=1
ia16_emit_error:
    push bp
    mov bp, sp
    push word [bp+4]
    call strerror
    leave
    jmp ia16_puts_error

ia16_error_newline:
    mov ax, ia16_error_line_end
ia16_puts_error:
    push word [stderr]
    push ax
    call fputs
    add sp, 4
    ret

; Keep the immutable table with the program text. Compact executables
; have room for 512 bytes of initialized writable data.
section .text.ia16_errors progbits alloc exec nowrite align=1
ia16_error_table:
    dw 0, ia16_no_error
    dw 1, ia16_no_permission
    dw 2, ia16_no_entry
    dw 5, ia16_io_error
    dw 7, ia16_arguments_too_long
    dw 8, ia16_bad_executable
    dw 9, ia16_bad_descriptor
    dw 10, ia16_no_child
    dw 12, ia16_no_memory
    dw 13, ia16_access_denied
    dw 14, ia16_bad_address
    dw 17, ia16_file_exists
    dw 20, ia16_not_directory
    dw 22, ia16_invalid_argument
    dw 24, ia16_too_many_descriptors
    dw 25, ia16_not_terminal
    dw 27, ia16_file_too_large
    dw 28, ia16_no_space
    dw 34, ia16_range_error
    dw 35, ia16_try_again
    dw 47, ia16_address_family
    dw 63, ia16_name_too_long
    dw 78, ia16_not_implemented
    dw 84, ia16_overflow
ia16_error_table_end:
ia16_no_error db "No error",0
ia16_no_permission db "Operation not permitted",0
ia16_no_entry db "No such file or directory",0
ia16_io_error db "Input/output error",0
ia16_arguments_too_long db "Argument list too long",0
ia16_bad_executable db "Exec format error",0
ia16_bad_descriptor db "Bad file descriptor",0
ia16_no_child db "No child processes",0
ia16_no_memory db "Cannot allocate memory",0
ia16_access_denied db "Permission denied",0
ia16_bad_address db "Bad address",0
ia16_file_exists db "File exists",0
ia16_not_directory db "Not a directory",0
ia16_invalid_argument db "Invalid argument",0
ia16_too_many_descriptors db "Too many open files",0
ia16_not_terminal db "Inappropriate ioctl for device",0
ia16_file_too_large db "File too large",0
ia16_no_space db "No space left on device",0
ia16_range_error db "Result too large",0
ia16_try_again db "Resource temporarily unavailable",0
ia16_address_family db "Address family not supported",0
ia16_name_too_long db "File name too long",0
ia16_not_implemented db "Function not implemented",0
ia16_overflow db "Value too large for data type",0
ia16_unknown_error db "Unknown error",0

section .rodata.ia16_diagnostic progbits alloc noexec nowrite align=1
ia16_error_separator db ": ",0
ia16_error_line_end db 10,0
ia16_empty_name db 0
