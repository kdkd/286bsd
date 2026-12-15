#ifndef _SYS_VGA_H_
#define _SYS_VGA_H_

#define VGA_ENTER       0
#define VGA_LEAVE       1
#define VGA_PALETTE     2
#define VGA_WRITE       3
#define VGA_PRESENT     4
#define VGA_TEXT        5
#define VGA_MOUSE_OPEN  6
#define VGA_MOUSE_HIDE  8
#define VGA_MOUSE_READ  9
#define VGA_KEY         10

/* The native compiler supplies these constants and the vga call. */
#ifndef __286BSD__
#define VGA_WIDTH       320
#define VGA_HEIGHT      200

int vga(int operation, char *buffer, int count, int offset, int color);
#endif

#endif
