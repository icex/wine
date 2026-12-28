#!/bin/bash
# run.sh WINE_FILES GAMEINPUT_H [TEST...]: runs memory_test.exe on a copy of a runtime.
#
# WINE_FILES is the "files" folder of a Proton build, GAMEINPUT_H
# the include/gameinput.h of a build. Needs mingw, openssl, Xvfb, KWin, dbus-run-session and
# software Vulkan (lavapipe). LOG names a file for what Wine says. Run it in a container: it uses /tmp and starts servers
# and a compositor of its own.
set -u
files=$1 header=$2; shift 2
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d /var/tmp/memory-test.XXXXXX)
failed=0
trap 'wineserver -k; kill $(jobs -p) 2>/dev/null; rm -rf "$work"' EXIT

export WINEPREFIX=$work/prefix WINEDEBUG=${WINEDEBUG:--all} WINE_GAMEINPUT=1
export WINEDLLOVERRIDES="mscoree,mshtml=d;winemenubuilder.exe=d"
export PATH=$files/bin:$PATH WINEDLLPATH=$files/lib/vkd3d:$files/lib/wine
export LD_LIBRARY_PATH=$files/lib/x86_64-linux-gnu:$files/lib/i386-linux-gnu
export XDG_RUNTIME_DIR=$work/run DXVK_LOG_LEVEL=none DXVK_LOG_PATH=none LIBGL_ALWAYS_SOFTWARE=1
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
mkdir "$work/include" && cp "$header" "$work/include/gameinput.h" || exit 2
mkdir -m 700 "$XDG_RUNTIME_DIR"
mkdir -p /tmp/.X11-unix && chmod 1777 /tmp/.X11-unix 2>/dev/null

for arch in x86_64 i686; do
    $arch-w64-mingw32-gcc -O1 -Wall -Wno-format -D__USE_MINGW_ANSI_STDIO=0 -I "$work/include" -o "$work/$arch.exe" "$here/memory_test.c" \
        -lwinhttp -lgdi32 -luser32 -ld3d11 -luuid || exit 2
done
# a certificate that fills more than one TLS record
names=$(for i in $(seq 1000); do printf 'DNS:name-%04d.a.test,' "$i"; done)
openssl req -x509 -newkey rsa:2048 -nodes -subj /CN=test -days 2 -addext "subjectAltName=${names%,}" \
    -keyout "$work/key" -out "$work/cert" 2>/dev/null
python3 "$here/server.py" 8300 "$work/cert" "$work/key" &

Xvfb :77 -screen 0 1280x1024x24 >/dev/null 2>&1 &
dbus-run-session kwin_wayland --virtual --width 1920 --height 1080 --no-lockscreen --no-global-shortcuts \
    --socket wayland-77 >"$work/kwin.log" 2>&1 &
sleep 6
DISPLAY=:77 wineboot -i >/dev/null 2>&1
for dll in d3d11 dxgi; do
    cp "$files/lib/wine/dxvk/x86_64-windows/$dll.dll" "$WINEPREFIX/drive_c/windows/system32/"
    cp "$files/lib/wine/dxvk/i386-windows/$dll.dll" "$WINEPREFIX/drive_c/windows/syswow64/"
done

run() { # NAME DISPLAY ARCH TEST [PORT]
    [ -z "$tests" ] || case " $tests " in *" $1 "*) ;; *) return ;; esac
    echo "== $1"
    ( export WINEDLLOVERRIDES="d3d11,dxgi=n;$WINEDLLOVERRIDES"
      case $2 in
        x11) export DISPLAY=:77 ;;
        wayland) unset DISPLAY; export WAYLAND_DISPLAY=wayland-77 ;;
      esac
      exec timeout 300 wine "$work/$3.exe" "${@:4}" 2>>"${LOG:-/dev/null}" )
    local code=$?
    wineserver -k; wineserver -w
    [ $code = 0 ] || { echo "== $1: FAILED, exit code $code"; failed=1; }
}
tests=$*
for arch in x86_64 i686; do
    run http-$arch x11 $arch http 8300
    run early-$arch x11 $arch early 8300
    run record-$arch x11 $arch record 8300
    run gameinput-$arch x11 $arch gameinput
    run icon-$arch wayland $arch icon
    run modes-$arch x11 $arch modes
done
run hid x11 x86_64 hid # there is no 32-bit driver
run surface wayland x86_64 surface # lavapipe is 64-bit only
run refused x11 x86_64 refused 8300

# without FreeType, in the prefix that was made with it
mkdir "$work/none"
for name in libfreetype.so.6 libfreetype.so; do echo "not a library" > "$work/none/$name"; done
LD_LIBRARY_PATH=$work/none:$LD_LIBRARY_PATH
for arch in x86_64 i686; do run caption-$arch x11 $arch caption; done
exit $failed
