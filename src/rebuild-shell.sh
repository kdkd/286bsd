#!/bin/sh
set -e

obj=/spool
flags='-I /usr/src/sys/kern -b'
overlay_flags='-I /usr/src/sys/kern -b'
as_progress=
if [ "${1:-}" = -n ]; then
    shift
    if cat /usr/src/sys/kern/net/shell-resident-imports.inc > /dev/null; then
        obj=/usr/build
    else
        echo "rebuild-shell: server source maps are missing"
        exit 1
    fi
    flags='-DNATIVE_SHELL_NET=1 -I /usr/src/sys/kern -b'
    overlay_flags='-DNATIVE_SHELL_NET=2 -I /usr/src/sys/kern -b'
    if [ "${1:-}" = -f ] && [ "$#" -ge 2 ]; then
        NET_FLAGS="$2"
        shift 2
    fi
fi

if [ "$#" -gt 1 ]; then
    echo "usage: rebuild-shell.sh [-n] [overlay|all] or rebuild-shell.sh -n [-f flags] world|resume|kernel|clean"
    exit 2
fi
part=${1:-all}
world=no
resume=no
if [ "$part" = world ] || [ "$part" = resume ]; then
    if [ "$obj" = /spool ]; then
        echo "rebuild-shell: use -n $part to build the server"
        exit 2
    fi
    if [ "$part" = resume ]; then
        resume=yes
    fi
    part=all
    world=yes
    as_progress=-p
    flags="$as_progress $flags"
    overlay_flags="$as_progress $overlay_flags"
fi
if [ "$world" = yes ] || [ "$part" = kernel ]; then
    if [ -z "${NET_FLAGS:-}" ]; then
        if dmesg | grep -q '^wdc0: XTIDE PIO '; then
            NET_FLAGS=-DCF_XTIDE=1
        fi
        netbase=$(dmesg | sed -n 's/^ne0: .* at \(0x[0-9a-f][0-9a-f]0\).*/\1/p')
        if [ -n "$netbase" ]; then
            NET_FLAGS="${NET_FLAGS:-} -DNE2K_BASE=$netbase"
        fi
        if dmesg | grep -q '^rootfs: .* on DOS CF, separate I&D'; then
            NET_FLAGS="${NET_FLAGS:-} -DCF_SPLIT_EXEC=1"
        fi
    fi
    if dmesg | grep -q '^rootfs: CF slot [AB],'; then
        NET_FLAGS="${NET_FLAGS:-} -DCF_RAW_INSTALL=1"
    fi
fi
case "$part" in
    clean)
        if [ "$obj" = /spool ]; then
            echo "rebuild-shell: use -n clean to remove server build outputs"
            exit 2
        fi
        [ -d "$obj" ] || exit 0
        rm -f "$obj/cfinstall" "$obj/ready" "$obj/install" "$obj/shell.bin" "$obj/linked-kernel.com" "$obj/286net.rt"
        rm -f "$obj/linked-shell.inc" "$obj/kernel-relocs.inc" "$obj/resident-relocs.inc"
        rm -f "$obj/resident-link.inc" "$obj/resident-link.new" "$obj/resident-map.sym" "$obj/resident-check.inc"
        rm -f "$obj/cc-link.inc" "$obj/cc-library-link.inc" "$obj/cc-layout.sym" "$obj/cc-library.sym"
        rm -f "$obj/cc-ready" "$obj/cc-ready.new" "$obj/cc-dir" "$obj/cc-dir.new" "$obj/assembled"
        rm -f "$obj/resident.sym" "$obj/runtime.sym" "$obj/cc-lib.ovl" "$obj/as-storage.ovl"
        rm -f "$obj/cc.sym" "$obj/cc.ovl" "$obj/make.sym" "$obj/make.ovl" "$obj/as.sym" "$obj/as.ovl"
        rm -f "$obj/files.sym" "$obj/files.ovl" "$obj/editor.sym" "$obj/editor.ovl"
        rm -f "$obj/filters.sym" "$obj/filters.ovl" "$obj/admin.sym" "$obj/admin.ovl"
        rm -f "$obj/language.sym" "$obj/language.ovl" "$obj/pager.sym" "$obj/pager.ovl"
        rm -f "$obj/pipeline.sym" "$obj/pipeline.ovl"
        rmdir "$obj" >/dev/null 2>&1 || :
        exit 0
        ;;
    kernel)
        if [ "$obj" = /spool ]; then
            echo "rebuild-shell: use -n kernel to relink the server"
            exit 2
        fi
        if ! cmp -s "$obj/ready" /etc/build-id; then
            echo "rebuild-shell: run a full server shell rebuild first"
            exit 1
        fi
        make -f /usr/src/sys/kern/Makefile.net-shell NET_FLAGS="${NET_FLAGS:-}" native-world
        exit 0
        ;;
    all)
        if [ "$obj" = /spool ]; then
            make -f /usr/src/sys/kern/Makefile.at native-as-storage
        elif [ "$resume" = no ]; then
            mkdir -p "$obj"
        fi
        ;;
    cc|make|as|files|editor|filters|admin|language|pager|pipeline)
        if [ ! -f "$obj/resident-link.inc" ]; then
            echo "rebuild-shell: run a full shell rebuild first"
            exit 1
        fi
        if [ "$obj" != /spool ] && ! cmp -s "$obj/ready" /etc/build-id; then
            echo "rebuild-shell: run a full server shell rebuild first"
            exit 1
        fi
        ;;
    *)
        echo "rebuild-shell: unknown overlay $part"
        exit 2
        ;;
