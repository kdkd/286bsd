cmd_run:
    cmp byte [U(executable_ready)], 0
    je file_error
    push si
    mov si, U(cwd_path)
    mov di, U(executable_directory)
    call same
    pop si
    jne file_error
    xor dx, dx
    xor cx, cx
    mov word [U(native_name)], U(binary_name)
    jmp start_program
