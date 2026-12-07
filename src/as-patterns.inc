asm_patterns:
    dw U(pattern_jmp), U(asm_jmp)
    dw U(pattern_call), U(asm_call)
    dw U(pattern_jz), U(asm_jz)
    dw U(pattern_jnz), U(asm_jnz)
    dw U(pattern_mov_ah), U(asm_mov_ah)
    dw U(pattern_mov_al), U(asm_mov_al)
    dw U(pattern_mov_ax), U(asm_mov_ax)
    dw U(pattern_cmp_ax), U(asm_cmp_ax)
    dw U(pattern_add_ax), U(asm_add_ax)
    dw U(pattern_sub_ax), U(asm_sub_ax)
    dw U(pattern_push), U(asm_push)
    dw U(pattern_pop), U(asm_pop)
    dw U(pattern_inc), U(asm_inc)
    dw U(pattern_dec), U(asm_dec)
    dw U(pattern_out), U(asm_out)
    dw U(pattern_ret), U(asm_ret)
    dw U(pattern_nop), U(asm_nop)
    dw U(pattern_cli), U(asm_cli)
    dw U(pattern_sti), U(asm_sti)
    dw U(pattern_db), U(asm_db)
    dw U(pattern_dw), U(asm_dw)
    dw 0
pattern_jmp db "jmp ",0
pattern_call db "call ",0
pattern_jz db "jz ",0
pattern_jnz db "jnz ",0
pattern_mov_ah db "mov al, ah",0
pattern_mov_al db "mov al,",0
pattern_mov_ax db "mov ax,",0
pattern_cmp_ax db "cmp ax,",0
pattern_add_ax db "add ax,",0
pattern_sub_ax db "sub ax,",0
pattern_push db "push ",0
pattern_pop db "pop ",0
pattern_inc db "inc ",0
pattern_dec db "dec ",0
asm_register_names dw 'ax','cx','dx','bx','sp','bp','si','di'
pattern_out db "out ",0
pattern_ret db "ret",0
pattern_nop db "nop",0
pattern_cli db "cli",0
pattern_sti db "sti",0
pattern_db db "db ",0
pattern_dw db "dw ",0
asm_out_suffix db ", al",0
asm_file db "as: source file required",13,10,0
asm_error db "as: invalid instruction or too much code at line ",0
