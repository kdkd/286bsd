%include "assemble-shell.inc"
%include "/usr/src/sys/kern/shell-make-imports.inc"
org shell_overlay_base
%include "make-recipe.inc"
%include "make-substitute.inc"
%include "make-normalize.inc"
