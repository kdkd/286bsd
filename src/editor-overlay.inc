%define cmd_ed overlay_ed
%define cmd_edit overlay_edit
%define cmd_vi overlay_vi
%define cmd_viewbmp overlay_viewbmp
%define cmd_desk overlay_desk
%define cmd_browse overlay_browse
%include "editor.inc"
%include "screenedit.inc"
%include "bmp-view.inc"
%include "browse.inc"
%include "desk.inc"
%define cmd_who overlay_who
%define cmd_last overlay_last
%include "who.inc"
%undef cmd_who
%undef cmd_last
%undef cmd_ed
%undef cmd_edit
%undef cmd_vi
%undef cmd_viewbmp
%undef cmd_desk
%undef cmd_browse
%define cmd_cmp overlay_cmp
%define cmd_uuencode overlay_uuencode
%include "cmp.inc"
%include "uuencode.inc"
%undef cmd_cmp
%undef cmd_uuencode
%include "cat-format.inc"
%define cmd_logger overlay_logger
%define cmd_wall overlay_wall
%include "log-user.inc"
%undef cmd_logger
%undef cmd_wall
%include "time-pipeline.inc"
%define cmd_rm overlay_rm
%define cmd_rmdir overlay_rmdir
%include "remove.inc"
%undef cmd_rm
%undef cmd_rmdir
%ifdef CF_NATIVE_SOCKETS
%include "chmod.inc"
%endif

%include "script-shift.inc"
