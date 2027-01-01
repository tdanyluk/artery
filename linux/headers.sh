#!/bin/bash
# In Ubuntu, once after linux/setup.sh: gives Windows' clang a copy of Ubuntu's headers (links followed).
set -e
root=$(cd "$(dirname "$0")/.." && pwd); sys=$root/.work/linux/sysroot; rm -rf $sys; mkdir -p $sys/include/linux
cp -r $root/.work/linux/wgpu/include $sys/
cp -L /usr/include/*.h $sys/include/; cp -L /usr/include/linux/*.h $sys/include/linux/
for d in x86_64-linux-gnu netinet arpa rpc asm-generic dbus-1.0 xcb xkbcommon X11 freetype2 harfbuzz fontconfig; do [ -d /usr/include/$d ] && cp -rL /usr/include/$d $sys/include/; done
cp -L /usr/lib/x86_64-linux-gnu/dbus-1.0/include/dbus/*.h $sys/include/dbus-1.0/dbus/
du -sh $sys
