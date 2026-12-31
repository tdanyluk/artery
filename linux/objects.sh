#!/bin/bash
# In Git Bash: compiles the Linux code of one program (window or engine) with Windows' clang; takes only what changed.
# usage: objects.sh window|engine      linux/headers.sh comes first, linux/link.sh after it.
set -e
cd "$(dirname "$0")/.."; root=$(cygpath -m "$PWD"); ir=$root/.work/linux/ir-$1; obj=$root/.work/linux/obj-$1; sys=$root/.work/linux/sysroot/include; mkdir -p $obj
export CLANG=$(ls -d $root/.tools/llvm/*/bin | head -1)/clang.exe
cd $ir
# Each part goes with its options into one line: name, tab, source, tab, options.
sys_flags="-fPIC -isystem $sys -isystem $sys/x86_64-linux-gnu -isystem $sys/freetype2 -isystem $sys/harfbuzz -isystem $sys/dbus-1.0"
parts() {
  local flags=$(sed -n 's/^cflags: //p' MANIFEST.txt) native= n=0
  for f in *.ll; do printf '%s\t%s\t%s\n' "${f%.ll}" "$f" "$flags"; done
  while IFS= read -r line; do case "$line" in
    "native-cflags: "*) native=${line#native-cflags: } ;;
    "native-src: "*) set -- $line; n=$((n + 1)); printf 'native-%03d\t%s\t%s\n' $n "$2" "$native $sys_flags" ;;
  esac; done < MANIFEST.txt
}
one() {
  IFS=$'\t' read -r name src flags <<< "$1"
  sum=$( (echo "$flags"; cat "$src") | md5sum); [ -f "$2/$name.o" ] && [ "$(cat "$2/$name.md5" 2>/dev/null)" = "$sum" ] && exit 0
  rm -f "$2/$name.o"; "$CLANG" $flags -c "$src" -o "$2/$name.o" && echo "$sum" > "$2/$name.md5"
}
export -f one
parts > $obj/parts.txt
for o in $obj/*.o; do n=$(basename "$o" .o); grep -q "^$n	" $obj/parts.txt || rm -f "$o" "${o%.o}.md5"; done
tr '\n' '\0' < $obj/parts.txt | xargs -0 -P "${JOBS:-12}" -I{} bash -c 'one "$1" "$2"' _ {} $obj || true
echo "$(ls $obj/*.o | wc -l) of $(wc -l < $obj/parts.txt) parts compiled"
