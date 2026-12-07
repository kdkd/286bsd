; AL is an identifier character. Carry is clear for letters, digits or '_'.
cc_id_char:
    cmp al, '_'
    je .yes
    cmp al, '0'
    jb .no
    cmp al, '9'
    jbe .yes
    or al, 0x20
    cmp al, 'a'
    jb .no
    cmp al, 'z'
    ja .no
.yes:
    clc
    ret
.no:
    stc
    ret
