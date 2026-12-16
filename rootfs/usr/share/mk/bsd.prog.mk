# Build and install a C program with 286BSD's native cc.
SRCS?=${PROG}.c
DESTDIR?=
PREFIX?=/usr/local
BINDIR?=${PREFIX}/bin
MANDIR?=/usr/man
MAN1?=${PROG}.1
DEPENDFILE?=.depend
_BSD_CC=${CC} ${CPPFLAGS} ${CFLAGS}
_BSD_LINK=${_BSD_CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:M*.c} ${LDADD}
_BSD_DEPS=${_BSD_CC} -M ${SRCS:M*.c}

.if "${CC}" == "/usr/bin/cc"
_BSD_BUILD=/usr/bin/ash -c ${_BSD_LINK:Q}
_BSD_MKDEP=/usr/bin/ash -c ${_BSD_DEPS:Q}
.else
_BSD_BUILD=${_BSD_LINK}
_BSD_MKDEP=${_BSD_DEPS}
.endif

.if !empty(DEPENDFILE:M/*)
.sinclude "${DEPENDFILE}"
.else
.sinclude "${.CURDIR}/${DEPENDFILE}"
.endif

.MAIN: all
.PHONY: all clean cleandepend depend install

all: ${PROG}

${PROG}: ${SRCS} ${DPADD} ${_BSD_HEADERS}
	${_BSD_BUILD}

clean:
	rm -f ${PROG}

depend:
	${_BSD_MKDEP} > ${DEPENDFILE:Q}.raw.$$$$ || (rm -f ${DEPENDFILE:Q}.raw.$$$$; false)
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
