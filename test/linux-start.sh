#!/bin/bash
# Starts a Linux build on a screen of its own, checks that the page is there and takes a picture.
# usage: xvfb-run -a -s '-screen 0 1280x800x24' test/linux-start.sh PROGRAM PICTURE      Needs xdotool and ImageMagick.
cd "$(dirname "$0")"; dir=$(mktemp -d); trap 'kill $app $site 2>/dev/null; rm -rf $dir' EXIT
echo '<title>It works</title><body style="background:#14532d;color:#fff;font:60px sans-serif">It works' > $dir/page.html
export ARTERY_SETTINGS=$dir/settings.json
python3 -m http.server 8797 --bind 127.0.0.1 -d $dir > /dev/null 2>&1 & site=$!
sleep 1; "$1" http://127.0.0.1:8797/page.html & app=$!
for i in $(seq 1 40); do xdotool search --name 'It works' > /dev/null 2>&1 && break; sleep 0.5; done
sleep 2; import -window root "$2"
xdotool search --name 'It works' > /dev/null 2>&1 || { echo 'FAIL the window does not show the page'; exit 1; }
green=$(convert "$2" -fill black +opaque '#14532d' -fill white -opaque '#14532d' -format '%[fx:int(mean*100)]' info:)
[ "$green" -ge 30 ] && echo "PASS the page is painted ($green% of the screen)" || { echo "FAIL only $green% of the screen has the page's colour"; exit 1; }
