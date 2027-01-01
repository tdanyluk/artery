#!/bin/bash
# On Linux: joins the compiled parts of one program. usage: link.sh window|engine
# Makes Artery or engine/blood-browser in ~/artery, or where ARTERY_OUT says (build.sh).
set -e
root=$(cd "$(dirname "$0")/.." && pwd); app=${ARTERY_OUT:-~/artery}; parts=${ARTERY_PARTS:-~/artery-parts}/$1; mkdir -p $app/engine $parts
out=$app/engine/blood-browser; libs=
if [ "$1" = window ]; then
  out=$app/Artery; cp -u $root/.work/linux/wgpu/lib/libwgpu_native.so $app/
  mkdir -p $app/ffmpeg; cp -u $root/.work/linux/ffmpeg/* $app/ffmpeg/ 2>/dev/null || echo 'no FFmpeg (linux/libraries.sh): no video and sound'
  mkdir -p $app/reader; cp -u $root/reader/* $app/reader/
  # With -l: the program remembers only the library's name. With its path it would start on this PC alone.
  # FFmpeg is to find our own versions of these two: app/media_home_linux.c.
  libs="-Wl,--export-dynamic-symbol=getaddrinfo,--export-dynamic-symbol=connect -L$app -l:libwgpu_native.so -lfontconfig -lharfbuzz -lfreetype -ldbus-1 -lxcb -lxkbcommon -lwayland-client"
fi
if [ "$1" = engine ]; then
  cp -u $root/adverts/list.txt $app/engine/adverts.txt
  # AWS-LC (engine/tools/vendor-awslc-linux.sh). Its names stay inside the program.
  aws=$root/engine/pkg/awstls/vendor/linux-x64/lib
  libs="$aws/libanomaly_awslc_ssl.a $aws/libanomaly_awslc_crypto.a -Wl,--exclude-libs,ALL"
fi
# Over the Windows drive the linker needs minutes to read them, a copy seconds.
for old in $parts/*.o; do [ -e "$root/.work/linux/obj-$1/${old##*/}" ] || rm -f "$old"; done
cp -u $root/.work/linux/obj-$1/*.o $parts/
# Older systems have to run it too: Debian 13 has glibc 2.41.
gcc -O2 -fno-math-errno -c $root/linux/older.c -o $parts/older.o
# Beside the old one first, so that a stopped link leaves no half program.
gcc -o $out.new $parts/*.o -Wl,--gc-sections -Wl,-rpath,'$ORIGIN' $libs -lm -ldl -pthread
newest=$(objdump -T $out.new | grep -o 'GLIBC_[0-9.]*' | sort -V | tail -1)
[ "$(printf '%s\nGLIBC_2.41\n' $newest | sort -V | tail -1)" = GLIBC_2.41 ] || { echo "it needs $newest, which Debian 13 doesn't have"; exit 1; }
mv -f $out.new $out
ls -la $out
