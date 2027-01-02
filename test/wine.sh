#!/bin/bash
# Starts the Windows build (build-windows.sh) in Wine on a screen nobody sees, opens a page of its own, takes a picture
# and closes everything it started, the engine too. usage: test/wine.sh [PICTURE] [PROGRAM]
# Needs wine, Xvfb, xdotool and ImageMagick. Wine draws with Mesa alone (lavapipe): the NVIDIA card stays asleep.
# Wine's own D3D12 (vkd3d) can't run the window's DXIL shaders. ARTERY_VKD3D names a vkd3d-proton folder (with x64/)
# whose d3d12.dll and d3d12core.dll it takes instead.
cd "$(dirname "$0")/.."; root=$PWD; shot=${1:-$root/test/shots/wine.png}; exe=${2:-$root/dist/windows/Artery.exe}
[ -f "$exe" ] || { echo "no $exe: start ./build-windows.sh first"; exit 1; }
dir=$(mktemp -d); mkdir -p "$(dirname "$shot")"
# A Wine of its own, made once: it never touches ~/.wine, and wineserver -k ends all that runs in it.
export WINEPREFIX=$root/.work/win/wine WINEDEBUG=${WINEDEBUG:--all} WINEDLLOVERRIDES='mscoree,mshtml=' WINEARCH=win64
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
export __GLX_VENDOR_LIBRARY_NAME=mesa WGPU_BACKEND=vulkan LIBGL_ALWAYS_SOFTWARE=1
close() {
  kill $app 2> /dev/null; wineserver -k 2> /dev/null; wineserver -w 2> /dev/null
  kill $site $screen 2> /dev/null; wait 2> /dev/null; rm -rf $dir
}
trap close EXIT
# Which D3D12: Wine's own, or vkd3d-proton's copied into this Wine folder alone.
d3d12() {
  [ -n "$ARTERY_VKD3D" ] || { export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d12,d3d12core=b"; return; }
  cp "$ARTERY_VKD3D"/x64/d3d12.dll "$ARTERY_VKD3D"/x64/d3d12core.dll $WINEPREFIX/drive_c/windows/system32/
  export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d12,d3d12core=n"
}

Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp 3> $dir/display 2> /dev/null & screen=$!
for i in $(seq 1 50); do [ -s $dir/display ] && break; sleep 0.1; done
export DISPLAY=:$(cat $dir/display)
[ -d $WINEPREFIX ] || { echo '  making the Wine folder, once'; wineboot -i > /dev/null 2>&1; wineserver -w; }
d3d12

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
