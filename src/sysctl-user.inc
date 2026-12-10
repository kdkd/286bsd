cmd_sysctl:
%ifdef CF_COMMAND_OVERLAYS
    call read_hostname
%endif
    mov byte [U(sysctl_flags)], 0
    mov byte [U(sysctl_failed)], 0
.option:
    cmp byte [si], '-'
    jne .operands
    inc si
.flag:
    lodsb
    cmp al, 'a'
    je .all
    cmp al, 'n'
    jne .usage
    or byte [U(sysctl_flags)], 1
    jmp .more
.all:
    or byte [U(sysctl_flags)], 2
.more:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.operands:
    test byte [U(sysctl_flags)], 2
    jnz .list
    cmp byte [si], 0
    je .usage
.name:
    call split_argument
    push bx
    mov bx, U(sysctl_table)
.lookup:
    mov di, [bx]
    test di, di
    jz .unknown
    call same
    je .found
    add bx, 4
    jmp .lookup
.found:
    call sysctl_emit
    jmp .advance
.unknown:
    push si
    say sysctl_unknown
    pop si
    call print
    say newline
    mov byte [U(sysctl_failed)], 1
.advance:
    pop si
    call skip_spaces
    cmp byte [si], 0
    jne .name
    xor ax, ax
    mov al, [U(sysctl_failed)]
    ret
.list:
    cmp byte [si], 0
    jne .usage
    mov bx, U(sysctl_table)
.row:
    mov di, [bx]
    test di, di
    jz ok
    push bx
    call sysctl_emit
    pop bx
    add bx, 4
    jmp .row
.usage:
    say sysctl_usage
    mov ax, 1
    ret

sysctl_emit:
    push word [bx+2]
    test byte [U(sysctl_flags)], 1
    jnz .value
    mov si, di
    call print
    say sysctl_separator
.value:
    pop si
    cmp si, 1
    je .clock
%ifdef CF_COMMAND_OVERLAYS
    cmp si, 2
    je .model
%endif
    test si, si
    jz .memory
    call print
    jmp .ending
.memory:
    mov bx, 1
    sys SYS_MEMINFO
    mov bx, 1024
    mul bx
    call print_dword
    jmp .ending
.clock:
    mov bx, 2
    sys SYS_MEMINFO
    call print_number
%ifdef CF_COMMAND_OVERLAYS
    jmp short .ending
.model:
    call sysctl_print_model
%endif
.ending:
    say newline
    ret

%ifdef CF_COMMAND_OVERLAYS
sysctl_print_model:
    mov bx, 3
    sys SYS_MEMINFO
    mov si, U(sysctl_at)
    cmp ax, 3
    jne .print
    mov si, U(sysctl_at386)
.print:
    jmp print
%endif

sysctl_table:
    dw U(sysctl_ostype), U(system_name)
    dw U(sysctl_osrelease), U(uname_release)
    dw U(sysctl_version), U(uname_version)
    dw U(sysctl_ident), U(uname_ident)
    dw U(sysctl_hostname), U(hostname)
    dw U(sysctl_machine), U(machine)
    dw U(sysctl_arch), U(machine)
%ifdef CF_COMMAND_OVERLAYS
    dw U(sysctl_model), 2
%else
    dw U(sysctl_model), U(sysctl_at)
%endif
    dw U(sysctl_ncpu), U(sysctl_one)
    dw U(sysctl_clockrate), 1
    dw U(sysctl_physmem), 0
    dw 0
sysctl_ostype db "kern.ostype",0
sysctl_osrelease db "kern.osrelease",0
sysctl_version db "kern.version",0
sysctl_ident db "kern.ident",0
sysctl_hostname db "kern.hostname",0
sysctl_machine db "hw.machine",0
sysctl_arch db "hw.machine_arch",0
sysctl_model db "hw.model",0
sysctl_ncpu db "hw.ncpu",0
sysctl_clockrate db "hw.clockrate",0
sysctl_physmem db "hw.physmem",0
sysctl_at db "80286-compatible AT",0
%ifdef CF_COMMAND_OVERLAYS
sysctl_at386 db "i386+ AT",0
%endif
sysctl_one db "1",0
sysctl_separator db ": ",0
sysctl_usage db "usage: sysctl [-n] NAME ... | sysctl -a",13,10,0
sysctl_unknown db "sysctl: unknown OID ",0
sysctl_flags db 0
sysctl_failed db 0
