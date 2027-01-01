#!/bin/bash
# Builds Artery on a normal Linux PC from nothing: fetches the tools, builds the engine when it is new or changed, then the
# window. The program is dist/linux/Artery; run.sh starts it. Windows and WSL aren't needed. More in BUILD.md.
# usage: build.sh [window|engine]      with a word only that part
set -e
cd "$(dirname "$0")"; root=$PWD; work=$root/.work/linux; built=$work/engine-built-from.txt
case $root in *' '*) echo 'Move this folder to a path without spaces first.'; exit 1 ;; esac
export ARTERY_OUT=$root/dist/linux ARTERY_PARTS=$work/parts

# usage: part window|engine BLOOD-FOLDER PACKAGE-FOLDER MAIN      The compiler writes LLVM's language, Clang and GCC the program.
part() {
  (cd $3; PATH=$root/.tools/linux/$2:$PATH; blood pkg fetch
   "${guard[@]}" blood --db $work/db-$1 build $4 --target x86_64-unknown-linux-gnu --emit ir -o $work/ir-$1)
  python3 linux/objects.py $1
  bash linux/link.sh $1
}

# The engine needs about 24 GB. What doesn't fit into the RAM goes to the swap file, and 2 GB of RAM stay for everything else.
engine() {
  local free total
  free=$(awk '/^MemAvailable|^SwapFree/ {s += $2} END {print int(s / 1024)}' /proc/meminfo); total=$(awk '/^MemTotal/ {print int($2 / 1024)}' /proc/meminfo)
  if [ $free -lt 24000 ] && [ -z "$ARTERY_ANYWAY" ]; then
    echo "  $free MB of RAM and swap are free, and the engine needs about 24000. Close something, or add a swap file:"
    echo '  sudo fallocate -l 24G /swap-artery && sudo chmod 600 /swap-artery && sudo mkswap /swap-artery && sudo swapon /swap-artery'
    echo '  (ARTERY_ANYWAY=1 ./build.sh tries it all the same)'; exit 1
  fi
  guard=(nice -n 10)
  systemd-run --user --scope -q -p MemoryHigh=1G true 2> /dev/null && guard=(systemd-run --user --scope -q -p MemoryHigh=$((total - 2000))M nice -n 10)
  echo '  This takes 20 to 50 minutes.'
  guard+=(env LD_PRELOAD=$root/.tools/linux/helper.so) # a higher limit for types: compiler/helper_linux.c
  part engine b21 engine app.main
  sources > $built
}
sources() { (cd engine; find pkg -type f \( -name '*.blood' -o -name '*.[chS]' -o -name '*.toml' \) ! -name '*_test.blood' ! -name '*_tests.blood' ! -path '*/vendor/*' -print0 | sort -z | xargs -0 sha256sum); }

echo '[1/3] Tools'; bash linux/get-tools.sh; BLOOD_CC=$(bash linux/clang.sh); export BLOOD_CC
echo '[2/3] Engine'
if [ "$1" = window ]; then echo '  left out'
elif [ -x $ARTERY_OUT/engine/blood-browser ] && [ -f $built ] && sources | cmp -s - $built; then echo '  nothing has changed'
else engine; fi
echo '[3/3] Window'
if [ "$1" = engine ]; then echo '  left out'; exit 0; fi
guard=(nice); part window b28 app artery.main
echo; echo 'Done. Start it with ./run.sh'
