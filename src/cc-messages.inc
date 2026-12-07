%ifdef CF_COMMAND_OVERLAYS
cc_usage db "usage: cc [-DNAME[=VALUE]] [-o PATH] FILE.c",13,10,0
%else
cc_usage db "usage: cc [-o PATH] FILE.c",13,10,0
%endif
syntax_msg db 'cc: unsupported syntax, name, or program size; see man cc',13,10,0
%ifdef CF_EXTENDED_IO
cc_near_line db "cc: near source line ",0
%endif
compiled db "cc: a.out: ",0
code_bytes db " bytes of 80286 code",13,10,0

cc_written db "cc: wrote ",0

