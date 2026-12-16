SRCS?=${LIB}.c
AR?=ar
DESTDIR?=
PREFIX?=/usr/local
LIBDIR?=${PREFIX}/lib
_ARCHIVE=lib${LIB}.a
_SOURCES=${SRCS:M*.c}
_BASENAMES=${_SOURCES:T}
_OBJECTS=${_BASENAMES:.c=.o}
_COMPILE=${CC} ${CPPFLAGS} ${CFLAGS} -c ${_SOURCES}

.MAIN: all
.PHONY: all clean install

all: ${_ARCHIVE}

${_ARCHIVE}: ${SRCS}
	/usr/bin/ash -c ${_COMPILE:Q}
	sh /usr/share/mk/libarchive.sh ${.TARGET:Q} ${AR:Q} ${_OBJECTS}

clean:
	rm -f ${_ARCHIVE} ${_OBJECTS}

install: ${_ARCHIVE}
	mkdir -p "${DESTDIR}${LIBDIR}"
	cp -f ${_ARCHIVE:Q} "${DESTDIR}${LIBDIR}/${_ARCHIVE}"
