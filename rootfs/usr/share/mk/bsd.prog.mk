# Build and install a single C translation unit with 286BSD's native cc.
SRCS?=${PROG}.c
DESTDIR?=/spool
BINDIR?=/bin
MANDIR?=/usr/share/man
MAN1?=${PROG}.1

.MAIN: all
.PHONY: all clean install

all: ${PROG}

${PROG}: ${SRCS}
	${CC} ${CPPFLAGS} ${CFLAGS} -o ${.TARGET} ${SRCS:M*.c}

clean:
	rm -f ${PROG}

install: ${PROG}
	mkdir -p "${DESTDIR}${BINDIR}"
	cp -f ${PROG:Q} "${DESTDIR}${BINDIR}/${PROG:T}"
	chmod +x "${DESTDIR}${BINDIR}/${PROG:T}"
.ifndef NOMAN
.if !empty(MAN1)
.if exists(${MAN1})
	mkdir -p "${DESTDIR}${MANDIR}/man1"
	cp -f ${MAN1:Q} "${DESTDIR}${MANDIR}/man1/${MAN1:T}"
.endif
.endif
.endif
