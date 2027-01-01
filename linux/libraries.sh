#!/bin/bash
# In Ubuntu, once: takes FFmpeg's files for the player out of its archive, the same build as on Windows. usage: libraries.sh ffmpeg-….tar.xz
set -e
root=$(cd "$(dirname "$0")/.." && pwd); to=$root/.work/linux/ffmpeg; want=2c87149f242fbe1f1776d2dbdb92293cd4d23ee8d293de0163c11a673af39d4a
echo "$want  $1" | sha256sum -c --quiet || { echo "not the archive that docs/README-full.md names"; exit 1; }
tmp=$(mktemp -d); trap 'rm -rf $tmp' EXIT
tar xJf "$1" -C $tmp --strip-components=1; rm -rf $to; mkdir -p $to
for lib in avcodec.so.63 avformat.so.63 avutil.so.61 swresample.so.7 swscale.so.10; do cp -L $tmp/lib/lib$lib $to/; done
cp $tmp/LICENSE.txt $to/; ls -la $to
