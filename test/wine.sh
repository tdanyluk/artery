#!/bin/bash
# Starts the Windows build (build-windows.sh) in Wine on a screen nobody sees, opens a page of its own, takes a picture
# and closes everything it started, the engine too. usage: test/wine.sh [PICTURE] [PROGRAM]
# Needs wine, Xvfb, xdotool and ImageMagick. Wine draws with Mesa alone (lavapipe): the NVIDIA card stays asleep.
# The Wine folder, Mesa and ARTERY_VKD3D: linux/win/wine-env.sh.
cd "$(dirname "$0")/.."; root=$PWD; shot=${1:-$root/test/shots/wine.png}; exe=${2:-$root/dist/windows/Artery.exe}
[ -f "$exe" ] || { echo "no $exe: start ./build-windows.sh first"; exit 1; }
dir=$(mktemp -d); mkdir -p "$(dirname "$shot")"
. linux/win/wine-env.sh
close() {
  kill $app 2> /dev/null; wineserver -k 2> /dev/null; wineserver -w 2> /dev/null
  kill $site $screen 2> /dev/null; wait 2> /dev/null; rm -rf $dir
}
trap close EXIT
Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp 3> $dir/display 2> /dev/null & screen=$!
for i in $(seq 1 50); do [ -s $dir/display ] && break; sleep 0.1; done
export DISPLAY=:$(cat $dir/display)
wine_ready

echo '<title>It works</title><body style="background:#14532d;color:#fff;font:60px sans-serif">It works' > $dir/page.html
export ARTERY_SETTINGS=$(winepath -w $dir/settings.json 2> /dev/null)
python3 -m http.server 8798 --bind 127.0.0.1 -d $dir > /dev/null 2>&1 & site=$!
sleep 1; wine "$exe" http://127.0.0.1:8798/page.html > $dir/wine.log 2>&1 & app=$!
for i in $(seq 1 60); do xdotool search --name 'It works' > /dev/null 2>&1 && break; sleep 0.5; done
sleep 3; import -window root "$shot"
echo "  picture: $shot"; echo '  windows:'; xdotool search --name . getwindowname %@ 2> /dev/null | sed 's/^/    /' | sort -u | head
shaders='CreateGraphicsPipelineState failed'
grep -q "$shaders" $dir/wine.log && [ -z "$ARTERY_VKD3D" ] && echo "  ($shaders: Wine's D3D12 has no DXIL; see ARTERY_VKD3D above)"
xdotool search --name 'It works' > /dev/null 2>&1 || { echo 'FAIL the window does not show the page'; grep -v "^[0-9a-f]*:fixme" $dir/wine.log | tail -${ARTERY_LOG_LINES:-20}; exit 1; }
green=$(convert "$shot" -fill black +opaque '#14532d' -fill white -opaque '#14532d' -format '%[fx:int(mean*100)]' info:)
[ "$green" -ge 20 ] && echo "PASS the page is painted ($green% of the screen)" || { echo "FAIL only $green% of the screen has the page's colour"; exit 1; }
