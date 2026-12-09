overlay_assemble_clock_result:
    call assemble_clock
    mov ax, 0
    adc ax, 0
    ret

%include "as-engine.inc"
%include "as-encode.inc"
%include "as-patterns.inc"
%include "as-command.inc"
%include "as-native.inc"
%define cmd_bootstrap overlay_bootstrap
%define cmd_bootstrap_argument overlay_bootstrap_argument
%include "bootstrap-command.inc"
%undef cmd_bootstrap
%undef cmd_bootstrap_argument
