#!/bin/bash
# Starts the AppImage in a clean Debian 13, where nothing of this project was ever built, on a screen nobody sees.
# As root in Ubuntu: on_debian.sh [picture.png]      It makes the Debian in /opt/trixie the first time (about 600 MB).
root=$(cd "$(dirname "$0")/.." && pwd); d=/opt/trixie; picture=${1:-$root/.work/linux/shots/debian.png}
libs=ca-certificates,libfontconfig1,fonts-dejavu-core,libharfbuzz0b,libdbus-1-3,libxcb1,libxkbcommon0,libwayland-client0,libgl1-mesa-dri,libegl1,libgl1,mesa-vulkan-drivers,procps
[ -x $d/usr/bin/pgrep ] || debootstrap --variant=minbase --include=$libs trixie $d http://deb.debian.org/debian || exit 1
bash "$root/linux/own_screens.sh"; id tester >/dev/null; mkdir -p $d/home/tester $d/tmp/.X11-unix; chown 1000:1000 $d/home/tester
install -m755 "$root/dist/Artery-x86_64.AppImage" $d/home/tester/artery
for m in proc dev dev/shm tmp/.X11-unix; do mountpoint -q $d/$m || mount --bind /$m $d/$m; done
fb=$(mktemp -d); Xvfb :99 -screen 0 1280x860x24 -fbdir $fb -nolisten tcp 2>/dev/null & screen=$!
python3 "$root/test/server.py" 8899 2>/dev/null & site=$!; sleep 1
timeout -k 2 14 chroot --userspec=1000:1000 $d /usr/bin/env -i HOME=/home/tester PATH=/usr/bin:/bin DISPLAY=:99 /home/tester/artery --appimage-extract-and-run http://127.0.0.1:8899/ > $fb/said 2>&1 & sleep 10
python3 - $fb/Xvfb_screen0 "$picture" <<'P'
import struct, sys, zlib
b = open(sys.argv[1], "rb").read(); h = struct.unpack(">25I", b[:100]); w, t, line, at = h[4], h[5], h[12], h[0] + h[19] * 12
rows = b"".join(b"\0" + b"".join(b[y + x + 2:y + x + 3] + b[y + x + 1:y + x + 2] + b[y + x:y + x + 1] for x in range(0, w * 4, 4)) for y in (at + r * line for r in range(t)))
part = lambda k, v: struct.pack(">I", len(v)) + k + v + struct.pack(">I", zlib.crc32(k + v))
open(sys.argv[2], "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", w, t, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))
P
log=$(python3 -c 'import urllib.request as u; print(u.urlopen("http://127.0.0.1:8899/log").read().decode())'); head -5 $fb/said
case "$log" in *size:*) echo "PASS the AppImage opens a page on Debian $(cat $d/etc/debian_version)"; end=0;; *) echo "FAIL no page on Debian: $log"; end=1;; esac
wait %3 2>/dev/null; kill $site $screen; for m in tmp/.X11-unix dev/shm dev proc; do umount -l $d/$m; done; rm -rf $fb; exit $end
