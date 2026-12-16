SRCS?=${LIB}.c
AR?=ar
DESTDIR?=
PREFIX?=/usr/local
LIBDIR?=${PREFIX}/lib
DEPENDFILE?=.depend
_ARCHIVE=lib${LIB}.a
_SOURCES=${SRCS:M*.c}
_BASENAMES=${_SOURCES:T}
_OBJECTS=${_BASENAMES:.c=.o}
_COMPILE=${CC} ${CPPFLAGS} ${CFLAGS} -c ${_SOURCES}
_DEPEND=${CC} ${CPPFLAGS} ${CFLAGS} -M ${_SOURCES}

.if !empty(DEPENDFILE:M/*)
.sinclude "${DEPENDFILE}"
.else
.sinclude "${.CURDIR}/${DEPENDFILE}"
.endif

.MAIN: all
.PHONY: all clean cleandepend depend install

all: ${_ARCHIVE}

${_ARCHIVE}: ${SRCS} ${_LIB_HEADERS}
	/usr/bin/ash -c ${_COMPILE:Q}
	sh /usr/share/mk/libarchive.sh ${.TARGET:Q} ${AR:Q} ${_OBJECTS}

clean:
	rm -f ${_ARCHIVE} ${_OBJECTS}

depend:
	/usr/bin/ash -c ${_DEPEND:Q} > ${DEPENDFILE:Q}.raw.$$$$ || (rm -f ${DEPENDFILE:Q}.raw.$$$$; false)
	sh /usr/share/mk/progdepend.sh ${DEPENDFILE:Q} ${DEPENDFILE:Q}.raw.$$$$ library

cleandepend:
	rm -f ${DEPENDFILE:Q}

install: ${_ARCHIVE}
	mkdir -p "${DESTDIR}${LIBDIR}"
	cp -f ${_ARCHIVE:Q} "${DESTDIR}${LIBDIR}/${_ARCHIVE}"
