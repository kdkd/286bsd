%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-make-imports.inc"
%else
%include "shell-make-imports.inc"
%endif
org shell_overlay_base
%include "make-recipe.inc"
%include "make-substitute.inc"
%include "make-normalize.inc"
%include "make-options.inc"
%include "make-current.inc"
%include "make-state.inc"
%include "iostat.inc"
%define cmd_cksum overlay_cksum
%include "cksum.inc"
%undef cmd_cksum
%include "md5.inc"
%include "pipeline-messages.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-make-symbols.inc"
%include "resident-symbol-table.inc"
%endif
