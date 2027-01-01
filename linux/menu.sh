#!/bin/sh
# Goes into the AppImage: puts Artery into the menu of the user's desktop, or takes it out again. No rights are needed.
# usage: menu.sh add|remove|there      `there` succeeds when the menu has this very file.
here=$(dirname "$(readlink -f "$0")"); data=${XDG_DATA_HOME:-$HOME/.local/share}
entry=$data/applications/artery.desktop; icon=$data/icons/hicolor/512x512/apps/artery.png
[ -f "$APPIMAGE" ] || { echo 'This only works from the AppImage.' >&2; exit 2; }
# As the entry wants it: " ` $ \ with a backslash before them, every backslash twice, and % twice.
start="\"$(printf %s "$APPIMAGE" | sed 's/[\\"`$]/\\&/g; s/\\/\\\\/g; s/%/%%/g')\""
case $here in */appimage_extracted_*) start="$start --appimage-extract-and-run" ;; esac # no FUSE here

add() {
  mkdir -p "$data/applications" "$(dirname "$icon")" && cp "$here/../artery.png" "$icon" && chmod 644 "$icon" || return 1
  sed -e "/^Exec=/d" -e "s|^Icon=.*|Icon=$icon|" "$here/../artery.desktop" | START=$start awk '
    { print }
    /^\[Desktop Entry\]/ { print "Exec=" ENVIRON["START"] " %u" }
    /^\[Desktop Action private\]/ { print "Exec=" ENVIRON["START"] " --private" }
    /^\[Desktop Action agents\]/ { print "Exec=" ENVIRON["START"] " --agents" }' > "$entry.new" && mv -f "$entry.new" "$entry"
}

case $1 in
  add) add || { echo "Could not write $entry" >&2; exit 1; } ;;
  remove) rm -f "$entry" "$icon" ;;
  there) [ -f "$entry" ] && grep -qxF "Exec=$start %u" "$entry"; exit ;;
  *) echo 'usage: menu.sh add|remove|there' >&2; exit 2 ;;
esac
if command -v update-desktop-database > /dev/null; then update-desktop-database -q "$data/applications" 2> /dev/null; fi
exit 0
