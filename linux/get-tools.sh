#!/bin/bash
# On Linux itself: fetches what build.sh needs into .tools/linux and .work/linux, once. Each file is checked against its SHA-256.
# What is there already stays. What the system has to bring is only named, never installed from here. About 350 MB.
set -e
cd "$(dirname "$0")/.."; dl=.tools/dl; mkdir -p $dl .tools/linux .work/linux

missing=; for c in gcc git curl python3 unzip xz pkg-config; do command -v $c > /dev/null || missing="$missing $c"; done
bash linux/clang.sh > /dev/null || missing="$missing clang (19 or newer)"
if command -v pkg-config > /dev/null; then
  for l in wayland-client xcb xkbcommon fontconfig freetype2 harfbuzz dbus-1; do pkg-config --exists $l || missing="$missing $l"; done
fi
[ -z "$missing" ] || { echo "  missing:$missing"; echo '  On Ubuntu and Debian this installs everything:'
  echo '  (where clang is older than 19, as on Ubuntu 24.04, take clang-20 in place of clang)'
  echo '  sudo apt install clang gcc git curl python3 unzip xz-utils pkg-config libwayland-dev libxcb1-dev libxkbcommon-dev libfontconfig-dev libfreetype-dev libharfbuzz-dev libdbus-1-dev libvulkan1 mesa-vulkan-drivers'; exit 1; }

# usage: fetch NAME SHA256 URL [ANOTHER URL]     A download that was cut off doesn't count, as it gets its name only at the end.
fetch() {
  [ -f $dl/$1 ] || { echo "  downloading $1"; { curl -fsSL --retry 3 -o $dl/$1.part "$3" || curl -fsSL --retry 3 -o $dl/$1.part "${4:-$3}"; } && mv $dl/$1.part $dl/$1; } || return 1
  echo "$2  $dl/$1" | sha256sum -c --quiet || { echo "  $dl/$1 is not the expected file. Delete it and try again."; return 1; }
}

# usage: blood VERSION SHA256      Into a folder beside it first, so that a stopped run leaves no half compiler.
blood() {
  local to=.tools/linux/b${1##*.} name=blood-$1-linux-x86_64.tar.gz
  [ ! -f $to/blood ] || return 0
  fetch $name $2 https://github.com/anomalyco/blood/releases/download/v$1/$name
  rm -rf $to.new; mkdir $to.new; tar xzf $dl/$name -C $to.new
  local at; at=$(dirname "$(find $to.new -name blood -type f | head -1)"); [ $at = $to.new ] || { mv $at $to.in; rm -rf $to.new; mv $to.in $to.new; }
  rm -rf $to; mv $to.new $to
}

blood 0.0.21 d04da5052614a835d88a8b8f8e6a49d1a0351bdb8d20b0428f71d397247ab53c # for the engine
blood 0.0.28 6722f48ec0407017595c0539682077132385607710f1657e3766884a6483365b # for the window
[ .tools/linux/helper.so -nt compiler/helper_linux.c ] || gcc -O2 -Wall -Wextra -shared -fPIC -o .tools/linux/helper.so compiler/helper_linux.c

aws=eca8d3abe9fdde789e2a13c6585b7289cbd0a63378c9756216a3efc41cf80597
if [ ! -d engine/pkg/awstls/vendor/linux-x64 ]; then
  fetch awslc-linux.tar.gz $aws https://anoma.ly/release/awslc/files/$aws/awslc-5.19.0-1-linux-x64.tar.gz
  bash engine/tools/vendor-awslc-linux.sh $dl/awslc-linux.tar.gz
fi
if [ ! -f .work/linux/wgpu/lib/libwgpu_native.so ]; then
  fetch wgpu-linux.zip cf614af80f23c6364a13f6569e7ae4ca7367ebf6062e3d3d6e80e205264636b4 https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.0.0/wgpu-linux-x86_64-release.zip
  rm -rf .work/linux/wgpu; unzip -q $dl/wgpu-linux.zip -d .work/linux/wgpu
fi
# Its makers delete builds of a single day after a while, so our release has a copy. The window works without it, but plays no video and sound.
if [ ! -d .work/linux/ffmpeg ]; then
  name=ffmpeg-N-131207-gda8c815cd5-linux64-lgpl-shared.tar.xz
  fetch ffmpeg-linux.tar.xz 2c87149f242fbe1f1776d2dbdb92293cd4d23ee8d293de0163c11a673af39d4a https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-12-30-12-43/$name https://github.com/tdanyluk/artery/releases/download/v0.1.3/$name &&
    bash linux/libraries.sh $dl/ffmpeg-linux.tar.xz > /dev/null || echo '  without FFmpeg: no video and sound'
fi
echo 'The tools are ready.'
