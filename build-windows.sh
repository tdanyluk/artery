#!/bin/bash
# Builds the Windows program on Linux: what build.cmd (and build-engine.cmd) make, into dist/windows. Blood writes
# LLVM's language for Windows, Clang compiles it in parallel and LLD joins it. test/wine.sh tries the result. More in BUILD.md.
# usage: build-windows.sh [window|engine]      with a word only that part
set -e
cd "$(dirname "$0")"; root=$PWD; work=$root/.work/win; out=$root/dist/windows
case $root in *' '*) echo 'Move this folder to a path without spaces first.'; exit 1 ;; esac
export ARTERY_TARGET=windows

# usage: part window|engine BLOOD-FOLDER PACKAGE-FOLDER MAIN      The saved results of each part stay in .work/win/db-*.
part() {
  (cd $3; PATH=$root/.tools/linux/$2:$PATH; blood pkg fetch > /dev/null
   "${guard[@]}" blood --db $work/db-$1 build $4 --target x86_64-pc-windows-msvc --emit ir -o $work/ir-$1)
  python3 linux/objects.py $1
  bash linux/win/link.sh $1
}

# As in build.sh: about 24 GB of RAM and swap, and the compiler never takes the last GB of RAM.
engine() {
  local free total
  free=$(awk '/^MemAvailable|^SwapFree/ {s += $2} END {print int(s / 1024)}' /proc/meminfo); total=$(awk '/^MemTotal/ {print int($2 / 1024)}' /proc/meminfo)
  if [ $free -lt 24000 ] && [ -z "$ARTERY_ANYWAY" ]; then
    echo "  $free MB of RAM and swap are free, and the engine needs about 24000 (ARTERY_ANYWAY=1 tries it all the same)."; exit 1
  fi
  guard=(systemd-run --user --scope -q -p MemoryHigh=$((total - 1000))M nice -n 10 env LD_PRELOAD=$root/.tools/linux/helper.so)
  echo '  This takes 20 to 60 minutes.'
  part engine b21 engine app.main
}

# The files that go with the programs, as build.cmd copies them.
extras() {
  mkdir -p $out/engine $out/licenses $out/reader
  cp engine/LICENSE engine/pkg/awstls/vendor/windows-x64/licenses/* $out/engine/
  cp adverts/list.txt $out/engine/adverts.txt; cp reader/* $out/reader/
  cp LICENSE $out/licenses/Artery.txt; cp engine/THIRD-PARTY.md $out/licenses/engine.md
  cp engine/UNICODE-LICENSE.txt $out/licenses/Unicode.txt; cp engine/packaging/blood-notices.md $out/licenses/engine-blood.md
  cp engine/pkg/webcrypto/LICENSE $out/licenses/engine-webcrypto.txt; cp engine/pkg/avif/NOTICE $out/licenses/engine-avif.txt
  cp engine/pkg/fonts/OFL.txt $out/licenses/engine-font.txt; cp .tools/linux/b28/THIRD-PARTY-NOTICES.md $out/licenses/window-blood.md
  [ -d $work/ffmpeg ] || { echo '  no FFmpeg: no video and sound'; return; }
  mkdir -p $out/ffmpeg; cp $work/ffmpeg/LICENSE.txt $out/ffmpeg/
  for f in avcodec-63 avformat-63 avutil-61 swresample-7 swscale-10; do cp $work/ffmpeg/$f.dll $out/ffmpeg/; done
}

echo '[1/3] Tools'; bash linux/get-tools.sh; bash linux/win/tools.sh; source linux/win/sdk.sh
echo "  with $ARTERY_WIN_SDK's headers and libraries"
echo '[2/3] Engine'
if [ "$1" = window ]; then echo '  left out'; else engine; fi
echo '[3/3] Window'
if [ "$1" != engine ]; then guard=(nice); part window b28 app artery.main; else echo '  left out'; fi
extras
echo; echo "Done: $out. Try it with test/wine.sh"
