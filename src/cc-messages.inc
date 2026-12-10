%ifdef CF_COMMAND_OVERLAYS
cc_usage db "usage: cc [-DNAME[=VALUE]] [-UNAME] [-I DIR] [-o PATH] FILE.c",13,10,0
cc_version_option db "--version",0
cc_verbose_option db "-v",0
cc_version_text db "286BSD cc ",BSD_RELEASE," (",BSD_MACHINE,")",13,10,0
%else
cc_usage db "usage: cc [-o PATH] FILE.c",13,10,0
%endif
syntax_msg db 'cc: unsupported syntax or size; see man cc',13,10,0
%ifdef CF_COMMAND_OVERLAYS
cc_source_large db "cc: source too large",13,10,0
cc_code_large db "cc: code too large",13,10,0
cc_diagnostic dw 0
%endif
%ifdef CF_EXTENDED_IO
cc_near_line db "cc: near source line ",0
%endif
cc_written db "cc: wrote ",0
code_bytes db " bytes of 80286 code",13,10,0

