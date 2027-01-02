#!/bin/bash
# Starts the Windows build of Artery (./build-windows.sh) in Wine, on this screen. usage: ./run-wine.sh [ADDRESS]
# When it closes, the engine and all else it started in Wine end too. Setup: linux/win/wine-env.sh.
cd "$(dirname "$0")"; root=$PWD; exe=$root/dist/windows/Artery.exe
[ -f "$exe" ] || { echo "No $exe yet: start ./build-windows.sh first."; exit 1; }
command -v wine > /dev/null || { echo 'Wine is missing: sudo apt install wine'; exit 1; }
. linux/win/wine-env.sh
wine_ready
[ -n "$ARTERY_VKD3D" ] || echo "  Wine's own D3D12 can't draw the window yet: set ARTERY_VKD3D to a vkd3d-proton folder (BUILD.md)."
trap 'wineserver -k 2> /dev/null' EXIT
wine "$exe" "$@"
