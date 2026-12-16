# Visit each directory in order and run the requested make target.
DESTDIR?=
SUBDIR?=

.MAIN: all
.PHONY: all clean cleandepend depend install

all:
	@sh /usr/share/mk/subdir.sh ${MAKE:Q} "$@" DESTDIR=${DESTDIR:Q} ${SUBDIR:Q}

clean:
	@sh /usr/share/mk/subdir.sh ${MAKE:Q} "$@" DESTDIR=${DESTDIR:Q} ${SUBDIR:Q}

cleandepend:
	@sh /usr/share/mk/subdir.sh ${MAKE:Q} "$@" DESTDIR=${DESTDIR:Q} ${SUBDIR:Q}

depend:
	@sh /usr/share/mk/subdir.sh ${MAKE:Q} "$@" DESTDIR=${DESTDIR:Q} ${SUBDIR:Q}

install:
	@sh /usr/share/mk/subdir.sh ${MAKE:Q} "$@" DESTDIR=${DESTDIR:Q} ${SUBDIR:Q}
