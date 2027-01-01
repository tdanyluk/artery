#!/bin/bash
# Where the AppImage's windows start, and its entry in the menu of the desktop. On a screen nobody sees, with the window
# manager Openbox. In Ubuntu, after own_screens.sh: place.sh [picture.png]      Needs openbox x11-utils imagemagick desktop-file-utils.
root=$(cd "$(dirname "$0")/.." && pwd); t=$(mktemp -d); bad=0; unset WAYLAND_DISPLAY ARTERY_ASIDE
export HOME=$t/home XDG_DATA_HOME=$t/home/data; mkdir -p "$HOME" "$t/my \$apps"; app="$t/my \$apps/Artery.AppImage"; cp "$root/dist/Artery-x86_64.AppImage" "$app"
mkfifo $t/n; Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp 3>$t/n 2>/dev/null & screen=$!; read n < $t/n; export DISPLAY=:$n
openbox > /dev/null 2>&1 & sleep 0.7
check() { if [ "$2" = "$3" ]; then echo "PASS $1 ($2)"; else echo "FAIL $1: $2, not $3"; bad=$((bad + 1)); fi; }
# Left, top, width and height of every window of Artery, the oldest first.
windows() { xwininfo -root -tree | grep '"Artery' | grep -o '0x[0-9a-f]*' | sort | while read w; do xwininfo -id $w | awk '/Absolute|Width|Height/ {printf "%s ", $NF}'; echo; done; }
"$app" --private about:blank > /dev/null 2>&1 & sleep 3; "$app" --private about:blank > /dev/null 2>&1 & sleep 3
check 'two thirds of the screen, in its middle' "$(windows | sed -n 1p)" '214 128 853 560 '
check 'the next one a bit lower and further right' "$(windows | sed -n 2p)" '242 156 853 560 '
[ -n "$1" ] && import -window root "$1"
entry=$XDG_DATA_HOME/applications/artery.desktop
"$app" --add-to-menu; check 'the entry for the menu is right' "$(desktop-file-validate "$entry" 2>&1; echo $?)" 0
check 'it starts this file' "$(python3 - "$entry" <<'P'
import sys, warnings; warnings.simplefilter("ignore")
from gi.repository import Gio
print(Gio.DesktopAppInfo.new_from_filename(sys.argv[1]).get_commandline().count('my \\$apps'))
P
)" 1
check 'its icon is there' "$(file -b --mime-type "$(sed -n 's/^Icon=//p' "$entry")")" image/png
"$app" --appimage-extract-and-run --add-to-menu; check 'without FUSE the entry knows it' "$(grep -c '^Exec=.*--appimage-extract-and-run' "$entry")" 3
"$app" --remove-from-menu; check 'and out again' "$(ls "$entry" 2> /dev/null)" ''
pkill -f "$t/my" ; kill $(jobs -p) 2> /dev/null; sleep 0.5; rm -rf $t; echo "$bad failed"; exit $bad
