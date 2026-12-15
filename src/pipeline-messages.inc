overlay_pipeline_syntax_message:
    say pipeline_usage
    ret
pipeline_usage db "sh: up to eight pipeline commands. Use a space before redirects.",13,10,0

overlay_disk_input_error:
    say disk_input_message
    mov ax, 1
    ret
disk_input_message db "sh: input needs a stream reader",13,10,0

overlay_script_usage:
    say script_usage_text
    mov ax, 1
    ret

script_usage_text db "usage: sh [-efux] [-o OPTION] FILE [ARG ...] | sh [-efux] [-o OPTION] -c COMMAND",13,10
                  db "       sh [-efux] [-o OPTION] -s [ARG ...] < FILE",13,10,0
