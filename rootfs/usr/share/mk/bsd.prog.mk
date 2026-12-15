# Build and install a single C translation unit with 286BSD's native cc.
SRCS?=${PROG}.c
DESTDIR?=
PREFIX?=/usr/local
BINDIR?=${PREFIX}/bin
MANDIR?=/usr/man
MAN1?=${PROG}.1
DEPENDFILE?=.depend
_BSD_CC=${CC} ${CPPFLAGS} ${CFLAGS}

.if !empty(DEPENDFILE:M/*)
.sinclude "${DEPENDFILE}"
.else
.sinclude "${.CURDIR}/${DEPENDFILE}"
.endif

.MAIN: all
.PHONY: all clean cleandepend depend install

all: ${PROG}

${PROG}: ${SRCS} ${_BSD_HEADERS}
	${_BSD_CC} -o ${.TARGET} ${SRCS:M*.c}

clean:
	rm -f ${PROG}

depend:
	${_BSD_CC} -M ${SRCS:M*.c} > ${DEPENDFILE:Q}.raw.$$$$ || (rm -f ${DEPENDFILE:Q}.raw.$$$$; false)
	sh /usr/share/mk/progdepend.sh ${DEPENDFILE:Q} ${DEPENDFILE:Q}.raw.$$$$

cleandepend:
	rm -f ${DEPENDFILE:Q}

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
