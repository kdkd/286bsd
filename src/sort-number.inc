%define SORT_KEY_SIGN 0
%define SORT_KEY_INTEGER 2
%define SORT_KEY_INT_SIZE 4
%define SORT_KEY_FRACTION 6
%define SORT_KEY_FRAC_SIZE 8
%define SORT_KEY_BYTES 10

; Compare the entries immediately before and at BP. Return a signed order.
sort_numeric_compare:
    push dx
    mov si, [bp-4]
    mov cx, [bp-2]
    call sort_select_key
    mov di, U(sort_key_left)
    call sort_numeric_key
    mov si, [bp]
    mov cx, [bp+2]
    call sort_select_key
    mov di, U(sort_key_right)
    call sort_numeric_key
    mov dx, [U(sort_key_left)+SORT_KEY_SIGN]
    cmp dx, [U(sort_key_right)+SORT_KEY_SIGN]
    jl .less
    jg .greater
    test dx, dx
    jz .equal
    mov cx, [U(sort_key_left)+SORT_KEY_INT_SIZE]
    cmp cx, [U(sort_key_right)+SORT_KEY_INT_SIZE]
    jne .magnitude
    mov si, [U(sort_key_left)+SORT_KEY_INTEGER]
    mov di, [U(sort_key_right)+SORT_KEY_INTEGER]
    jcxz .fraction
    repe cmpsb
    jne .magnitude
.fraction:
    mov cx, [U(sort_key_left)+SORT_KEY_FRAC_SIZE]
    cmp cx, [U(sort_key_right)+SORT_KEY_FRAC_SIZE]
    jbe .fraction_bytes
    mov cx, [U(sort_key_right)+SORT_KEY_FRAC_SIZE]
.fraction_bytes:
    mov si, [U(sort_key_left)+SORT_KEY_FRACTION]
    mov di, [U(sort_key_right)+SORT_KEY_FRACTION]
    jcxz .fraction_size
    repe cmpsb
    jne .magnitude
.fraction_size:
    mov ax, [U(sort_key_left)+SORT_KEY_FRAC_SIZE]
    cmp ax, [U(sort_key_right)+SORT_KEY_FRAC_SIZE]
    je .equal
.magnitude:
    mov ax, dx
    ja .done
    neg ax
    jmp .done
.less:
    mov ax, -1
    jmp .done
.greater:
    mov ax, 1
    jmp .done
.equal:
    xor ax, ax
.done:
    pop dx
    ret

; Strip leading integer zeros and trailing fractional zeros. Equal keys
; compare bytewise only after matching integer digit counts.
sort_leading_blanks:
    cmp si, bx
    jae .done
    cmp byte [si], ' '
    je .skip
    cmp byte [si], 9
    jne .done
.skip:
    inc si
    jmp sort_leading_blanks
.done:
    ret

sort_numeric_key:
    mov bx, si
    add bx, cx
    mov dx, 1
    call sort_leading_blanks
    cmp si, bx
    jae .integer
    cmp byte [si], '-'
    jne .leading_zero
    mov dx, -1
    inc si
.leading_zero:
    cmp si, bx
    jae .integer
    cmp byte [si], '0'
    jne .integer
    inc si
    jmp .leading_zero
.integer:
    mov [di+SORT_KEY_INTEGER], si
.integer_digit:
    cmp si, bx
    jae .integer_end
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .integer_end
    inc si
    jmp .integer_digit
.integer_end:
    mov ax, si
    sub ax, [di+SORT_KEY_INTEGER]
    mov [di+SORT_KEY_INT_SIZE], ax
    cmp si, bx
    jae .no_fraction
    cmp byte [si], '.'
    jne .no_fraction
    inc si
    mov [di+SORT_KEY_FRACTION], si
    mov cx, si
.fraction_digit:
    cmp si, bx
    jae .fraction_end
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .fraction_end
    inc si
    test al, al
    jz .fraction_digit
    mov cx, si
    jmp .fraction_digit
.fraction_end:
    sub cx, [di+SORT_KEY_FRACTION]
    jmp .record
.no_fraction:
    xor cx, cx
.record:
    mov [di+SORT_KEY_FRAC_SIZE], cx
    or cx, [di+SORT_KEY_INT_SIZE]
    jnz .nonzero
    xor dx, dx
.nonzero:
    mov [di+SORT_KEY_SIGN], dx
    ret

sort_key_left times SORT_KEY_BYTES db 0
sort_key_right times SORT_KEY_BYTES db 0
