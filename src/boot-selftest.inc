; Automatic console input for emulator tests. The rebuilt COM comes from
; the stock DOS companion and omits this test-only code.
selftest_boot:
    call cmd_srcmount
    test ax, ax
    jnz .failed
    mov si, U(selftest_true)
    call cmd_cc
    test ax, ax
    jnz .failed
    mov si, U(selftest_program)
    call execute_line
    test ax, ax
    jnz .failed
    mov si, U(selftest_source)
    call cmd_write
    test ax, ax
    jnz .failed
    mov si, U(selftest_c_path)
    call cmd_cc
    test ax, ax
    jnz .failed
    mov si, U(selftest_program)
    call execute_line
    cmp ax, 23
    jne .failed
    mov si, U(selftest_fdappend)
    call cmd_cc
    test ax, ax
    jnz .failed
    mov si, U(selftest_fd_create)
    call run_line_from
    test ax, ax
    jnz .failed
    mov si, U(selftest_fdcat)
    call cmd_cc
    test ax, ax
    jnz .failed
    mov si, U(selftest_fd_args)
    call execute_line
    test ax, ax
    jnz .failed
    call cmd_bootstrap
    test ax, ax
    jnz .failed
    mov si, U(selftest_export)
    call cmd_uuencode
    test ax, ax
    jnz .failed
    ret
.failed:
    say selftest_failure
    ret

selftest_source db 'p.c int main(){return getuid()+strcmp("a","a")+fputs("Native 286 C program ran\n",stdout)+23;}',0
selftest_c_path db "p.c",0
selftest_true db "/usr/src/freebsd-2.2.8/usr.bin/true/true.c",0
selftest_program db "./a.out",0
selftest_fdappend db "/usr/src/usr.bin/fdappend/fdappend.c",0
selftest_fd_create db "./a.out /tmp/native-proof < /etc/issue",0
selftest_fdcat db "/usr/src/usr.bin/fdcat/fdcat.c",0
selftest_fd_args db "./a.out /etc/fstab /tmp/native-proof",0
selftest_export db "/usr/obj/FULL286.COM NATIVE.COM",0
selftest_failure db "286BSD boot self-test failed",13,10,0
