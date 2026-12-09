%macro sys 1
    mov ax, %1
    int SYSCALL
%endmacro