esac

if [ "$resume" = yes ]; then
    if ! cmp -s "$obj/cc-ready" /etc/build-id; then
        echo "rebuild-shell: no compiler checkpoint for this source image"
        exit 1
    fi
    if ! pwd | cmp -s - "$obj/cc-dir"; then
        echo "rebuild-shell: compiler checkpoint belongs to another directory"
        exit 1
    fi
    for output in cc.sym cc.ovl cc-lib.ovl cc-link.inc cc-library-link.inc
    do
        if [ ! -s "$obj/$output" ]; then
            echo "rebuild-shell: compiler checkpoint is missing $output"
            exit 1
        fi
    done
    if [ ! -x /spool/symdefs ]; then
        echo "rebuild-shell: compiler checkpoint is missing symdefs"
        exit 1
    fi
    echo "Reusing the completed compiler build."
fi
if [ "$obj" != /spool ]; then
    rm -f "$obj/ready" "$obj/install"
    if [ "$resume" = no ]; then
        rm -f "$obj/assembled" || exit 1
    fi
fi
if [ "$resume" = no ]; then
    if [ "$part" = all ] || [ "$part" = cc ]; then
        if [ "$obj" != /spool ]; then
            rm -f "$obj/cc-ready" "$obj/cc-ready.new" "$obj/cc-dir" "$obj/cc-dir.new" || exit 1
        fi
        make -f /usr/src/sys/kern/Makefile.cc OBJ="$obj" FLAGS="$flags" native-link-cc
        if [ "$obj" != /spool ]; then
            eval "pwd > $obj/cc-dir.new" || exit 1
            mv "$obj/cc-dir.new" "$obj/cc-dir" || exit 1
            cp /etc/build-id "$obj/cc-ready.new" || exit 1
            mv "$obj/cc-ready.new" "$obj/cc-ready" || exit 1
            echo "Saved the compiler checkpoint."
        fi
    fi
fi
if [ "$obj" != /spool ] && [ "$part" = all ]; then
    if [ "$resume" = yes ] && [ -s "$obj/assembled" ] && [ -s "$obj/resident-relocs.inc" ] && grep -qx resident "$obj/assembled"; then
        echo "Reusing the completed resident map."
    else
        rm -f "$obj/assembled" || exit 1
        make -f /usr/src/sys/kern/Makefile.net-shell RESIDENT_FLAGS="$as_progress" native-resident-map
        eval "/spool/symdefs $obj/resident-map.sym > $obj/resident-relocs.inc"
        eval "write $obj/assembled resident" || exit 1
    fi
fi
eval "/spool/symdefs $obj/cc.sym > $obj/resident-link.new"

for name in make as files editor filters admin language pager pipeline
do
    if [ "$part" = all ] || [ "$part" = "$name" ]; then
        reuse=no
        if [ "$resume" = yes ] && grep -qx "$name" "$obj/assembled"; then
            if [ -s "$obj/$name.sym" ] && [ -s "$obj/$name.ovl" ]; then
                if eval "/spool/symdefs -x $obj/$name.sym | cmp -s - $obj/$name.ovl"; then
                    reuse=yes
                fi
            fi
        fi
        if [ "$reuse" = yes ]; then
            echo "Reusing the completed $name overlay."
        else
            eval "as -O -DRESIDENT_SYMBOLS=1 $overlay_flags -o $obj/$name.sym /usr/src/sys/kern/assemble-$name.s"
            # Expand the output paths before the shell parses the redirections.
            eval "/spool/symdefs -x $obj/$name.sym > $obj/$name.ovl"
            if [ "$obj" != /spool ] && [ "$part" = all ]; then
                eval "append $obj/assembled $name" || exit 1
                echo "Saved the $name overlay checkpoint."
            fi
        fi
    fi
    eval "/spool/symdefs $obj/$name.sym >> $obj/resident-link.new"
done

mv "$obj/resident-link.new" "$obj/resident-link.inc"
if [ "$obj" = /spool ]; then
    eval "as -O -DRESIDENT_FROM_GUEST=1 $flags -o $obj/shell.bin /usr/src/sys/kern/assemble-resident.s"
else
    make -f /usr/src/sys/kern/Makefile.net-shell RESIDENT_FLAGS="$as_progress -DRESIDENT_FROM_GUEST=1" native-resident-map
    eval "/spool/symdefs $obj/resident-map.sym > $obj/resident-check.inc"
    if cmp "$obj/resident-relocs.inc" "$obj/resident-check.inc"; then
        eval "/spool/symdefs -x $obj/resident-map.sym > $obj/shell.bin"
        if [ "$part" = all ] || [ "$part" = as ]; then
            make -f /usr/src/sys/kern/Makefile.net-shell native-as-storage
        fi
        rm "$obj/resident-map.sym" "$obj/resident-check.inc"
        cp /etc/build-id "$obj/ready"
    else
        echo "rebuild-shell: resident addresses changed, rebuild all server overlays"
        exit 1
    fi
fi

if [ "$world" = yes ]; then
    make -f /usr/src/sys/kern/Makefile.net-shell NET_FLAGS="$as_progress ${NET_FLAGS:-}" native-world
fi
