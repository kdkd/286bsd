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
_COMPILE=${CC} ${CPPFLAGS} ${CFLAGS} -c
_DEPEND=${CC} ${CPPFLAGS} ${CFLAGS} -M ${_SOURCES}

.if empty(SRCS:N*.c)
_LIB_DEPS=${DEPENDFILE}
.else
_LIB_DEPS=-
.endif

.if !empty(DEPENDFILE:M/*)
.sinclude "${DEPENDFILE}"
.else
.sinclude "${.CURDIR}/${DEPENDFILE}"
.endif

.MAIN: all
.PHONY: all clean cleandepend depend install

all: ${_ARCHIVE}

${_ARCHIVE}: ${SRCS} ${_LIB_HEADERS}
	sh /usr/share/mk/libarchive.sh ${.TARGET:Q} ${AR:Q} ${_LIB_DEPS:Q} ${_COMPILE:Q} ${_SOURCES:Q}

clean:
	rm -f ${_ARCHIVE} ${_ARCHIVE}.flags ${_OBJECTS}

depend:
	/usr/bin/ash -c ${_DEPEND:Q} > ${DEPENDFILE:Q}.raw.$$$$ || (rm -f ${DEPENDFILE:Q}.raw.$$$$; false)
	sh /usr/share/mk/progdepend.sh ${DEPENDFILE:Q} ${DEPENDFILE:Q}.raw.$$$$ library ${_COMPILE:Q}

cleandepend:
	rm -f ${DEPENDFILE:Q}

install: ${_ARCHIVE}
	mkdir -p "${DESTDIR}${LIBDIR}"
	cp -f ${_ARCHIVE:Q} "${DESTDIR}${LIBDIR}/${_ARCHIVE}"
