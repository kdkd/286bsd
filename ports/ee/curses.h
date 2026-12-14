#ifndef EE_CURSES_H
#define EE_CURSES_H

#include <stdio.h>

typedef struct window WINDOW;
extern int COLS, LINES;
#define FALSE 0
#define TRUE 1

#define KEY_DOWN	0402
#define KEY_UP		0403
#define KEY_LEFT	0404
#define KEY_RIGHT	0405
#define KEY_HOME	0406
#define KEY_BACKSPACE	0407
#define KEY_F0		0410
#define KEY_F(n) 	(KEY_F0+(n))
#define KEY_DL		0510
#define KEY_IL		0511
#define KEY_DC		0512
#define KEY_NPAGE	0522
#define KEY_PPAGE	0523
#define KEY_END	0550

void initscr(void);
WINDOW *newwin(int, int, int, int);
int delwin(WINDOW *);
int endwin(void);
int wmove(WINDOW *, int, int);
int waddch(WINDOW *, int);
int waddstr(WINDOW *, const char *);
int wprintw(WINDOW *, const char *, ...);
int werase(WINDOW *);
int wclrtobot(WINDOW *);
int wclrtoeol(WINDOW *);
int wdeleteln(WINDOW *);
int winsertln(WINDOW *);
int wstandout(WINDOW *);
int wstandend(WINDOW *);
int wrefresh(WINDOW *);
int wnoutrefresh(WINDOW *);
int touchwin(WINDOW *);
int clearok(WINDOW *, int);
int wgetch(WINDOW *);
int ee_access(const char *, int);

/* The worker console delivers raw keys without echo. This renderer
 * handles ANSI movement keys and draws changed rows directly. */
#define noecho() ((void)0)
#define echo() ((void)0)
#define raw() ((void)0)
#define noraw() ((void)0)
#define nonl() ((void)0)
#define nl() ((void)0)
#define savetty() ((void)0)
#define resetty() ((void)0)
#define idlok(w, b) ((void)0)
#define keypad(w, b) ((void)0)

#endif
